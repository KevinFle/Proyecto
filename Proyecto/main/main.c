#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"

static const char *SSID = "Lazzaroni-Ciscnet";
static const char *PASSWORD = "fleischmann26";
static const char *PHONE = "+5493408575430";
static const char *APIKEY = "2813357";

#define PERIODO_MUESTREO_MS 1000

static const char *TAG = "SISTEMA_LLUVIA";
static EventGroupHandle_t s_wifi_event_group;
static const int WIFI_CONNECTED_BIT = BIT0;
static const int WIFI_FAIL_BIT = BIT1;
static int s_retry_num = 0;
int estado_wifi = 0;

// Funciones implementadas en assembler
extern int leer_sensor_inicial(void);
extern int leer_sensor(void);
extern void toggle_led(int estado);

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        estado_wifi = 0;
        if (s_retry_num < 5) {
            s_retry_num++;
            ESP_LOGI(TAG, "Reconectando al Wi-Fi (intento %d/5)...", s_retry_num);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

static void wifi_init_sta(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    s_wifi_event_group = xEventGroupCreate();
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler, NULL, &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler, NULL, &instance_got_ip));

    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid, SSID, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password, PASSWORD, sizeof(wifi_config.sta.password) - 1);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_wifi_set_max_tx_power(34);

    ESP_LOGI(TAG, "Conectando a Wi-Fi: %s", SSID);
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                           WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                           pdFALSE,
                                           pdFALSE,
                                           portMAX_DELAY);

    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "Wi-Fi conectado correctamente");
        estado_wifi = 1;
    } else {
        ESP_LOGE(TAG, "No se pudo conectar al Wi-Fi tras 5 intentos");
        estado_wifi = 0;
    }
}

static void send_message_via_callmebot(const char *mensaje_url_encoded)
{
    if (!estado_wifi) {
        ESP_LOGW(TAG, "Sin conexion Wi-Fi. No se pudo enviar la notificacion.");
        return;
    }

    char url[256];
    snprintf(url, sizeof(url),
             "https://api.callmebot.com/whatsapp.php?phone=%s&text=%s&apikey=%s",
             PHONE, mensaje_url_encoded, APIKEY);

    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 10000,
        .buffer_size = 1024,
        .buffer_size_tx = 1024,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        ESP_LOGE(TAG, "No se pudo inicializar el cliente HTTP");
        return;
    }

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        int status_code = esp_http_client_get_status_code(client);
        ESP_LOGI(TAG, "Notificacion enviada - HTTP Status: %d", status_code);
    } else {
        ESP_LOGE(TAG, "Fallo la solicitud HTTP: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
}

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    wifi_init_sta();

    // Lectura inicial (negada: 1 = lloviendo, 0 = seco)
    int estado_actual = !leer_sensor_inicial();
    toggle_led(estado_actual);

    uint32_t ultimo_cambio_ms = esp_log_timestamp();
    printf("[%lu ms] Estado inicial: %s\n",
           (unsigned long)ultimo_cambio_ms,
           estado_actual ? "MOJADO (Lloviendo)" : "SECO");

    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(PERIODO_MUESTREO_MS));

        // leer_sensor() aplica antirrebote 
        int nuevo_estado = !leer_sensor();

        // Solo actuar cuando hay una transicion confirmada
        if (nuevo_estado != estado_actual) {
            estado_actual = nuevo_estado;
            toggle_led(estado_actual); //cambio el estado del led

            uint32_t ahora_ms = esp_log_timestamp();
            //diferencia de tiempo desde el ultimo cambio
            uint32_t duracion_ms = ahora_ms - ultimo_cambio_ms; 
            ultimo_cambio_ms = ahora_ms;

            if (estado_actual == 1) {
                printf("[%lu ms] Cambio de estado: SECO -> MOJADO (estuvo seco durante %lu ms / %.1f s)\n",
                       (unsigned long)ahora_ms,
                       (unsigned long)duracion_ms,
                       duracion_ms / 1000.0f);
                       //enviar notificacion
                send_message_via_callmebot("Alerta%3A%20Comenzo%20a%20llover");
            } else {
                printf("[%lu ms] Cambio de estado: MOJADO -> SECO (estuvo lloviendo durante %lu ms / %.1f s)\n",
                       (unsigned long)ahora_ms,
                       (unsigned long)duracion_ms,
                       duracion_ms / 1000.0f);
                       //enviar notificacion
                send_message_via_callmebot("Aviso:%3A%20Paro%20de%20llover");
            }
        }
    }
}