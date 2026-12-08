.syntax unified
.arm
.text
.global pxe_trampoline
.type pxe_trampoline, %function
/* Stub input: r0-r3 = game arguments, r12 = service index.
 * Saved 24-byte frame: r0@0, r1@4, r2@8, r3@12, index@16, return@20.
 * C preserves its callee-saved registers according to the 32-bit ARM ABI. */
pxe_trampoline:
    push {r0-r3, r12, lr}
    /* Pass the service index first, followed by the original arguments. */
    mov r3, r2
    mov r2, r1
    mov r1, r0
    mov r0, r12
    sub sp, sp, #16
    /* Additional C arguments: original r3, original stack and return address.
     * Offsets include the 16-byte allocation and 24-byte saved frame. */
    ldr r12, [sp, #28]
    str r12, [sp]
    add r12, sp, #40
    str r12, [sp, #4]
    ldr r12, [sp, #36]
    str r12, [sp, #8]
    bl pxe_service
    add sp, sp, #16
    /* Replace only r0 with the result and return with ARM/Thumb interworking. */
    str r0, [sp]
    pop {r0-r3, r12, lr}
    bx lr
.size pxe_trampoline, .-pxe_trampoline
.section .note.GNU-stack,"",%progbits
