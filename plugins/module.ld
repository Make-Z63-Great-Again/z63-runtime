/* AArch64 PIE module linker script for Z6III-runtime .zmod v1 plugins.
 *
 * Produces a 4 KiB page-aligned ET_DYN PIE ELF with strict W^X segment separation:
 *   Segment 0 (:rx, PF_R | PF_X): .text
 *   Segment 1 (:ro, PF_R):        .rodata + ELF dynamic read-only metadata (.rela.dyn, .dynsym, .dynstr, hashes)
 *   Segment 2 (:rw, PF_R | PF_W): .dynamic + .data (.data.rel.ro, .got, .data) followed by zero-filled .bss
 *
 * Converted to .zmod v1 by plugins/tools/elf_to_zmod.py.
 */
OUTPUT_FORMAT("elf64-littleaarch64")
OUTPUT_ARCH(aarch64)
ENTRY(zmod_entry)
EXTERN(zmod_entry)

PHDRS
{
    rx  PT_LOAD    FLAGS(5); /* PF_R | PF_X */
    ro  PT_LOAD    FLAGS(4); /* PF_R */
    rw  PT_LOAD    FLAGS(6); /* PF_R | PF_W */
    dyn PT_DYNAMIC FLAGS(6); /* PF_R | PF_W */
}

SECTIONS
{
    . = 0x00000000;
    __module_start = .;

    .text : ALIGN(4096)
    {
        __text_start = .;
        KEEP(*(.text.zmod_entry))
        *(.text .text.*)
        . = ALIGN(4);
        __text_end = .;
    } :rx

    . = ALIGN(4096);
    .rodata : ALIGN(4096)
    {
        __rodata_start = .;
        *(.rodata .rodata.*)
        __rodata_end = .;
    } :ro

    .rela.dyn : ALIGN(8)
    {
        *(.rela.dyn .rela.*)
    } :ro

    .dynsym   : ALIGN(8) { *(.dynsym) } :ro
    .dynstr   : ALIGN(1) { *(.dynstr) } :ro
    .gnu.hash : ALIGN(8) { *(.gnu.hash) } :ro
    .hash     : ALIGN(4) { *(.hash) } :ro

    . = ALIGN(4096);
    .dynamic  : ALIGN(4096)
    {
        *(.dynamic)
    } :rw :dyn

    .data : ALIGN(8)
    {
        __data_start = .;
        *(.data.rel.ro .data.rel.ro.*)
        *(.got .got.*)
        *(.data .data.* .sdata .sdata.*)
        . = ALIGN(8);
        __data_end = .;
    } :rw

    .bss : ALIGN(16)
    {
        __bss_start = .;
        *(.bss .bss.* .sbss .sbss.* COMMON)
        __bss_end = .;
    } :rw

    __module_end = .;

    /DISCARD/ :
    {
        *(.comment)
        *(.note.*)
        *(.eh_frame*)
        *(.ARM.attributes)
        *(.plt .plt.* .rela.plt)
    }
}

ASSERT(DEFINED(zmod_entry),
       "Module link error: required entry symbol zmod_entry is not defined")
ASSERT((__text_end - __text_start) > 0,
       "Module link error: .text segment is empty")
ASSERT((__module_end - __module_start) <= 0x00400000,
       "Module link error: loaded image size exceeds 4 MiB ZMOD_MAX_IMAGE_SIZE")
