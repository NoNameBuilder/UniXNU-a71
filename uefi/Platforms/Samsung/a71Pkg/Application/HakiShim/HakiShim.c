/** @file
  Start HakiOS from the UniXNU boot menu.

  The HakiOS loader is a UEFI application that expects its payload (kernel,
  boot arguments, identity) at a fixed physical address, copied there by the
  firmware before the loader runs.  This application does that copy and then
  chainloads loader.efi beside it:

    EFI/HakiOS/haki.payload   the XNUP container (tools/image.py build)
    EFI/HakiOS/loader.efi     the HakiOS loader

  It may be started from the firmware volume (the UniXNU menu entry names this
  application's GUID), so the volume holding those files is found by scanning
  the SimpleFileSystem handles, not from the loaded image.

  The payload is read straight into pages claimed at the loader's
  PAYLOAD_BASE.  Pool is not used: a pool request this size does not return on
  this platform.

  Copyright (c) 2026, UniXNU contributors. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Guid/FileInfo.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>

//
// Must match PAYLOAD_BASE and PAYLOAD_MAX_SIZE of the HakiOS loader
// (arch/arm64/boot/src/conventions.h).  Rebuild the loader with
// -DPAYLOAD_BASE=... when this moves.
//
#define HAKIOS_PAYLOAD_BASE  (0xF0000000ULL)
#define HAKIOS_PAYLOAD_MAX   (0x04000000ULL)

#define HAKIOS_PAYLOAD_PATH  L"\\EFI\\HakiOS\\haki.payload"
#define HAKIOS_LOADER_PATH   L"\\EFI\\HakiOS\\loader.efi"

//
// The volume that holds the HakiOS files: the one whose root opens the payload.
//
STATIC
EFI_STATUS
FindHakiosVolume (
  OUT EFI_HANDLE           *VolumeHandle,
  OUT EFI_FILE_PROTOCOL    **Root
  )
{
  EFI_STATUS                     Status;
  EFI_HANDLE                     *Handles;
  UINTN                          Count;
  UINTN                          Index;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FileSystem;
  EFI_FILE_PROTOCOL              *File;

  *VolumeHandle = NULL;
  *Root         = NULL;

  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = EFI_NOT_FOUND;
  for (Index = 0; Index < Count; Index++) {
    if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&FileSystem))) {
      continue;
    }

    if (EFI_ERROR (FileSystem->OpenVolume (FileSystem, Root))) {
      continue;
    }

    if (!EFI_ERROR ((*Root)->Open (*Root, &File, HAKIOS_PAYLOAD_PATH, EFI_FILE_MODE_READ, 0))) {
      File->Close (File);
      *VolumeHandle = Handles[Index];
      Status        = EFI_SUCCESS;
      break;
    }

    (*Root)->Close (*Root);
    *Root = NULL;
  }

  FreePool (Handles);
  return Status;
}

STATIC
EFI_STATUS
ReadPayload (
  IN EFI_FILE_PROTOCOL  *Root
  )
{
  EFI_STATUS            Status;
  EFI_FILE_PROTOCOL     *File;
  EFI_FILE_INFO         *Info;
  UINTN                 InfoSize;
  UINTN                 Size;
  UINTN                 Pages;
  EFI_PHYSICAL_ADDRESS  Base;

  Status = Root->Open (Root, &File, HAKIOS_PAYLOAD_PATH, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status)) {
    Print (L"HakiShim: open %s: %r\r\n", HAKIOS_PAYLOAD_PATH, Status);
    return Status;
  }

  InfoSize = 0;
  Status   = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, NULL);
  if (Status != EFI_BUFFER_TOO_SMALL) {
    File->Close (File);
    Print (L"HakiShim: payload GetInfo: %r\r\n", Status);
    return Status;
  }

  Info = AllocatePool (InfoSize);
  if (Info == NULL) {
    File->Close (File);
    return EFI_OUT_OF_RESOURCES;
  }

  Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, Info);
  if (EFI_ERROR (Status)) {
    FreePool (Info);
    File->Close (File);
    Print (L"HakiShim: payload GetInfo: %r\r\n", Status);
    return Status;
  }

  Size = (UINTN)Info->FileSize;
  FreePool (Info);

  if ((Size == 0) || (Size > HAKIOS_PAYLOAD_MAX)) {
    File->Close (File);
    Print (L"HakiShim: payload is %u bytes, the loader's window is %u\r\n", (UINT32)Size, (UINT32)HAKIOS_PAYLOAD_MAX);
    return EFI_BAD_BUFFER_SIZE;
  }

  Pages  = EFI_SIZE_TO_PAGES (Size);
  Base   = HAKIOS_PAYLOAD_BASE;
  Status = gBS->AllocatePages (AllocateAddress, EfiLoaderData, Pages, &Base);
  if (EFI_ERROR (Status)) {
    File->Close (File);
    Print (L"HakiShim: no %u pages at %x: %r\r\n", (UINT32)Pages, (UINT64)HAKIOS_PAYLOAD_BASE, Status);
    return Status;
  }

  Status = File->Read (File, &Size, (VOID *)(UINTN)Base);
  File->Close (File);
  if (EFI_ERROR (Status)) {
    Print (L"HakiShim: payload read: %r\r\n", Status);
    return Status;
  }

  Print (L"HakiShim: payload %u bytes at %x\r\n", (UINT32)Size, (UINT64)HAKIOS_PAYLOAD_BASE);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
StartLoader (
  IN EFI_HANDLE                ImageHandle,
  IN EFI_DEVICE_PATH_PROTOCOL  *VolumeHandle
  )
{
  EFI_STATUS                 Status;
  EFI_DEVICE_PATH_PROTOCOL   *FilePath;
  EFI_HANDLE                 Image;

  FilePath = FileDevicePath (VolumeHandle, HAKIOS_LOADER_PATH);
  if (FilePath == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Image  = NULL;
  Status = gBS->LoadImage (FALSE, ImageHandle, FilePath, NULL, 0, &Image);
  FreePool (FilePath);
  if (EFI_ERROR (Status)) {
    Print (L"HakiShim: LoadImage %s: %r\r\n", HAKIOS_LOADER_PATH, Status);
    return Status;
  }

  Print (L"HakiShim: starting %s\r\n", HAKIOS_LOADER_PATH);
  Status = gBS->StartImage (Image, NULL, NULL);
  Print (L"HakiShim: loader returned %r\r\n", Status);
  return Status;
}

EFI_STATUS
EFIAPI
HakiShimEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                 Status;
  EFI_FILE_PROTOCOL          *Root;
  EFI_HANDLE                 VolumeHandle;

  Status = FindHakiosVolume (&VolumeHandle, &Root);
  if (EFI_ERROR (Status)) {
    Print (L"HakiShim: no volume with %s: %r\r\n", HAKIOS_PAYLOAD_PATH, Status);
    return Status;
  }

  Status = ReadPayload (Root);
  if (!EFI_ERROR (Status)) {
    Status = StartLoader (ImageHandle, VolumeHandle);
  }

  Root->Close (Root);
  return Status;
}
