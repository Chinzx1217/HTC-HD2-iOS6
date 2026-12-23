.syntax unified
.thumb
/* Only the exact stock XPCObjects helper/import layout is accepted.
 * The first call resolves this existing backboardd import. The audit-token
 * API is the original XPCObjects import, not a token reconstructed from PID.
 */
.section .text.original_connection_audit,"ax",%progbits
.global original_connection_audit
.type original_connection_audit,%function
.thumb_func
original_connection_audit:
    push {r4, r5, r6, lr}
    ldr r3, .Lpointer_delta
.Lpointer_pc:
    add r3, pc
    ldr r3, [r3]
    bic r3, r3, #1
    ldr r4, [r3]
    ldr r2, .Lhelper_word
    cmp r4, r2
    bne .Ldeny
    ldr r2, .Laudit_delta
    add r3, r3, r2
    adr r6, .Lstub_words
    ldm r3, {r2, r4, r5, r12}
    ldr lr, [r6]
    cmp r2, lr
    bne .Ldeny
    ldr lr, [r6, #4]
    cmp r4, lr
    bne .Ldeny
    ldr lr, [r6, #8]
    cmp r5, lr
    bne .Ldeny
    ldr lr, [r6, #12]
    cmp r12, lr
    bne .Ldeny
    blx r3
    movs r0, #1
    pop {r4, r5, r6, pc}
.Ldeny:
    movs r0, #0
    pop {r4, r5, r6, pc}
.align 2
.Lpointer_delta:
    .word 0x3c210-(.Lpointer_pc+4)
.Lhelper_word:
    .word 0xaf03b5f0
.Laudit_delta:
    .word 0x4ab4
.Lstub_words:
    .word 0xe59fc004, 0xe08fc00c, 0xe59cf000, 0x2d99b84
.section .note.GNU-stack,"",%progbits
