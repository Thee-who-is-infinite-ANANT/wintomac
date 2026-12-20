# int fh4_frame(int mode): two locals with destructors and two nested try blocks, FH4 tables written by hand.
#   A; try { try { B; fh4_raise(10, mode); ~B } catch (int) { if (mode == 1) throw; } note } catch (int) {} ~A
# locals: [rsp+32] A, [rsp+36] B, [rsp+40] inner catch object, [rsp+44] mode, [rsp+48] outer catch object
    .intel_syntax noprefix
    .text
    .globl fh4_frame
    .def fh4_frame; .scl 2; .type 32; .endef
    .seh_proc fh4_frame
fh4_frame:
    .seh_handler __CxxFrameHandler4, @unwind, @except
    push rbx
    .seh_pushreg rbx
    sub rsp, 64
    .seh_stackalloc 64
    .seh_endprologue
    mov dword ptr [rsp+44], ecx
    mov dword ptr [rsp+40], 0
    mov dword ptr [rsp+48], 0
    mov dword ptr [rsp+32], 1
s0: nop
s1: nop
s2: mov dword ptr [rsp+36], 2
s3: mov ecx, 10
    mov edx, dword ptr [rsp+44]
    call fh4_raise
    nop
s2b: lea rcx, [rsp+36]
    call fh4_destroy
s1b: nop
after_inner:
    mov ecx, 0
    mov edx, dword ptr [rsp+40]
    call fh4_note
    nop
s0b: nop
after_outer:
    lea rcx, [rsp+32]
    call fh4_destroy
    mov eax, dword ptr [rsp+40]
    add eax, dword ptr [rsp+48]
    add rsp, 64
    pop rbx
    ret
    .seh_handlerdata                    # must follow the prologue directives
    .long funcinfo@IMGREL
    .text
    .seh_endproc

    .def inner_catch; .scl 3; .type 32; .endef
    .seh_proc inner_catch
inner_catch:
    sub rsp, 56
    .seh_stackalloc 56
    .seh_endprologue
    mov qword ptr [rsp+32], rdx
    mov ecx, 1
    mov edx, dword ptr [rdx+40]
    call fh4_note
    mov rax, qword ptr [rsp+32]
    cmp dword ptr [rax+44], 1
    jne 1f
    xor ecx, ecx
    xor edx, edx
    call _CxxThrowException
    int3
1:  lea rax, [rip+after_inner]
    add rsp, 56
    ret
    .seh_endproc

    .def outer_catch; .scl 3; .type 32; .endef
    .seh_proc outer_catch
outer_catch:
    sub rsp, 40
    .seh_stackalloc 40
    .seh_endprologue
    mov ecx, 2
    mov edx, dword ptr [rdx+48]
    call fh4_note
    lea rax, [rip+after_outer]
    add rsp, 40
    ret
    .seh_endproc

    .section .xdata,"dr"
funcinfo:
    .byte 0x18                          # unwind map | try map. cl /EHsc also sets EHs (0x20), but Wine's FH4 then skips
                                        # this frame's destructors when an FH3 caller catches, so it is left clear
    .long unwindmap@IMGREL, trymap@IMGREL, ipmap@IMGREL
unwindmap:                              # compressed (bytes back to the target state << 2 | type); value << 1
    .byte 6*2
    .byte 5*2                           # 0: ~A, to -1
    .long fh4_destroy@IMGREL
    .byte 32*2
    .byte 24*2                          # 1: outer try, to 0
    .byte 4*2                           # 2: inner try, to 1
    .byte 5*2                           # 3: ~B, to 2
    .long fh4_destroy@IMGREL
    .byte 36*2
    .byte 32*2                          # 4: inner catch, to 1
    .byte 60*2                          # 5: outer catch, to 0
trymap:                                 # tryLow, tryHigh, catchHigh, handlers
    .byte 2*2
    .byte 2*2, 3*2, 4*2
    .long inner_handlers@IMGREL
    .byte 1*2, 4*2, 5*2
    .long outer_handlers@IMGREL
inner_handlers:
    .byte 1*2
    .byte 6                             # has type and catch object
    .long int_type@IMGREL
    .byte 40*2
    .long inner_catch@IMGREL
outer_handlers:
    .byte 1*2
    .byte 6
    .long int_type@IMGREL
    .byte 48*2
    .long outer_catch@IMGREL
ipmap:                                  # (delta ip as a 4-byte compressed number, state + 1)
    .byte 9*2
    .long 7
    .byte 0
    .long ((s0 - fh4_frame) << 4) | 7
    .byte 1*2
    .long ((s1 - s0) << 4) | 7
    .byte 2*2
    .long ((s2 - s1) << 4) | 7
    .byte 3*2
    .long ((s3 - s2) << 4) | 7
    .byte 4*2
    .long ((s2b - s3) << 4) | 7
    .byte 3*2
    .long ((s1b - s2b) << 4) | 7
    .byte 2*2
    .long ((s0b - s1b) << 4) | 7
    .byte 1*2
    .long ((after_outer - s0b) << 4) | 7
    .byte 0

    .data
    .p2align 3
int_type:                               # TypeDescriptor of int
    .quad 0, 0
    .asciz ".H"
