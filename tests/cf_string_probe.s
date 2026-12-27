.text
.macro WRAP NAME, TARGET, EDGE
.globl \NAME
.globl \EDGE
\NAME:
 pushq %rbp
 movq %rsp,%rbp
 callq \TARGET
\EDGE:
 popq %rbp
 retq
.endm
WRAP _fixture_create,_CFStringCreateWithBytes,_fixture_create_edge
WRAP _fixture_copy,_CFStringCreateMutableCopy,_fixture_copy_edge
WRAP _fixture_find,_CFStringFindWithOptions,_fixture_find_edge
WRAP _fixture_input_create,_fixture_create,_fixture_reverse_input
WRAP _fixture_char_create,_fixture_create,_fixture_char_edge
WRAP _fixture_reverse_char_create,_fixture_char_create,_fixture_reverse_char
WRAP _fixture_input_copy,_fixture_copy,_fixture_input_copy_return
WRAP _fixture_reverse_find_call,_fixture_find,_fixture_reverse_find
