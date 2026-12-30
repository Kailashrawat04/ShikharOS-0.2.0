.text
.global install_tables
install_tables:
    cli
    lgdt (%rdi)
    pushq $8
    lea reload(%rip), %rax
    pushq %rax
    lretq
reload:
    mov $16, %ax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    lidt (%rsi)
    ret
.macro trap n
trap\n:
    .if (\n != 8) && (\n != 10) && (\n != 11) && (\n != 12) && (\n != 13) && (\n != 14) && (\n != 17) && (\n != 21) && (\n != 29) && (\n != 30)
        pushq $0
    .endif
    pushq $\n
    jmp fatal
.endm
.irp i,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32
    trap \i
.endr
fatal:
    testb $3,24(%rsp)
    jnz user_return
    cld
    pop %rdi
    pop %rdx
    pop %rsi
    and $-16,%rsp
    call fault
.section .rodata
.balign 8
.global handlers
handlers:
.irp i,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32
    .quad trap\i
.endr

/* The kernel opens the interrupt window only during idle. For a user
   process, save the same context as a software interrupt for scheduling. */
.text
.global timer_entry
timer_entry:
    push %rax
    mov $0x20, %al
    out %al, $0x20
    pop %rax
    incq timer_ticks(%rip)
    testb $3,8(%rsp)
    jnz trap32
    iretq
