/* Independently check integer callee-saved registers, stack restoration and
 * the returned traversal count around an actual generated-code call. */
#if defined(__linux__) && defined(__ELF__) && defined(__x86_64__)
.text
.globl layout_abi
.type layout_abi,@function
layout_abi:
    .byte 0xf3,0x0f,0x1e,0xfa
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    sub $8,%rsp
    mov %rsi,(%rsp)
    mov %rdi,%r11
    mov %rsi,%rdi
    mov $19,%rbx
    mov $23,%rbp
    mov $29,%r12
    mov $31,%r13
    mov $37,%r14
    mov $41,%r15
    call *%r11
    cmp (%rsp),%rax
    setne %dl
    cmp $19,%rbx
    setne %al
    or %al,%dl
    cmp $23,%rbp
    setne %al
    or %al,%dl
    cmp $29,%r12
    setne %al
    or %al,%dl
    cmp $31,%r13
    setne %al
    or %al,%dl
    cmp $37,%r14
    setne %al
    or %al,%dl
    cmp $41,%r15
    setne %al
    or %al,%dl
    movzbl %dl,%eax
    add $8,%rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
.size layout_abi,.-layout_abi
#elif defined(__linux__) && defined(__ELF__) && defined(__aarch64__)
.text
.globl layout_abi
.type layout_abi,%function
layout_abi:
    hint #34                       // BTI c, also accepted by older assemblers
    stp x19,x20,[sp,#-16]!
    stp x21,x22,[sp,#-16]!
    stp x23,x24,[sp,#-16]!
    stp x25,x26,[sp,#-16]!
    stp x27,x28,[sp,#-16]!
    stp x29,x30,[sp,#-16]!
    str x1,[sp,#-16]!
    mov x16,x0
    mov x0,x1
    mov x19,#19
    mov x20,#20
    mov x21,#21
    mov x22,#22
    mov x23,#23
    mov x24,#24
    mov x25,#25
    mov x26,#26
    mov x27,#27
    mov x28,#28
    mov x29,#29
    blr x16
    ldr x17,[sp],#16
    cmp x0,x17
    cset w0,ne
    .irp reg,19,20,21,22,23,24,25,26,27,28,29
        cmp x\reg,#\reg
        cset w1,ne
        orr w0,w0,w1
    .endr
    ldp x29,x30,[sp],#16
    ldp x27,x28,[sp],#16
    ldp x25,x26,[sp],#16
    ldp x23,x24,[sp],#16
    ldp x21,x22,[sp],#16
    ldp x19,x20,[sp],#16
    ret
.size layout_abi,.-layout_abi
#endif
#if defined(__ELF__)
#  if defined(__aarch64__)
.section .note.GNU-stack,"",%progbits
#  else
.section .note.GNU-stack,"",@progbits
#  endif
#endif
