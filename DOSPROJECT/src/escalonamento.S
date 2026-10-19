#if !defined(__x86_64__) || !defined(_WIN64)
#error This scheduler requires the Windows x64 ABI.
#endif

    .text
    .globl switch_context
switch_context:
    movq %rsp, 0(%rcx)
    movq %rbx, 8(%rcx)
    movq %rbp, 16(%rcx)
    movq %rsi, 24(%rcx)
    movq %rdi, 32(%rcx)
    movq %r12, 40(%rcx)
    movq %r13, 48(%rcx)
    movq %r14, 56(%rcx)
    movq %r15, 64(%rcx)
    movdqu %xmm6, 72(%rcx)
    movdqu %xmm7, 88(%rcx)
    movdqu %xmm8, 104(%rcx)
    movdqu %xmm9, 120(%rcx)
    movdqu %xmm10, 136(%rcx)
    movdqu %xmm11, 152(%rcx)
    movdqu %xmm12, 168(%rcx)
    movdqu %xmm13, 184(%rcx)
    movdqu %xmm14, 200(%rcx)
    movdqu %xmm15, 216(%rcx)
    stmxcsr 232(%rcx)
    fnstcw 236(%rcx)

    ldmxcsr 232(%rdx)
    fldcw 236(%rdx)
    movdqu 72(%rdx), %xmm6
    movdqu 88(%rdx), %xmm7
    movdqu 104(%rdx), %xmm8
    movdqu 120(%rdx), %xmm9
    movdqu 136(%rdx), %xmm10
    movdqu 152(%rdx), %xmm11
    movdqu 168(%rdx), %xmm12
    movdqu 184(%rdx), %xmm13
    movdqu 200(%rdx), %xmm14
    movdqu 216(%rdx), %xmm15
    movq 8(%rdx), %rbx
    movq 16(%rdx), %rbp
    movq 24(%rdx), %rsi
    movq 32(%rdx), %rdi
    movq 40(%rdx), %r12
    movq 48(%rdx), %r13
    movq 56(%rdx), %r14
    movq 64(%rdx), %r15
    movq 0(%rdx), %rsp
    ret

    .globl inicializar_contexto
inicializar_contexto:
    movq %rcx, %rax
    andq $-16, %r8
    subq $48, %r8
    movq %rdx, 0(%r8)
    leaq tarefa_encerrada(%rip), %r10
    movq %r10, 8(%r8)
    movq %r8, 0(%rax)
    movq $0, 8(%rax)
    movq $0, 16(%rax)
    movq $0, 24(%rax)
    movq $0, 32(%rax)
    movq $0, 40(%rax)
    movq $0, 48(%rax)
    movq $0, 56(%rax)
    movq $0, 64(%rax)
    movdqu %xmm6, 72(%rax)
    movdqu %xmm7, 88(%rax)
    movdqu %xmm8, 104(%rax)
    movdqu %xmm9, 120(%rax)
    movdqu %xmm10, 136(%rax)
    movdqu %xmm11, 152(%rax)
    movdqu %xmm12, 168(%rax)
    movdqu %xmm13, 184(%rax)
    movdqu %xmm14, 200(%rax)
    movdqu %xmm15, 216(%rax)
    stmxcsr 232(%rax)
    fnstcw 236(%rax)
    ret

tarefa_encerrada:
    subq $32, %rsp
    xorl %ecx, %ecx
    call exit
    ud2

    .globl calcasm_asm
calcasm_asm:
    movl %ecx, %eax
    cmpb $'+', %r8b
    je .Lsoma
    cmpb $'-', %r8b
    je .Lsubtrai
    cmpb $'*', %r8b
    je .Lmultiplica
    cmpb $'/', %r8b
    je .Ldivide
    xorl %eax, %eax
    ret

.Lsoma:
    addl %edx, %eax
    ret
.Lsubtrai:
    subl %edx, %eax
    ret
.Lmultiplica:
    imull %edx, %eax
    ret
.Ldivide:
    movl %edx, %r9d
    cdq
    idivl %r9d
    ret
