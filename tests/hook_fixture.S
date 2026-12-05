.text
.p2align 4
.globl HookFixture
HookFixture:
    movq %rbx, 0x10(%rsp)
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rcx, %rax
    addq %rdx, %rax
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rdi
    popq %rsi
    popq %rbp
    movq 0x10(%rsp), %rbx
    ret

.p2align 4
.globl NightStepFixture
NightStepFixture:
    movq %rdx, 0x10(%rsp)
    movq %rcx, 0x08(%rsp)
    pushq %rbp
    pushq %rbx
    pushq %rsi
    pushq %rdi
    pushq %r12
    movq %rcx, %rax
    addq %rdx, %rax
    popq %r12
    popq %rdi
    popq %rsi
    popq %rbx
    popq %rbp
    ret

.p2align 4
.globl DayStepFixture
DayStepFixture:
    .byte 0x48, 0x8B, 0xC4 # mov rsp -> rax, same encoding as the inspected MSVC prologue
    movq %rbx, 0x10(%rax)
    movq %rcx, 0x08(%rax)
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r12
    movq %rcx, %rax
    addq %rdx, %rax
    popq %r12
    popq %rdi
    popq %rsi
    popq %rbp
    movq 0x10(%rsp), %rbx
    ret

.p2align 4
.globl RenderTargetFixture
RenderTargetFixture:
    .byte 0x48, 0x8B, 0xC4
    movq %rbx, 0x20(%rax)
    movq %rdx, 0x10(%rax)
    movq %rcx, 0x08(%rax)
    pushq %rbp
    movq 0x28(%rax), %r10
    movq %rcx, %rax
    addq %rdx, %rax
    addq %r8, %rax
    addq %r9, %rax
    addq %r10, %rax
    popq %rbp
    movq 0x20(%rsp), %rbx
    ret

.p2align 4
.globl AuraUpdateFixture
AuraUpdateFixture:
    .byte 0x48, 0x8B, 0xC4
    movq %rbx, 0x20(%rax)
    movq %r8, 0x18(%rax)
    movq %rdx, 0x10(%rax)
    movq %rcx, 0x08(%rax)
    pushq %rbp
    movq 0x28(%rax), %r10
    movq %rcx, %rax
    addq %rdx, %rax
    addq %r8, %rax
    addq %r9, %rax
    addq %r10, %rax
    popq %rbp
    movq 0x20(%rsp), %rbx
    ret
