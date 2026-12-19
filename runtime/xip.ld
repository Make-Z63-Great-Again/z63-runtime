/* Restricted AArch64 XIP linker script for Z6III-runtime runtime/*.c (SPEC-ARCHITECTURE.md §2.1).
 *
 * Rules enforced at link time:
 * 1. Only RX (.text + .rodata) is emitted into the single PT_LOAD segment.
 * 2. Zero hardcoded firmware addresses: Z63_XIP_BASE and Z63_XIP_MAX_SIZE are supplied
 *    by the profile build (--defsym) and default to 0x0 / 64 KiB for standalone verification.
 * 3. Any writable static data (.data, .sdata, .got, .tdata, .init_array, .fini_array) or
 *    zero-initialized static data (.bss, .sbss, .tbss, COMMON) triggers an immediate link failure
 *    via explicit ASSERT.
 */
OUTPUT_FORMAT("elf64-littleaarch64")
OUTPUT_ARCH(aarch64)
ENTRY(z63_runtime_init)

Z63_XIP_BASE     = DEFINED(Z63_XIP_BASE)     ? Z63_XIP_BASE     : 0x00000000;
Z63_XIP_MAX_SIZE = DEFINED(Z63_XIP_MAX_SIZE) ? Z63_XIP_MAX_SIZE : 0x00010000;

PHDRS
{
    rx PT_LOAD FLAGS(5); /* PF_R | PF_X */
}

SECTIONS
{
    . = Z63_XIP_BASE;
    __xip_start = .;

    .text : ALIGN(16)
    {
        __text_start = .;
        KEEP(*(.text.entry))
        *(.text .text.*)
        __text_end = .;
    } :rx

    .rodata : ALIGN(16)
    {
        __rodata_start = .;
        *(.rodata .rodata.*)
        . = ALIGN(16);
        __rodata_end = .;
    } :rx

    __xip_end = .;

    /* Capture any accidental writable or BSS sections to fail the build via ASSERT below. */
    .data (NOLOAD) :
    {
        __data_start = .;
        *(.data .data.* .sdata .sdata.*)
        *(.tdata .tdata.*)
        *(.got .got.* .plt .plt.*)
        *(.init_array .init_array.* .fini_array .fini_array.*)
        __data_end = .;
    }

    .bss (NOLOAD) :
    {
        __bss_start = .;
        *(.bss .bss.* .sbss .sbss.*)
        *(.tbss .tbss.*)
        *(COMMON)
        __bss_end = .;
    }

    .relocs_forbidden (NOLOAD) :
    {
        __relocs_start = .;
        *(.rela.* .rel.* .dynamic)
        __relocs_end = .;
    }

    /DISCARD/ :
    {
        *(.comment)
        *(.note.*)
        *(.eh_frame*)
        *(.ARM.attributes)
    }
}

ASSERT((__data_end - __data_start) == 0,
       "XIP violation: writable .data / .got / init_array must be 0 bytes")
ASSERT((__bss_end - __bss_start) == 0,
       "XIP violation: .bss / COMMON must be 0 bytes")
ASSERT((__relocs_end - __relocs_start) == 0,
       "XIP violation: dynamic relocations are forbidden in XIP core")
ASSERT((__xip_end - __xip_start) > 0,
       "XIP error: empty XIP image")
ASSERT((__xip_end - __xip_start) <= Z63_XIP_MAX_SIZE,
       "XIP violation: core image exceeds Z63_XIP_MAX_SIZE")
