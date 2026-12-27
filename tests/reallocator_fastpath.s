.text
.p2align 4
.globl _original_resize
_original_resize:
    pushq %rbp
    movq %rsp,%rbp
    pushq %r15
    pushq %r14
    pushq %rbx
    pushq %rax
    movq %rsi,%r14
    movq %rdi,%rbx
    testq %rbx,%rbx
    je 1f
    testq %r14,%r14
    jne 1f
    movq %rbx,%rdi
    callq _free
    xorl %r15d,%r15d
    jmp 5f
1:  cmpq $8,%rdx
    movl $8,%esi
    cmovaq %rdx,%rsi
    leaq -32(%rbp),%rdi
    movq %r14,%rdx
    callq _posix_memalign
    testl %eax,%eax
    je 4f
    movq $0,-32(%rbp)
    xorl %r15d,%r15d
    testq %rbx,%rbx
    je 5f
2:  testq %r15,%r15
    je 3f
    movq %rbx,%rdi
    callq _malloc_size
    cmpq %r14,%rax
    cmovbq %rax,%r14
    movq %r15,%rdi
    movq %rbx,%rsi
    movq %r14,%rdx
    callq _memcpy
3:  movq %rbx,%rdi
    callq _free
    jmp 5f
4:  movq -32(%rbp),%r15
    testq %rbx,%rbx
    jne 2b
5:  movq %r15,%rax
    addq $8,%rsp
    popq %rbx
    popq %r14
    popq %r15
    popq %rbp
    retq
.p2align 4
.globl _candidate_resize
_candidate_resize:
    pushq %rbp
    movq %rsp,%rbp
    pushq %r15
    pushq %r14
    pushq %rbx
    pushq %rax
    movq %rsi,%r14
    movq %rdi,%rbx
    testq %rbx,%rbx
    je 1f
    testq %r14,%r14
    je 6f
    cmpq $8,%rdx
    jbe 7f
1:  # reuse the qualified allocator wrapper, same clamped alignment/return
    movq %r14,%rdi
    movq %rdx,%rsi
    callq _candidate_alloc
    movq %rax,%r15
    testq %rbx,%rbx
    je 5f
    testq %r15,%r15
    je 3f
    movq %rbx,%rdi
    callq _malloc_size
    cmpq %r14,%rax
    cmovbq %rax,%r14
    movq %r15,%rdi
    movq %rbx,%rsi
    movq %r14,%rdx
    callq _memcpy
3:  movq %rbx,%rdi
    callq _free
    jmp 5f
6:  xorl %r15d,%r15d
    jmp 3b
7:  # libc realloc preserves allocation content; legacy free on failure
    callq ___error
    movq %rax,%r15
    movl (%rax),%eax
    movl %eax,-32(%rbp)
    movq %rbx,%rdi
    movq %r14,%rsi
    callq _realloc
    testq %rax,%rax
    jne 8f
    movq %rbx,%rdi
    callq _free
    xorl %eax,%eax
8:  movl -32(%rbp),%ecx
    movl %ecx,(%r15)
    jmp 9f
5:  movq %r15,%rax
9:  popq %rcx
    popq %rbx
    popq %r14
    popq %r15
    popq %rbp
    retq
.globl _candidate_resize_end
_candidate_resize_end:
