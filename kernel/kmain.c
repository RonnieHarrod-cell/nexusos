// =============================================================================
// NexusOS — Kernel Main (kmain.c)
// =============================================================================
// Called by entry.asm with NexusBootInfo* in RDI.
// This is the C entry point of the kernel.

#include "../include/boot_info.h"
#include "include/fb.h"
#include <stdint.h>
#include <stddef.h>

// ── Colours ───────────────────────────────────────────────────────────────────
#define COL_BLACK 0x00000000
#define COL_WHITE 0x00FFFFFF
#define COL_GREY 0x00AAAAAA
#define COL_CYAN 0x0000FFFF
#define COL_YELLOW 0x00FFFF00
#define COL_GREEN 0x0000FF88
#define COL_RED 0x00FF4444
#define COL_BLUE_BG 0x00001830
#define COL_ACCENT 0x000088FF

// ── Memory map helpers ────────────────────────────────────────────────────────
static const char *efi_mem_type_name(uint32_t type)
{
  switch (type)
  {
  case 0:
    return "Reserved";
  case 1:
    return "Loader Code";
  case 2:
    return "Loader Data";
  case 3:
    return "Boot Svc Code";
  case 4:
    return "Boot Svc Data";
  case 5:
    return "Runtime Code";
  case 6:
    return "Runtime Data";
  case 7:
    return "Conventional";
  case 8:
    return "Unusable";
  case 9:
    return "ACPI Reclaim";
  case 10:
    return "ACPI NVS";
  case 11:
    return "MemMapped IO";
  case 12:
    return "IO Port Space";
  case 13:
    return "PAL Code";
  default:
    return "Unknown";
  }
}

// Count usable RAM in bytes
static uint64_t count_usable_ram(NexusBootInfo *info)
{
  uint64_t total = 0;
  uint8_t *entry = (uint8_t *)info->MemoryMap;
  uint64_t n = info->MemoryMapSize / info->DescriptorSize;

  for (uint64_t i = 0; i < n; i++)
  {
    EfiMemoryDescriptor *desc = (EfiMemoryDescriptor *)entry;
    if (desc->Type == EFI_CONVENTIONAL_MEMORY ||
        desc->Type == EFI_LOADER_CODE ||
        desc->Type == EFI_LOADER_DATA ||
        desc->Type == EFI_BOOT_SERVICES_CODE ||
        desc->Type == EFI_BOOT_SERVICES_DATA)
    {
      total += desc->NumberOfPages * 4096;
    }
    entry += info->DescriptorSize;
  }
  return total;
}

// ── Banner ────────────────────────────────────────────────────────────────────
static void draw_banner(void)
{
  fb_set_colour(COL_ACCENT, COL_BLUE_BG);
  fb_puts("  _   _                      ___  ____  \n");
  fb_puts(" | \\ | | _____  ___   _ ___ / _ \\/ ___| \n");
  fb_puts(" |  \\| |/ _ \\ \\/ / | | / __| | | \\___ \\ \n");
  fb_puts(" | |\\  |  __/>  <| |_| \\__ \\ |_| |___) |\n");
  fb_puts(" |_| \\_|\\___/_/\\_\\\\__,_|___/\\___/|____/ \n");
  fb_set_colour(COL_GREY, COL_BLUE_BG);
  fb_puts("                          NexusOS v0.1.0\n");
  fb_puts("\n");
}

// ── Memory map display ────────────────────────────────────────────────────────
static void print_memory_map(NexusBootInfo *info)
{
  fb_set_colour(COL_YELLOW, COL_BLUE_BG);
  fb_puts("[Memory Map]\n");
  fb_set_colour(COL_GREY, COL_BLUE_BG);

  uint8_t *entry = (uint8_t *)info->MemoryMap;
  uint64_t n = info->MemoryMapSize / info->DescriptorSize;
  uint64_t shown = 0;

  for (uint64_t i = 0; i < n && shown < 16; i++)
  {
    EfiMemoryDescriptor *desc = (EfiMemoryDescriptor *)entry;
    if (desc->NumberOfPages == 0)
    {
      entry += info->DescriptorSize;
      continue;
    }

    uint64_t size_kb = desc->NumberOfPages * 4;
    fb_printf("  %016lx  %8lu KiB  %s\n",
              desc->PhysicalStart,
              size_kb,
              efi_mem_type_name(desc->Type));
    shown++;
    entry += info->DescriptorSize;
  }

  if (n > shown)
    fb_printf("  ... (%lu more entries)\n", n - shown);

  uint64_t ram_mb = count_usable_ram(info) / (1024 * 1024);
  fb_set_colour(COL_GREEN, COL_BLUE_BG);
  fb_printf("  Total usable RAM: %lu MiB\n\n", ram_mb);
}

// ── System info display ───────────────────────────────────────────────────────
static void print_system_info(NexusBootInfo *info)
{
  fb_set_colour(COL_YELLOW, COL_BLUE_BG);
  fb_puts("[System Info]\n");
  fb_set_colour(COL_WHITE, COL_BLUE_BG);

  fb_printf("  Framebuffer:  %ux%u @ 0x%016lx\n",
            info->FbWidth, info->FbHeight, info->FbBase);
  fb_printf("  FB pitch:     %u bytes/scanline  format: %s\n",
            info->FbPitch,
            info->FbFormat == FB_FORMAT_RGBx ? "RGBx" : "BGRx");
  fb_printf("  RSDP (ACPI): ");
  if (info->RsdpAddress)
    fb_printf("0x%016lx\n", info->RsdpAddress);
  else
    fb_puts("not found\n");

  fb_printf("  Boot magic:   0x%016lx\n", info->Magic);
  fb_puts("\n");
}

// ── Draw a simple colour gradient test bar ────────────────────────────────────
static void draw_gradient_bar(uint32_t fb_w, uint32_t fb_h)
{
  uint32_t bar_y = fb_h - 24;
  uint32_t bar_h = 20;
  for (uint32_t y = bar_y; y < bar_y + bar_h; y++)
  {
    for (uint32_t x = 0; x < fb_w; x++)
    {
      uint32_t r = (x * 255) / fb_w;
      uint32_t g = 128;
      uint32_t b = 255 - r;
      fb_putpixel((int)x, (int)y, (r << 16) | (g << 8) | b);
    }
  }
}

// ── Kernel entry ──────────────────────────────────────────────────────────────
void kmain(NexusBootInfo *info)
{
  // Validate boot info
  if (!info || info->Magic != NEXUS_BOOT_MAGIC)
  {
    // No console yet — write directly to VGA text buffer as fallback
    volatile uint16_t *vga = (volatile uint16_t *)0xB8000;
    const char *msg = "FATAL: bad boot info magic!";
    for (int i = 0; msg[i]; i++)
      vga[i] = (uint16_t)(0x4F00 | (unsigned char)msg[i]);
    while (1)
      __asm__("cli; hlt");
  }

  // Initialise framebuffer console
  fb_init(info->FbBase, info->FbWidth, info->FbHeight,
          info->FbPitch, info->FbFormat);
  fb_clear(COL_BLUE_BG);

  // Banner
  draw_banner();

  // System info
  print_system_info(info);

  // Memory map
  print_memory_map(info);

  // Status line
  fb_set_colour(COL_CYAN, COL_BLUE_BG);
  fb_puts("[Kernel] Boot complete. ");
  fb_set_colour(COL_WHITE, COL_BLUE_BG);
  fb_puts("Scheduler, VFS, and drivers not yet initialised.\n");
  fb_set_colour(COL_GREY, COL_BLUE_BG);
  fb_puts("         Halting — implement the next subsystem!\n\n");

  // Draw colour gradient at bottom of screen as visual proof
  draw_gradient_bar(info->FbWidth, info->FbHeight);

  // Halt
  while (1)
    __asm__("cli; hlt");
}