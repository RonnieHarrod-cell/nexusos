#pragma once
#include <stdint.h>

// =============================================================================
// NexusOS Boot Info — passed from bootloader to kernel
// =============================================================================
// The bootloader fills this struct before calling ExitBootServices().
// The kernel must consume everything it needs from it early, because the
// UEFI memory map it points to may be overwritten once the kernel sets up
// its own page tables.

#define NEXUS_BOOT_MAGIC 0x4E455855424F4F54ULL // "NEXUBOOT"

// UEFI memory types we care about
#define EFI_CONVENTIONAL_MEMORY 7
#define EFI_LOADER_CODE 1
#define EFI_LOADER_DATA 2
#define EFI_BOOT_SERVICES_CODE 3
#define EFI_BOOT_SERVICES_DATA 4
#define EFI_RUNTIME_SERVICES_CODE 5
#define EFI_RUNTIME_SERVICES_DATA 6
#define EFI_ACPI_RECLAIM_MEMORY 9
#define EFI_ACPI_MEMORY_NVS 10

// Framebuffer pixel formats
#define FB_FORMAT_BGRx 0
#define FB_FORMAT_RGBx 1

typedef struct
{
    uint32_t Type;
    uint32_t Pad;
    uint64_t PhysicalStart;
    uint64_t VirtualStart;
    uint64_t NumberOfPages; // 4 KiB pages
    uint64_t Attribute;
} __attribute__((packed)) EfiMemoryDescriptor;

typedef struct
{
    uint64_t Magic; // NEXUS_BOOT_MAGIC

    uint64_t Version; // must be 1

    // ── UEFI memory map ──────────────────────────────────────────────────
    // Valid immediately after ExitBootServices(). The kernel must parse this
    // before overwriting any of these pages.
    void *MemoryMap;         // pointer to array of EfiMemoryDescriptor
    uint64_t MemoryMapSize;  // total size in bytes
    uint64_t DescriptorSize; // size of one descriptor (may be > sizeof above)
    uint32_t DescriptorVersion;
    uint32_t _pad;

    // ── Linear framebuffer (GOP) ─────────────────────────────────────────
    uint64_t FbBase;   // physical base address of pixel data
    uint32_t FbWidth;  // horizontal pixels
    uint32_t FbHeight; // vertical pixels
    uint32_t FbPitch;  // bytes per scanline (may include padding)
    uint32_t FbFormat; // FB_FORMAT_BGRx or FB_FORMAT_RGBx

    // ── System tables ────────────────────────────────────────────────────
    uint64_t RsdpAddress;  // ACPI RSDP physical address (0 if not found)
    void *RuntimeServices; // EFI_RUNTIME_SERVICES* (if kernel needs it)
} __attribute__((packed)) NexusBootInfo;