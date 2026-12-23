.syntax unified
.thumb
.global original_helper
.type original_helper,%function
.thumb_set original_helper, 0x1f571
.section .text.gate_errno,"ax",%progbits
.global gate_errno
.type gate_errno,%function
.thumb_func
gate_errno:
    push {r7, lr}
    mov r7, sp
    blx errno_stub
    ldr r0, [r0]
    pop {r7, pc}
.section .note.GNU-stack,"",%progbits
