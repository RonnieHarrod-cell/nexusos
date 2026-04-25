# =============================================================================
# NexusOS Makefile — Clang + lld-link + ld.lld, fully self-contained
# =============================================================================
# Dependencies (Ubuntu/Debian, including arm64 hosts):
#   sudo apt install clang lld nasm xorriso ovmf binutils
#
# No gnu-efi required. All files are in this repo.
#
# Bootloader: compiled to COFF (x86_64 Windows target), linked to PE32+
#             by lld-link directly — no ELF→PE conversion needed.
# Kernel:     compiled to ELF64, linked by ld.lld.
# =============================================================================

.PHONY: all bootloader kernel iso run run-debug clean

CC       := clang
LD       := ld.lld
LDLINK   := lld-link
NASM     := nasm

# ── Bootloader: COFF objects → PE32+ via lld-link ────────────────────────────
BFLAGS := \
    -target x86_64-pc-windows-msvc \
    -ffreestanding \
    -fno-stack-protector \
    -fshort-wchar \
    -mno-red-zone \
    -Ibootloader \
    -I. \
    -O2 \
    -Wall -Wextra \
    -Wno-unused-parameter \
    -Wno-unused-command-line-argument

BLDFLAGS := \
    -subsystem:efi_application \
    -entry:efi_main \
    -nodefaultlib

# ── Kernel: ELF64 via ld.lld ──────────────────────────────────────────────────
KFLAGS := \
    -target x86_64-unknown-none-elf \
    -ffreestanding \
    -fno-stack-protector \
    -fno-stack-check \
    -mno-red-zone \
    -mno-mmx -mno-sse -mno-sse2 \
    -mcmodel=large \
    -fno-pic \
    -O2 \
    -Wall -Wextra \
    -Ikernel \
    -I.

KLDFLAGS := \
    -nostdlib \
    -T kernel/kernel.ld \
    -z max-page-size=0x1000

# ── Paths ─────────────────────────────────────────────────────────────────────
BUILD_DIR      := build
ISO_DIR        := iso
ESP_DIR        := $(ISO_DIR)/EFI/BOOT
BOOTLOADER_EFI := $(ESP_DIR)/BOOTX64.EFI
KERNEL_ELF     := kernel/nexus.elf

# Auto-detect OVMF across distros/architectures
OVMF := $(firstword $(wildcard \
    /usr/share/ovmf/OVMF.fd \
    /usr/share/OVMF/OVMF_CODE_4M.fd \
    /usr/share/qemu/OVMF.fd))

all: iso

# ── Bootloader ────────────────────────────────────────────────────────────────
$(BUILD_DIR)/crt0.o: bootloader/crt0.asm
	@mkdir -p $(BUILD_DIR)
	$(NASM) -f win64 -o $@ $<

$(BUILD_DIR)/bootloader.o: bootloader/bootloader.c bootloader/uefi.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(BFLAGS) -c -o $@ $<

$(BOOTLOADER_EFI): $(BUILD_DIR)/crt0.o $(BUILD_DIR)/bootloader.o
	@mkdir -p $(ESP_DIR)
	$(LDLINK) $(BLDFLAGS) -out:$@ $^
	@echo "Bootloader: $@ ($$(wc -c < $@) bytes)"

bootloader: $(BOOTLOADER_EFI)

# ── Kernel ────────────────────────────────────────────────────────────────────
$(BUILD_DIR)/entry.o: kernel/entry.asm
	@mkdir -p $(BUILD_DIR)
	$(NASM) -f elf64 -o $@ $<

$(BUILD_DIR)/kmain.o: kernel/kmain.c
	$(CC) $(KFLAGS) -c -o $@ $<

$(BUILD_DIR)/fb.o: kernel/fb.c
	$(CC) $(KFLAGS) -c -o $@ $<

KERNEL_OBJS := $(BUILD_DIR)/entry.o $(BUILD_DIR)/kmain.o $(BUILD_DIR)/fb.o

$(KERNEL_ELF): $(KERNEL_OBJS) kernel/kernel.ld
	$(LD) $(KLDFLAGS) -o $@ $(KERNEL_OBJS)
	@echo "Kernel:     $@ ($$(wc -c < $@) bytes)"

kernel: $(KERNEL_ELF)

# ── ISO ───────────────────────────────────────────────────────────────────────
iso: bootloader kernel
	@cp $(KERNEL_ELF) $(ISO_DIR)/kernel.elf
	xorriso -as mkisofs \
		-R -J -V "NexusOS" \
		--efi-boot EFI/BOOT/BOOTX64.EFI \
		-efi-boot-part \
		--efi-boot-image \
		-no-emul-boot \
		-o nexusos.iso \
		$(ISO_DIR)
	@echo "nexusos.iso ready — run: make run"

# ── Run / Debug ───────────────────────────────────────────────────────────────
run: nexusos.iso
	qemu-system-x86_64 \
		-bios $(OVMF) \
		-cdrom nexusos.iso \
		-m 256M \
		-serial stdio \
		-no-reboot \
		-no-shutdown \
		-vga std

run-debug: nexusos.iso
	@echo "Connect: gdb/lldb → target remote localhost:1234"
	qemu-system-x86_64 \
		-bios $(OVMF) \
		-cdrom nexusos.iso \
		-m 256M \
		-serial stdio \
		-no-reboot \
		-no-shutdown \
		-vga std \
		-s -S

clean:
	rm -rf $(BUILD_DIR)
	rm -f $(BOOTLOADER_EFI)
	rm -f $(KERNEL_ELF)
	rm -f nexusos.iso
	rm -f $(ISO_DIR)/kernel.elf