OUTPUT_FORMAT("elf64-littleaarch64")
OUTPUT_ARCH(aarch64)

PHDRS
{
    text PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
}

SECTIONS
{
    . = 0;
    .text : ALIGN(4) { *(.text .text.*) } :text
    .rodata ALIGN(4096) : { *(.rodata .rodata.*) BYTE(0) } :rodata
    .forbidden (NOLOAD) :
    {
        *(.data .data.* .sdata .sdata.* .bss .bss.* .sbss .sbss.* COMMON)
        *(.got .got.* .plt .plt.* .init_array* .fini_array* .tdata* .tbss*)
        *(.dynamic .rel.* .rela.*)
    } :NONE
    /DISCARD/ : { *(.comment .note* .eh_frame* .ARM.attributes) }
}

ASSERT(SIZEOF(.forbidden) == 0, "image contains writable data or relocations")
ASSERT(SIZEOF(.text) >= 4, "image text is empty")
