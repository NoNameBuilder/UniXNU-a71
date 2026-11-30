# UniXNU-a71

Samsung Galaxy A71 (SM-A715F, SM7150-AA Snapdragon 730) port of
[UniXNU](https://github.com/UniXNU/UniXNU) for iPadOS 17.7.11 (21H461).

Status: **builds end to end on Linux**. The UEFI platform, XNU kernel, payload
and boot image all build. One image has been flashed: it does not boot yet (see
[Known gaps](#known-gaps)).

> [!WARNING]
> **Vibecoded.** This port was produced almost entirely by AI agents, with a
> human supervising and testing on one phone. Treat every file as unreviewed
> work in progress.
>
> **No warranty, no responsibility.** Flashing anything here can brick, wipe or
> damage your device, and can void your warranty. That includes phones,
> computers and anything else you connect. The authors take no responsibility
> for any damage, data loss or legal trouble. Back up your boot partition and
> know how to restore it before you flash.

## Why iPadOS and not iOS

XNU is Apple's kernel, so a port needs one of Apple's arm64 kernels. This
Snapdragon 730 has no pointer authentication, which leaves the plain arm64
profile: iOS 16 or iPadOS 17, the last arm64 releases. The upstream profile
shipped for arm64 here is `ipados-17.7.11-21H461`; there is no iOS 16 profile in
this checkout, so that is the kernel the port builds. iOS and iPadOS 27 are
arm64e only and need PAC hardware.

## What is here

| Path | Contents |
| --- | --- |
| `board.toml` | Board selection, kernel fragments, payload identity |
| `dts/a71.dts` | Board DTS: model, DRAM range, SoC include |
| `socs/sm7150/` | Shared SM7150 facts: 8 CPUs, PSCI, GIC-500, timer |
| `uefi/Platforms/Samsung/a71Pkg/` | Mu-Silicium platform: memory map, configuration map, DSC/FDF (Binaries from `phoenix`) |
| `configs/a71_defconfig` | Minimal bring-up kernel configuration |
| `docs/hardware-baseline.md` | Measured addresses, memory map, panel, firmware sources |
| `porting.toml` | Per-area record, all areas `planned` |

## Prerequisites

- The main UniXNU checkout next to this repository (`../UniXNU`).
- Linux: `sudo scripts/linux/setup-toolchain.py /opt/unixnu-linux` once, from the
  main UniXNU checkout. macOS with Xcode works too.
- `dtc`, `python3`, `clang`, `llvm-objcopy`.
- A Mu-Silicium checkout with `Binaries/phoenix` (SM7150 DXE set) at
  `../uefi`; the preflight copies `uefi/Platforms/Samsung/a71Pkg` and
  `uefi/Resources/Configs/a71.toml` into it.
- A bootloader-unlocked SM-A715F.

## Commands

From the main UniXNU checkout:

```sh
./unixnu defconfig a71_defconfig -D ../UniXNU-a71
./unixnu fetch -D ../UniXNU-a71
./unixnu build kernel  -D ../UniXNU-a71
./unixnu build package -D ../UniXNU-a71
./unixnu build firmware --uefi ../uefi -D ../UniXNU-a71
./unixnu build payload  --uefi ../uefi --unique-chip-id 0x0A71A71A71A71A71 -D ../UniXNU-a71
./unixnu bootimg        --uefi ../uefi -D ../UniXNU-a71
python3 scripts/porting-record.py check --device ../UniXNU-a71
```

`./unixnu release --no-deps --uefi ../uefi --unique-chip-id <hex> -D ../UniXNU-a71`
does all of the above and writes `package.manifest.json`.

Compile the hardware tree on its own:

```sh
dtc -I dts -O dtb -i socs/sm7150/dts -o tmp/a71.dtb dts/a71.dts
```

## Verifying a boot attempt

`scripts/boot-test.sh` wraps build, flash and log handling; `scripts/verify.py`
holds the checks and compares against the bootloader, not against our own
build.

```sh
scripts/boot-test.sh build     # firmware + boot image, run the FV check
scripts/boot-test.sh flash     # build, write boot.img, verify the readback
scripts/boot-test.sh analyze   # pull /proc/last_kmsg and judge the attempt
scripts/boot-test.sh cycle     # flash, wait for recovery, analyze

python3 scripts/verify.py log  <last_kmsg>
python3 scripts/verify.py fw   --uefi ../uefi
python3 scripts/verify.py map  --xbl xbl.elf --dtb live.dtb
python3 scripts/verify.py dts  --dtb live.dtb
```

`log` reports the stages the payload reached and the driver that stopped it.
`fw` checks every entry of `Include/DXE.inc` against the built firmware volume.
`map` checks every `MemoryMapLib` descriptor against the `xbl.elf` table and
the live FDT. `dts` compiles `dts/a71.dts` and checks every peripheral it
declares (reg and interrupts) against the same live tree. The device tree on a booted phone is ground truth for the
regions the bootloader adds after `xbl.elf`:

```sh
adb shell su -c 'cat /sys/firmware/fdt' > live.dtb
```

## Firmware inputs

The stock BL package is extracted, not stored here. Rebuild it with:

```sh
# BL_A715FXXUADWF1 member of the archive.org firmware zip (range 0..51658604)
python3 - <<'EOF'
import struct, zlib
raw = open('BL_full.bin', 'rb').read()
start = 30 + 81 + 20          # local header + name + extra
out = zlib.decompressobj(-15).decompress(raw[start:start + 51658604])
open('BL.tar', 'wb').write(out)
EOF
```

`BL.tar` holds `abl.elf.lz4`, `xbl.elf.lz4`, `tz.mbn.lz4` and the rest of the
bootloader. `xbl.elf` carries the memory map copied into `a71Pkg`.

## Built artifacts

| Artifact | Size | Note |
| --- | --- | --- |
| `SILICIUM_UEFI.fd` | 3 MiB | 76 DXE drivers, base `0x9FC00000` |
| `kernel.macho` | 51 MB | arm64, `NOUNDEFS\|PIE` |
| `payload.img` | 64 MiB | kernel + firmware + DarwinBoot |
| `boot.img` | 11.5 MB | header v1, gzip shim+FD, 64 MiB ramdisk compressed |

## Known gaps

- Not booted. One image was flashed: ABL hand-off works, then the SoC resets
  with `TZBSP_ERR_FATAL_SMMU_FAULT`. UFSDxe is the first driver that does DMA
  through an APPS-SMMU domain, and the phoenix config makes the firmware own the
  UFS SMMU (`EnableUfsIOC`, `UfsSmmuConfigForOtherBootDev`); the Samsung a52q
  platform owns neither. Both are now 0, and the QTEE/TZApps removed_region
  (`0x86200000`, 45 MiB) is restated as reserved in the memory map. Firmware is
  rebuilt; untested.
- No serial capture exists, so nothing here is hardware-verified. The EDK2
  debug log goes to Samsung's sec_log buffer by default
  (`Library/SecLogSerialPortLib`), so a reset leaves the last messages in
  `/proc/last_kmsg`.
- UFSDxe is disabled in `Include/DXE.inc`: its entry point is the first thing
  that faults TZ's SMMU (`TZBSP_ERR_FATAL_SMMU_FAULT`, log stops at
  "Loading driver ... UFSDxe"). UFS is not needed to boot the payload.
- `Binaries` are the SM7150 `phoenix` set; the Samsung charger/CCIC driver is
  absent, so charging is unavailable in the firmware.
- The first flashed image was rejected at hand-off: with no ARM64 Image header
  Samsung ABL tried an AArch32 entry and reset (`SCM call to switch to 32-bit
  mode failed, Status = (0x7)` in `/proc/last_kmsg`). `requires_kernel_header`
  is now `true` and `bootimg.py` rewrites `image_size` to shim + FD.
- No ACPI tables; `a71/AcpiTables.inf` is commented out of the DSC and FDF.
- No UFS, display, GPU, USB or input driver for XNU yet.
- The 8 GiB DRAM SKU is not described.
- `socs/sm7150/configs/sm7150.config` is a placeholder.

See [docs/hardware-baseline.md](docs/hardware-baseline.md) for the sourced values
and [the porting guide](https://unixnu.com/porting/) for the process.
