.text
.macro FORWARD name
.p2align 4
.globl \name
.seh_proc \name
\name:
    subq $0x88, %rsp
    .seh_stackalloc 0x88
    .seh_endprologue
    movq %rcx, 0x20(%rsp)
    movq %rdx, 0x28(%rsp)
    movq %r8,  0x30(%rsp)
    movq %r9,  0x38(%rsp)
    movdqu %xmm0, 0x40(%rsp)
    movdqu %xmm1, 0x50(%rsp)
    movdqu %xmm2, 0x60(%rsp)
    movdqu %xmm3, 0x70(%rsp)
    leaq .Lname_\name(%rip), %rcx
    call ScreenPatchResolveVersion
    movq 0x20(%rsp), %rcx
    movq 0x28(%rsp), %rdx
    movq 0x30(%rsp), %r8
    movq 0x38(%rsp), %r9
    movdqu 0x40(%rsp), %xmm0
    movdqu 0x50(%rsp), %xmm1
    movdqu 0x60(%rsp), %xmm2
    movdqu 0x70(%rsp), %xmm3
    addq $0x88, %rsp
    testq %rax, %rax
    jz .Lmissing_\name
    jmp *%rax
.Lmissing_\name:
    ret
.seh_endproc
.section .rdata,"dr"
.Lname_\name:
    .asciz "\name"
.text
.endm

FORWARD GetFileVersionInfoA
FORWARD GetFileVersionInfoByHandle
FORWARD GetFileVersionInfoExA
FORWARD GetFileVersionInfoExW
FORWARD GetFileVersionInfoSizeA
FORWARD GetFileVersionInfoSizeExA
FORWARD GetFileVersionInfoSizeExW
FORWARD GetFileVersionInfoSizeW
FORWARD GetFileVersionInfoW
FORWARD VerFindFileA
FORWARD VerFindFileW
FORWARD VerInstallFileA
FORWARD VerInstallFileW
FORWARD VerLanguageNameA
FORWARD VerLanguageNameW
FORWARD VerQueryValueA
FORWARD VerQueryValueW
