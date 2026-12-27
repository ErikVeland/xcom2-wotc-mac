.text
.p2align 4
.globl _fixture_add_parent,_fixture_add_parent_return
_fixture_add_parent:
 pushq %rbp
 movq %rsp,%rbp
 callq _fixture_compare
_fixture_add_parent_return:
 popq %rbp
 retq
.p2align 4
.globl _fixture_other_parent
_fixture_other_parent:
 pushq %rbp
 movq %rsp,%rbp
 callq _fixture_compare
 nop
 popq %rbp
 retq
.p2align 4
.globl _fixture_compare,_fixture_fold_first_return,_fixture_fold_second_return
_fixture_compare:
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
_fixture_fold_first_return:
 movl %eax,%r15d
 movzwl (%r14),%edi
 callq ___tolower
_fixture_fold_second_return:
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
