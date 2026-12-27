/* Cortex-M7 exception entry. Do not push onto a possibly exhausted stack. */
.syntax unified
.thumb
.section .text.FaultEntry,"ax",%progbits
.macro entry name
.global \name
.type \name,%function
.thumb_func
\name:
    b FaultEntry
.size \name, .-\name
.endm

entry HardFault_Handler
entry BusFault_Handler
entry MemManage_Handler
entry UsageFault_Handler

.thumb_func
FaultEntry:
    cpsid i
    tst lr, #4
    ite eq
    mrseq r0, msp
    mrsne r0, psp
    mov r1, lr
    mrs r2, ipsr
    ldr r3, =__fault_stack_top
    msr msp, r3
    isb
    b Cdd_Fault_Save
