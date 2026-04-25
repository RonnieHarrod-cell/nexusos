; =============================================================================
; NexusOS — Kernel Entry Point (entry.asm)
; =============================================================================
; The UEFI bootloader calls:  ((KernelEntry)entry)(&BootInfo)
; Using Microsoft x64 ABI → NexusBootInfo* lands in RCX.
;
; This stub:
;   1. Saves the boot info pointer
;   2. Installs a clean kernel stack
;   3. Zeroes .bss
;   4. Calls kmain(NexusBootInfo*) in SysV AMD64 ABI (arg in RDI)
; =============================================================================

global _start
global halt_cpu
extern kmain
extern _bss_start
extern _bss_end

KERNEL_STACK_SIZE equ 0x10000          ; 64 KiB initial kernel stack

section .text
bits 64

_start:
    cli                                 ; no interrupts until IDT is set up

    ; Save NexusBootInfo* (RCX = Microsoft x64 first arg) in R15
    ; R15 is callee-saved in both ABIs — safe across our BSS zero loop
    mov  r15, rcx

    ; Switch to our own kernel stack
    lea  rsp, [rel _kernel_stack_top]

    ; Zero the BSS section
    lea  rdi, [rel _bss_start]
    lea  rcx, [rel _bss_end]
    sub  rcx, rdi                       ; rcx = byte count
    xor  eax, eax
    rep  stosb

    ; Call kmain(NexusBootInfo*) — SysV AMD64: first arg in RDI
    cld
    mov  rdi, r15
    call kmain

    ; Should never return — halt all execution
.hang:
    cli
    hlt
    jmp .hang

; ── halt_cpu ──────────────────────────────────────────────────────────────────
; void halt_cpu(void)  — permanently halt this CPU core
halt_cpu:
    cli
    hlt
    jmp halt_cpu

; ── Kernel stack ──────────────────────────────────────────────────────────────
section .bss
align 16
_kernel_stack_bottom:
    resb KERNEL_STACK_SIZE
_kernel_stack_top:

section .note.GNU-stack noalloc noexec nowrite progbits
