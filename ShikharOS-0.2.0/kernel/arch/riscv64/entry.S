.text
.balign 4
.global vector_base
vector_base:
    csrr a0,scause
    csrr a1,sepc
    csrr a2,stval
    call fault
