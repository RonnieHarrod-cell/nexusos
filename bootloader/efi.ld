/* =============================================================================
 * NexusOS — EFI Linker Script (efi.ld)
 * =============================================================================
 * Replaces gnu-efi's elf_x86_64_efi.lds entirely.
 *
 * Produces a relocatable ELF shared object that objcopy can convert to PE32+.
 * Key requirements for EFI PE32+ conversion:
 *   - Image base 0 (relocations handle the rest)
 *   - .reloc section must exist (PE32+ base relocation table)
 *   - Sections must be page-aligned
 * ============================================================================= */

OUTPUT_FORMAT("elf64-x86-64")
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)

SECTIONS {
    . = 0;

    .text : {
        _text = .;
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4096);
        _etext = .;
    }

    .sdata : {
        _data = .;
        *(.sdata)
    }

    .data : {
        *(.data .data.*)
        . = ALIGN(4096);
    }

    /* Dynamic linking info needed for PE32+ relocation */
    .dynamic : { *(.dynamic) }
    .dynsym  : { *(.dynsym)  }
    .dynstr  : { *(.dynstr)  }
    .rel     : { *(.rel .rel.*) }
    .rela    : { *(.rela .rela.*) }

    /* PE32+ base relocation table — MUST exist for UEFI ASLR */
    .reloc : {
        *(.reloc)
    }

    _edata = .;

    .bss : {
        _bss = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4096);
        _ebss = .;
    }

    _end = .;

    /* Discard everything else */
    /DISCARD/ : {
        *(.comment)
        *(.eh_frame)
        *(.note*)
        *(.gnu*)
    }
}