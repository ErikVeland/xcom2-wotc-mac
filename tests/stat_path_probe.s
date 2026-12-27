// A distinct x86 stat return address; never use the fixture symbol in production.
.text
.globl _fixture_stat_target, _fixture_stat_return
.p2align 4
_fixture_stat_target:
 pushq %rbp
 movq %rsp,%rbp
 callq _stat$INODE64
_fixture_stat_return:
 popq %rbp
 retq
