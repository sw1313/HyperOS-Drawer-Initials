// Entry is the return block of the drawer controller on build 801030311.
// Existing results, heap base and the lowercased query are still in its frame.
// The scalar-only leaf preserves x19..x29 and all vector registers. Save x15
// separately because Dart uses it for its managed stack, unlike the C ABI.
.text
.p2align 2
.global drawer_results_ready
.hidden drawer_results_ready, next_candidate, drawer_append
.type drawer_results_ready,%function
drawer_results_ready:
    bti jc
    stp x15, x30, [sp, #-16]!
    ldur x2, [x29, #-8]
    lsl x4, x28, #32
    bl next_candidate
    ldp x15, x30, [sp], #16
    cbz x0, .Ldone
    // Re-enter the launcher's normal append, capacity growth and GC barrier.
    // The encoded cursor makes the following loop return here after one append.
    stur x0, [x29, #-0x28]
    stur x1, [x29, #-0x20]
    adrp x16, drawer_append
    ldr x16, [x16, :lo12:drawer_append]
    br x16
.Ldone:
    ldur x0, [x29, #-0x10]
    mov x2, x0
    mov x15, x29
    ldp x29, x30, [x15], #16
    ret
.size drawer_results_ready, .-drawer_results_ready

.section .rodata,"a",%progbits
.global initials_begin, initials_end
.hidden initials_begin, initials_end
initials_begin:
.incbin "initials.bin"
initials_end:
.section .note.GNU-stack,"",%progbits
