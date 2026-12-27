/* Test-only. Paint unused descending MSP space, never the active C frames. */
.syntax unified
.thumb
.section .text.Test_PaintStack,"ax",%progbits
.global Test_PaintStack
.type Test_PaintStack,%function
.thumb_func
Test_PaintStack:
    mrs r3, primask
    cpsid i
    ldr r0, =__APP_STACK_TOP
    ldr r1, =__APP_STACK_SIZE
    subs r0, r0, r1
    ldr r2, =0xD13CF58B
    mov r1, sp
1:
    cmp r0, r1
    bhs 2f
    str r2, [r0], #4
    b 1b
2:
    msr primask, r3
    bx lr
.size Test_PaintStack, .-Test_PaintStack
