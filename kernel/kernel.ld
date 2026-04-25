/* =============================================================================
 * NexusOS Kernel Linker Script (kernel.ld)
 * =============================================================================
 * The kernel is linked as a position-dependent executable starting at 1 MiB.
 * The bootloader copies PT_LOAD segments to their physical addresses before
 * jumping to the entry point.
 *
 * Memory layout:
 *   1 MiB (0x100000)  .text  (code)
 *                     .rodata
 *                     .data
 *                     .bss   (zeroed by entry.asm before calling kmain)
 * ============================================================================= */

OUTPUT_FORMAT("elf64-x86-64")
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)

KERNEL_BASE = 0x0000000000100000;   /* 1 MiB physical/virtual */

SECTIONS {
    . = KERNEL_BASE;

    /* ── Code ────────────────────────────────────────────────────────── */
    .text ALIGN(4096) : {
        KEEP(*(.text.entry))        /* entry.asm _start must come first */
        *(.text .text.*)
    }

    /* ── Read-only data ──────────────────────────────────────────────── */
    .rodata ALIGN(4096) : {
        *(.rodata .rodata.*)
    }

    /* ── Writable data ───────────────────────────────────────────────── */
    .data ALIGN(4096) : {
        *(.data .data.*)
    }

    /* ── BSS (zeroed by entry.asm) ───────────────────────────────────── */
    .bss ALIGN(4096) : {
        _bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        _bss_end = .;
    }

    /* ── Discard ─────────────────────────────────────────────────────── */
    /DISCARD/ : {
        *(.comment)
        *(.eh_frame)
        *(.note*)
    }
}