.text
.p2align 4
.globl _original_alloc
_original_alloc:
    pushq %rbp
    movq %rsp, %rbp
    subq $16, %rsp
    movq %rdi, %rax
    cmpq $8, %rsi
    movl $8, %ecx
    cmovbeq %rcx, %rsi
    leaq -8(%rbp), %rdi
    movq %rax, %rdx
    callq _posix_memalign
    testl %eax, %eax
    je 1f
    movq $0, -8(%rbp)
    xorl %eax, %eax
    addq $16, %rsp
    popq %rbp
    retq
1: movq -8(%rbp), %rax
    addq $16, %rsp
    popq %rbp
    retq
.p2align 4
.globl _candidate_alloc
_candidate_alloc:
    pushq %rbp
    movq %rsp, %rbp
    subq $16, %rsp
    cmpq $8, %rsi
    jbe 2f
    cmpq $16, %rsi
    je 2f
    # Every other alignment uses the original system call and failure result.
    movq %rdi, %rdx
    leaq -8(%rbp), %rdi
    callq _posix_memalign
    testl %eax, %eax
    jne 3f
    movq -8(%rbp), %rax
    leave
    retq
3:  xorl %eax, %eax
    leave
    retq
2:  movq %rdi, -8(%rbp)
    callq ___error
    movl (%rax), %ecx
    pushq %rax
    pushq %rcx
    movq -8(%rbp), %rdi
    callq _malloc
    popq %rcx
    popq %rdx
    movl %ecx, (%rdx)
    leave
    retq
.globl _candidate_end
_candidate_end:
