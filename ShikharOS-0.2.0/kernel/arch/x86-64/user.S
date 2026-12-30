/* The only user ELF files allowed in this release are embedded at link time. */
#define Q_(s) #s
#define Q(s) Q_(s)
.section .rodata
.global elf_hello,elf_counter,elf_fault,elf_compute,elf_end
elf_hello:
    .incbin Q(BUILD_DIR/user/hello.elf)
elf_counter:
    .incbin Q(BUILD_DIR/user/counter.elf)
elf_fault:
    .incbin Q(BUILD_DIR/user/fault-demo.elf)
elf_compute:
    .incbin Q(BUILD_DIR/user/compute.elf)
elf_end:

.bss
.balign 8
host_stack: .quad 0
host_cr3: .quad 0
current_ctx: .quad 0
.text
.global enter_task, user_gate, user_return
/* RDI points to a saved frame. RSI holds the task's root page table. */
enter_task:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    mov %rsp,host_stack(%rip)
    mov %cr3,%rax
    mov %rax,host_cr3(%rip)
    mov %rdi,current_ctx(%rip)
    mov %rsi,%cr3
    mov $0x1b,%eax
    mov %ax,%ds
    mov %ax,%es
    mov %rdi,%rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %r11
    pop %r10
    pop %r9
    pop %r8
    pop %rdi
    pop %rsi
    pop %rbp
    pop %rbx
    pop %rdx
    pop %rcx
    pop %rax
    add $16,%rsp
    iretq
user_gate:
    pushq $0
    pushq $128
user_return:
    cld
    push %rax
    push %rcx
    push %rdx
    push %rbx
    push %rbp
    push %rsi
    push %rdi
    push %r8
    push %r9
    push %r10
    push %r11
    push %r12
    push %r13
    push %r14
    push %r15
    mov $0x10,%eax
    mov %ax,%ds
    mov %ax,%es
    mov host_cr3(%rip),%rax
    mov %rax,%cr3
    mov %rsp,%rsi
    mov current_ctx(%rip),%rdi
    mov $22,%ecx
    rep movsq
    mov host_stack(%rip),%rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
