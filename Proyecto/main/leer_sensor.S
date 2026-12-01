.section .bss
.align 2
estado_confirmado: .space 4
contador_muestras: .space 4

.section .text
.option norelax
.global leer_sensor_inicial
.global leer_sensor

.equ GPIO_IN_REG,          0x6000403C
.equ GPIO_ENABLE_W1TC_REG, 0x60004028
.equ IO_MUX_GPIO7_REG,     0x60009020
.equ FUN_IE_MASK,          (1 << 9)
.equ SENSOR_MASK,          (1 << 7)
.equ UMBRAL_CONFIRMACION,  3


lectura_con_antirrebote:
    addi sp, sp, -16
    sw ra, 12(sp)
    sw s0, 8(sp)

    # 1ra lectura GPIO 7
    li t0, GPIO_IN_REG
    lw t1, 0(t0)
    li t2, SENSOR_MASK
    and t1, t1, t2
    srli s0, t1, 7

    # Retardo corto (~15 ms)
    jal ra, delay_corto

    # 2da lectura GPIO 7
    li t0, GPIO_IN_REG
    lw t1, 0(t0)
    li t2, SENSOR_MASK
    and t1, t1, t2
    srli t1, t1, 7

    bne s0, t1, rebote_detectado

    mv a0, t1
    j fin_antirrebote

rebote_detectado:
    li a0, -1

fin_antirrebote:
    lw s0, 8(sp)
    lw ra, 12(sp)
    addi sp, sp, 16
    ret


leer_sensor_inicial:
    addi sp, sp, -16
    sw ra, 12(sp)

    # Deshabilitar salida en GPIO 7
    li t0, GPIO_ENABLE_W1TC_REG
    li t1, SENSOR_MASK
    sw t1, 0(t0)

    # Habilitar buffer de entrada (FUN_IE = bit 9) en IO_MUX_GPIO7_REG
    li t0, IO_MUX_GPIO7_REG
    lw t1, 0(t0)
    li t2, FUN_IE_MASK
    or t1, t1, t2
    sw t1, 0(t0)

    # Realizar lectura inicial con antirrebote
    jal ra, lectura_con_antirrebote
    li t0, -1
    bne a0, t0, guardar_inicial
    li a0, 1                    # Si hubo rebote al iniciar, asumir seco (1)

guardar_inicial:
    la t1, estado_confirmado
    sw a0, 0(t1)

    la t1, contador_muestras
    sw zero, 0(t1)

    lw ra, 12(sp)
    addi sp, sp, 16
    ret


leer_sensor:
    addi sp, sp, -16
    sw ra, 12(sp)

    jal ra, lectura_con_antirrebote

    li t0, -1
    beq a0, t0, retornar_estado_actual

    la t1, estado_confirmado
    lw t2, 0(t1)

    beq a0, t2, reiniciar_contador

    la t3, contador_muestras
    lw t4, 0(t3)
    addi t4, t4, 1
    sw t4, 0(t3)

    li t5, UMBRAL_CONFIRMACION
    blt t4, t5, retornar_estado_actual

    sw a0, 0(t1)
    sw zero, 0(t3)
    j retornar_estado_actual

reiniciar_contador:
    la t3, contador_muestras
    sw zero, 0(t3)

retornar_estado_actual:
    la t1, estado_confirmado
    lw a0, 0(t1)

    lw ra, 12(sp)
    addi sp, sp, 16
    ret

delay_corto:
    li t3, 800000
delay_loop:
    addi t3, t3, -1
    bnez t3, delay_loop
    ret