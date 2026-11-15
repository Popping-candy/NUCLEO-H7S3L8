.syntax unified
.cpu cortex-m7
.thumb

.section .text.BootJump_Enter,"ax",%progbits
.global BootJump_Enter
.type BootJump_Enter,%function
.thumb_func
/* r0 = VTOR, r1 = 初始 MSP, r2 = Reset_Handler Thumb 地址。调用方仍在特权线程模式。 */
BootJump_Enter:
    cpsid i
    movs r3, #0
    msr BASEPRI, r3
    msr CONTROL, r3
    ldr r3, =0xe000ed08
    str r0, [r3]
    dsb
    isb
    msr MSP, r1
    bx r2
.size BootJump_Enter, .-BootJump_Enter
