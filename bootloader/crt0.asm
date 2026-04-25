; =============================================================================
; NexusOS — EFI CRT0 (crt0.asm)
; =============================================================================
; Real entry point called by UEFI firmware.
; Assembled with: nasm -f win64 (produces COFF object for lld-link)
;
; UEFI Microsoft x64 ABI:
;   RCX = EFI_HANDLE ImageHandle
;   RDX = EFI_SYSTEM_TABLE* SystemTable
; =============================================================================

bits 64
default rel

global _start
global efi_main_thunk
extern efi_main

section .text

_start:
    sub  rsp, 40        ; 32-byte shadow space + 8 bytes alignment
    call efi_main       ; RCX, RDX already set correctly by firmware
    add  rsp, 40
.hang:
    cli
    hlt
    jmp .hang
