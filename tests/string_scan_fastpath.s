// Original scalar UTF-16 comparison reconstructed from pinned x86 routine.
// Darwin __tolower on each pair, compare low 16 bits; return original raw difference.
.text
.p2align 4
.globl _original_compare
_original_compare:
 pushq %rbp
 movq %rsp,%rbp
 pushq %r15
 pushq %r14
 pushq %rbx
 pushq %rax
 movq %rsi,%r14
 movq %rdi,%rbx
1:
 movzwl (%rbx),%eax
 movzwl (%r14),%ecx
 testw %ax,%ax
 jz 3f
 testw %cx,%cx
 jz 3f
 movzwl %ax,%edi
 callq ___tolower
 movl %eax,%r15d
 movzwl (%r14),%edi
 callq ___tolower
 cmpw %ax,%r15w
 jne 2f
 addq $2,%r14
 addq $2,%rbx
 jmp 1b
2:
 movzwl (%rbx),%eax
 movzwl (%r14),%ecx
3:
 subl %ecx,%eax
 addq $8,%rsp
 popq %rbx
 popq %r14
 popq %r15
 popq %rbp
 retq

// Keep identical frame layout, stack alignment, saved registers and slow path.
// Only identical, nonzero ASCII raw code units skip the two original fold calls.
.p2align 4
.globl _candidate_compare
_candidate_compare:
 pushq %rbp
 movq %rsp,%rbp
 pushq %r15
 pushq %r14
 pushq %rbx
 pushq %rax
 movq %rsi,%r14
 movq %rdi,%rbx
4:
 movzwl (%rbx),%eax
 movzwl (%r14),%ecx
 testw %ax,%ax
 jz 8f
 testw %cx,%cx
 jz 8f
 cmpw %cx,%ax
 jne 5f
 cmpw $127,%ax
 jbe 6f
5:
 movzwl %ax,%edi
 callq ___tolower
 movl %eax,%r15d
 movzwl (%r14),%edi
 callq ___tolower
 cmpw %ax,%r15w
 jne 7f
6:
 addq $2,%r14
 addq $2,%rbx
 jmp 4b
7:
 movzwl (%rbx),%eax
 movzwl (%r14),%ecx
8:
 subl %ecx,%eax
 addq $8,%rsp
 popq %rbx
 popq %r14
 popq %r15
 popq %rbp
 retq
.globl _candidate_compare_end
_candidate_compare_end:
