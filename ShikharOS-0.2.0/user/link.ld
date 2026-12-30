ENTRY(_start)
PHDRS { text PT_LOAD FLAGS(5); }
SECTIONS {
    . = 0x400000;
    .text : { *(.text .text.*) *(.rodata .rodata.*) } :text
    /DISCARD/ : { *(.eh_frame* .note* .comment .llvm_addrsig) }
}
