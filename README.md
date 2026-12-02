# UniXNU-a71

Samsung Galaxy A71 (SM-A715F, SM7150-AA Snapdragon 730) port of
[UniXNU](https://github.com/UniXNU/UniXNU) for iPadOS 17.7.11 (21H461).

Status: **HakiOS kernel boots.** The UEFI platform, the HakiOS loader and kernel,
the payload and the boot image all build; the chain reaches "Waiting on
IOMedia" (XNU up, no root) in QEMU. It has not been tried on the phone yet. The
old UniXNU XNU image does not boot (see [Known gaps](#known-gaps)).

## HakiOS on this phone

The port is moving from UniXNU's own XNU handoff to
[HakiOS](https://github.com/oosexgang/hakios-xnu-kernel) (XNU with its own
loader and drivers), on branch `hakios-a71`. HakiOS lives in a separate
checkout (`../hakios`); this repository supplies the firmware and the board
package.

- `uefi/Platforms/Samsung/a71Pkg/Application/HakiShim` copies
  `EFI/HakiOS/haki.payload` to the loader's `PAYLOAD_BASE` (`0xF0000000`) and
  starts `EFI/HakiOS/loader.efi` beside it. The UniXNU menu entry `hakios`
  (type `efi`, path `fv:<HakiShim GUID>`) runs it.
- `board.toml` `[payload.hakios]` names the HakiOS payload and loader that are
  packed into the payload volume under `EFI/HakiOS/`.
- The HakiOS board package is `../hakios/arch/arm64/boot/dts/a71/` (SM7150
  addresses from the stock tree; `fb-base = 0x9C000000`, the firmware GOP).
- The identity is iPad7,1 / j120ap from the iPadOS 17.7.11 IPSW, including its
  2048x2732 screen: HakiOS reports that size to Darwin and keeps the real
  1080x2400 panel behind it.

Building the image on the phone side:

```sh
cd ../hakios
TOOLCHAIN=llvm DARWIN_SDK=$HOME/theos/sdks/iPhoneOS16.5.sdk kernel/build.sh -j6
IDENTITY=../UniXNU/out/ipsw/21H461/DeviceTree.j120ap.bin arch/arm64/boot/build.sh
python3 tools/image.py build --board a71 \
  --kernel ../xnu-12377-hakios/BUILD/obj/mach.development.bcm2837 \
  --loader arch/arm64/boot/loader.efi \
  --identity ../UniXNU/out/ipsw/21H461/DeviceTree.j120ap.bin
```

Then rerun `./unixnu build payload` and `./unixnu bootimg` here. Without a
root image the kernel stops at "Waiting on IOMedia"; HakiOS's Darwin 26/27
user-land tooling is still unpublished (its `Documentation/architecture.md`).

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
| `SILICIUM_UEFI.fd` | 3 MiB | 75 DXE drivers listed, base `0x9FC00000`; UFSDxe is the one left out |
| `a71.payload` (HakiOS) | 18.5 MB | the HakiOS loader, kernel and command line the boot menu starts |
| `boot.img` | 11.5 MB | header v1, gzip shim+FD; the HakiOS payload volume rides in the ramdisk |

## Known gaps

- The reset with `TZBSP_ERR_FATAL_SMMU_FAULT` is not explained yet. The phoenix
  `UFSDxe` binary in this tree has its UFS IOMMU create stubbed out
  (`UFSDxe.patched.efi`, RVA `0x2488` = `mov w0,#0; ret`), and
  `EnableUfsIOC` / `UfsSmmuConfigForOtherBootDev` are 0, so it programs no
  domain. A test firmware with `UFSDxe` enabled is built and has not been
  flashed; see the SMMU section of `docs/hardware-baseline.md`. The
  QTEE/TZApps removed_region (`0x86200000`, 45 MiB) is restated as reserved in
  the memory map.
- No serial capture exists, so nothing here is hardware-verified. The EDK2
  debug log goes to Samsung's sec_log buffer by default
  (`Library/SecLogSerialPortLib`), so a reset leaves the last messages in
  `/proc/last_kmsg`.
- UFSDxe is enabled again on the `ufsdxe-test` branch only, for one boot: the
  record of attempt 5 is a reset at "Loading driver ... UFSDxe", but the binary
  now in the tree is not the one that was guessed to cause it. The main branch
  keeps it out of the FV, because the payload does not need a UFS block device
  yet.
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
