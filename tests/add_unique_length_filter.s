// Synthetic x86 fixture: raw-count filter and ordered scan, no engine code writes.
// Match predicate from the observed caller: (a ? a-1 : 0) == (b ? b-1 : 0).
.text
.macro ORIGINAL
 leal -1(%rdx),%esi
 testl %edx,%edx
 cmovel %edx,%esi
 leal -1(%rax),%edi
 testl %eax,%eax
 cmovel %eax,%edi
 cmpl %edi,%esi
.endm
.macro CANDIDATE match,skip
 cmpl %eax,%edx
 je \match
 movl %eax,%esi
 orl %edx,%esi
 cmpl $1,%esi
 nop
 ja \skip
.endm
.globl _length_original
_length_original:
 movl %edi,%eax
 movl %esi,%edx
 ORIGINAL
 sete %al
 movzbl %al,%eax
 retq

.globl _length_candidate
_length_candidate:
 movl %edi,%eax
 movl %esi,%edx
.globl _length_candidate_start
_length_candidate_start:
 CANDIDATE 1f,2f
 // Model the exact pinned spatial bounds: match at +20, skip at +141.
 .fill 6,1,0x90
1:
 movl $1,%eax
 retq
 .fill 115,1,0x90
2:
 xorl %eax,%eax
 retq
.globl _length_candidate_end
_length_candidate_end:

// uint64_t scan(const Entry*,size_t,uint32_t): count all matching raw lengths.
// Pointer positions 0 .. count-1 visited in identical order, no reads of data pointers.
// Body saves arguments in scratch/caller-saved registers so the macro uses same registers.
.macro SCAN NAME, FAST
.globl \NAME
\NAME:
 movq %rdi,%r9
 movq %rsi,%r10
 movl %edx,%eax
 xorl %r8d,%r8d
 xorl %ecx,%ecx
 testq %r10,%r10
 je 4f
.p2align 4
3:
 movl 8(%r9),%edx
 .if \FAST
 CANDIDATE 5f,6f
5:
 .else
 ORIGINAL
 jne 6f
 .endif
 incq %r8
6:
 addq $16,%r9
 incq %rcx
 cmpq %r10,%rcx
 jb 3b
4:
 movq %r8,%rax
 retq
.endm
SCAN _scan_original,0
SCAN _scan_candidate,1
