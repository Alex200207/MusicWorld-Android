.syntax unified
.arm
.text
.global pxe_trampoline
.type pxe_trampoline, %function
/* Entrada del stub: r0-r3 = argumentos del juego, r12 = índice del servicio.
 * Guardado de 24 bytes: r0@0, r1@4, r2@8, r3@12, índice@16, retorno@20.
 * Los registros que C debe preservar siguen el ABI ARM de 32 bits. */
pxe_trampoline:
    push {r0-r3, r12, lr}
    /* C recibe primero el índice y después los argumentos originales. */
    mov r3, r2
    mov r2, r1
    mov r1, r0
    mov r0, r12
    sub sp, sp, #16
    /* Argumentos adicionales de C: r3 original, pila original y retorno.
     * Los offsets incluyen los 16 bytes reservados y los 24 del push. */
    ldr r12, [sp, #28]
    str r12, [sp]
    add r12, sp, #40
    str r12, [sp, #4]
    ldr r12, [sp, #36]
    str r12, [sp, #8]
    bl pxe_service
    add sp, sp, #16
    /* Sustituir solo r0 por el resultado y volver con interworking ARM/Thumb. */
    str r0, [sp]
    pop {r0-r3, r12, lr}
    bx lr
.size pxe_trampoline, .-pxe_trampoline
.section .note.GNU-stack,"",%progbits
