/* The loader metadata and exception transfer have an assembly ABI. The
 * comparison link places the C rtld_entry body directly after this header.
 */
    .section .text.rtld_nso_entry, "ax", %progbits
    .globl rtld_nso_entry
    .type rtld_nso_entry, %function
rtld_nso_entry:
    b .Lselect_entry
    .word rtld_mod0 - rtld_nso_entry
    .word rtld_metadata - rtld_nso_entry
.Lselect_entry:
    cmp x0, #0
    b.ne rtld_dispatch_exception
    .size rtld_nso_entry, . - rtld_nso_entry

    .section .text.rtld_dispatch_exception, "ax", %progbits
    .globl rtld_dispatch_exception
    .type rtld_dispatch_exception, %function
rtld_dispatch_exception:
    adrp x2, rtld_loader_ready
    add x2, x2, :lo12:rtld_loader_ready
    ldr w2, [x2]
    cbz w2, .Labort_exception
    adrp x2, rtld_user_exception_handler_slot
    ldr x2, [x2, :lo12:rtld_user_exception_handler_slot]
    cbz x2, .Labort_exception
    br x2
.Labort_exception:
    mov x0, #0xf801
    adrp x1, svc_return_from_exception
    add x1, x1, :lo12:svc_return_from_exception
    blr x1
.Lreturned:
    b .Lreturned
    .size rtld_dispatch_exception, . - rtld_dispatch_exception
