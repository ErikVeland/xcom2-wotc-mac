// x86_64 fixture yields with two distinct, disambiguated caller return addresses.
.text
.globl _fixture_pending_yield, _fixture_pending_return
.p2align 4
_fixture_pending_yield:
  pushq %rbp
  movq %rsp,%rbp
  callq _sched_yield
_fixture_pending_return:
  popq %rbp
  retq
.globl _fixture_unrelated_yield
.p2align 4
_fixture_unrelated_yield:
  pushq %rbp
  movq %rsp,%rbp
  callq _sched_yield
  nop
  popq %rbp
  retq
