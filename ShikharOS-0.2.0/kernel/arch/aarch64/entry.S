.text
.balign 2048
.global vectors
vectors:
.rept 16
    b fatal
    .balign 128
.endr
fatal:
    mrs x2, esr_el1
    lsr x0, x2, #26
    mrs x1, elr_el1
    bl fault
