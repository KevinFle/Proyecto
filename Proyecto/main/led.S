.section .text
.global toggle_led

.equ GPIO_ENABLE_W1TS_REG, 0x60004024
.equ GPIO_OUT_W1TS_REG,    0x60004008
.equ GPIO_OUT_W1TC_REG,    0x6000400C
.equ LED_MASK,             (1 << 9)

toggle_led:
    li a1, GPIO_ENABLE_W1TS_REG
    li a2, LED_MASK
    sw a2, 0(a1)

    beqz a0, clear_led
    li a1, GPIO_OUT_W1TS_REG
    sw a2, 0(a1)
    ret

clear_led:
    li a1, GPIO_OUT_W1TC_REG
    sw a2, 0(a1)
    ret