// =============================================================================
// NexusOS UEFI Bootloader
// =============================================================================
// No gnu-efi dependency — uses our own minimal uefi.h type definitions.
// Compiled with: clang -target x86_64-unknown-windows (MS ABI throughout)
//
// Boot sequence:
//   1. Locate kernel.elf on the ESP via Simple File System Protocol
//   2. Read it into memory
//   3. Query GOP for a linear framebuffer
//   4. Get UEFI memory map
//   5. Call ExitBootServices()
//   6. Parse ELF64, copy PT_LOAD segments to their physical addresses
//   7. Jump to e_entry with NexusBootInfo* in RCX
// =============================================================================

#include "uefi.h"
#include "../include/boot_info.h"

// ── ELF64 ────────────────────────────────────────────────────────────────────
#define ELF_MAGIC 0x464C457F
#define PT_LOAD 1

typedef struct
{
  UINT32 Magic;
  UINT8 Class, Data, Version, OsAbi;
  UINT8 Pad[8];
  UINT16 Type, Machine;
  UINT32 EVersion;
  UINT64 Entry, PhOff, ShOff;
  UINT32 Flags;
  UINT16 EhSize, PhEntSize, PhNum;
  UINT16 ShEntSize, ShNum, ShStrNdx;
} Elf64Ehdr;

typedef struct
{
  UINT32 Type, Flags;
  UINT64 Offset, Vaddr, Paddr, Filesz, Memsz, Align;
} Elf64Phdr;

// ── GUID constants ────────────────────────────────────────────────────────────
static EFI_GUID gLoadedImageGuid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
static EFI_GUID gFileSystemGuid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
static EFI_GUID gFileInfoGuid = EFI_FILE_INFO_GUID;
static EFI_GUID gGopGuid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
static EFI_GUID gAcpi20Guid = EFI_ACPI_20_TABLE_GUID;
static EFI_GUID gAcpi10Guid = EFI_ACPI_10_TABLE_GUID;

// ── Helpers ───────────────────────────────────────────────────────────────────
static EFI_SYSTEM_TABLE *ST;

static void print(CHAR16 *s)
{
  ST->ConOut->OutputString(ST->ConOut, s);
}

static void print_hex(UINT64 v)
{
  CHAR16 buf[19] = {L'0', L'x',
                    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  for (int i = 17; i >= 2; i--)
  {
    UINT8 n = v & 0xF;
    buf[i] = n < 10 ? L'0' + n : L'A' + n - 10;
    v >>= 4;
  }
  buf[18] = 0;
  print(buf);
}

static int guid_equal(EFI_GUID *a, EFI_GUID *b)
{
  UINT64 *x = (UINT64 *)a, *y = (UINT64 *)b;
  return x[0] == y[0] && x[1] == y[1];
}

static void memcpy8(UINT8 *dst, UINT8 *src, UINT64 n)
{
  for (UINT64 i = 0; i < n; i++)
    dst[i] = src[i];
}

static void memset8(UINT8 *dst, UINT8 val, UINT64 n)
{
  for (UINT64 i = 0; i < n; i++)
    dst[i] = val;
}

// ── Load file from ESP ────────────────────────────────────────────────────────
static EFI_STATUS load_file(EFI_HANDLE ImageHandle, CHAR16 *Path,
                            VOID **Buf, UINTN *Size)
{
  EFI_STATUS Status;
  EFI_LOADED_IMAGE_PROTOCOL *Li;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root, *File;
  EFI_FILE_INFO Info;
  UINTN InfoSize = sizeof(Info);

  Status = ST->BootServices->HandleProtocol(ImageHandle, &gLoadedImageGuid, (VOID **)&Li);
  if (EFI_ERROR(Status))
    return Status;

  Status = ST->BootServices->HandleProtocol(Li->DeviceHandle, &gFileSystemGuid, (VOID **)&Fs);
  if (EFI_ERROR(Status))
    return Status;

  Status = Fs->OpenVolume(Fs, &Root);
  if (EFI_ERROR(Status))
    return Status;

  Status = Root->Open(Root, &File, Path, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR(Status))
  {
    print(L"ERROR: cannot open ");
    print(Path);
    print(L"\r\n");
    return Status;
  }

  Status = File->GetInfo(File, &gFileInfoGuid, &InfoSize, &Info);
  if (EFI_ERROR(Status))
    return Status;

  *Size = Info.FileSize;
  Status = ST->BootServices->AllocatePool(EfiLoaderData, *Size, Buf);
  if (EFI_ERROR(Status))
    return Status;

  Status = File->Read(File, Size, *Buf);
  File->Close(File);
  return Status;
}

// ── GOP framebuffer ───────────────────────────────────────────────────────────
static void setup_gop(NexusBootInfo *Info)
{
  EFI_STATUS Status;
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop;

  Status = ST->BootServices->LocateProtocol(&gGopGuid, NULL, (VOID **)&Gop);
  if (EFI_ERROR(Status))
  {
    print(L"WARNING: no GOP\r\n");
    return;
  }

  // Pick the highest resolution linear mode
  UINT32 BestMode = Gop->Mode->Mode, BestW = 0;
  for (UINT32 M = 0; M < Gop->Mode->MaxMode; M++)
  {
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Mi;
    UINTN MiSize;
    if (EFI_ERROR(Gop->QueryMode(Gop, M, &MiSize, &Mi)))
      continue;
    if (Mi->PixelFormat == PixelBitMask || Mi->PixelFormat == PixelBltOnly)
      continue;
    if (Mi->HorizontalResolution > BestW)
    {
      BestW = Mi->HorizontalResolution;
      BestMode = M;
    }
  }
  if (BestMode != Gop->Mode->Mode)
    Gop->SetMode(Gop, BestMode);

  Info->FbBase = Gop->Mode->FrameBufferBase;
  Info->FbWidth = Gop->Mode->Info->HorizontalResolution;
  Info->FbHeight = Gop->Mode->Info->VerticalResolution;
  Info->FbPitch = Gop->Mode->Info->PixelsPerScanLine * 4;
  Info->FbFormat = (Gop->Mode->Info->PixelFormat ==
                    PixelRedGreenBlueReserved8BitPerColor)
                       ? 1
                       : 0;
}

// ── ACPI RSDP ────────────────────────────────────────────────────────────────
static UINT64 find_rsdp(void)
{
  for (UINTN i = 0; i < ST->NumberOfTableEntries; i++)
  {
    EFI_CONFIGURATION_TABLE *t = &ST->ConfigurationTable[i];
    if (guid_equal(&t->VendorGuid, &gAcpi20Guid) ||
        guid_equal(&t->VendorGuid, &gAcpi10Guid))
      return (UINT64)(UINTN)t->VendorTable;
  }
  return 0;
}

// ── ELF64 loader ─────────────────────────────────────────────────────────────
static UINT64 load_elf64(VOID *Buf)
{
  Elf64Ehdr *Ehdr = (Elf64Ehdr *)Buf;
  if (Ehdr->Magic != ELF_MAGIC)
  {
    print(L"BAD ELF magic\r\n");
    return 0;
  }
  if (Ehdr->Class != 2)
  {
    print(L"Not ELF64\r\n");
    return 0;
  }
  if (Ehdr->Machine != 0x3E)
  {
    print(L"Not x86_64\r\n");
    return 0;
  }

  Elf64Phdr *Ph = (Elf64Phdr *)((UINT8 *)Buf + Ehdr->PhOff);
  for (UINT16 i = 0; i < Ehdr->PhNum; i++)
  {
    if (Ph[i].Type != PT_LOAD)
      continue;
    UINT8 *Src = (UINT8 *)Buf + Ph[i].Offset;
    UINT8 *Dst = (UINT8 *)(UINTN)Ph[i].Paddr;
    memcpy8(Dst, Src, Ph[i].Filesz);
    memset8(Dst + Ph[i].Filesz, 0, Ph[i].Memsz - Ph[i].Filesz);
  }
  return Ehdr->Entry;
}

// ── Entry point ───────────────────────────────────────────────────────────────
EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
  ST = SystemTable;
  ST->ConOut->ClearScreen(ST->ConOut);
  print(L"NexusOS UEFI Bootloader\r\n");
  print(L"=======================\r\n");

  // Load kernel
  print(L"Loading kernel.elf...\r\n");
  VOID *KernelBuf;
  UINTN KernelSize;
  EFI_STATUS Status = load_file(ImageHandle, L"\\kernel.elf",
                                &KernelBuf, &KernelSize);
  if (EFI_ERROR(Status))
  {
    print(L"FATAL: kernel.elf not found\r\n");
    return Status;
  }
  print(L"Kernel: ");
  print_hex(KernelSize);
  print(L" bytes\r\n");

  // GOP
  NexusBootInfo BootInfo = {0};
  BootInfo.Magic = NEXUS_BOOT_MAGIC;
  BootInfo.Version = 1;
  setup_gop(&BootInfo);
  print(L"Framebuffer: ");
  print_hex(BootInfo.FbWidth);
  print(L"x");
  print_hex(BootInfo.FbHeight);
  print(L" @ ");
  print_hex(BootInfo.FbBase);
  print(L"\r\n");

  // RSDP
  BootInfo.RsdpAddress = find_rsdp();
  BootInfo.RuntimeServices = ST->RuntimeServices;

  // Memory map
  UINTN MapSize = 0, MapKey, DescSize;
  UINT32 DescVer;
  EFI_MEMORY_DESCRIPTOR *Map = NULL;
  ST->BootServices->GetMemoryMap(&MapSize, Map, &MapKey, &DescSize, &DescVer);
  MapSize += 2 * DescSize;
  ST->BootServices->AllocatePool(EfiLoaderData, MapSize, (VOID **)&Map);
  Status = ST->BootServices->GetMemoryMap(&MapSize, Map, &MapKey, &DescSize, &DescVer);
  if (EFI_ERROR(Status))
  {
    print(L"FATAL: GetMemoryMap\r\n");
    return Status;
  }

  BootInfo.MemoryMap = Map;
  BootInfo.MemoryMapSize = MapSize;
  BootInfo.DescriptorSize = DescSize;
  BootInfo.DescriptorVersion = DescVer;

  // Parse ELF
  print(L"Parsing ELF64...\r\n");
  UINT64 Entry = load_elf64(KernelBuf);
  if (!Entry)
  {
    print(L"FATAL: ELF load failed\r\n");
    return (EFI_STATUS)-1;
  }
  print(L"Entry: ");
  print_hex(Entry);
  print(L"\r\n");

  // Exit boot services
  print(L"Exiting boot services...\r\n");
  Status = ST->BootServices->ExitBootServices(ImageHandle, MapKey);
  if (EFI_ERROR(Status))
  {
    // Re-fetch map key and retry (required by UEFI spec)
    ST->BootServices->GetMemoryMap(&MapSize, Map, &MapKey, &DescSize, &DescVer);
    Status = ST->BootServices->ExitBootServices(ImageHandle, MapKey);
    if (EFI_ERROR(Status))
      while (1)
        __asm__("hlt");
  }

  // Jump to kernel — NexusBootInfo* in RCX (MS x64 ABI)
  typedef void (*KernelFn)(NexusBootInfo *);
  ((KernelFn)Entry)(&BootInfo);

  while (1)
    __asm__("hlt");
  return EFI_SUCCESS;
}