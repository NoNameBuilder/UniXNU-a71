# Verification record

Host-side checks only. The phone was disconnected, so nothing here is a
hardware result; each row says what it proves and what it cannot.

Date: 2026-12-03. Device: SM-A715F, serial RZ8N71R3BSA.

## Checks run

| Check | Command | Result |
| --- | --- | --- |
| Board package | `hakios/tools/boards.py check` | `3 boards, 3 SoCs: ok` |
| Board values vs live tree | `hakios/tools/boards.py compare a71 --dts .../hw/live.dts --panel ss_dsi_panel_S6E3FA9_AMB667UM06_FHD` | every value the tree carries matches; only the I/O window and clock offsets are not in a tree |
| UniXNU DTS vs live tree | `python3 scripts/verify.py dts --dtb tmp/live.dts` | `checked 13 own nodes, 379 live units`, `verdict: ok` |
| Memory map | `python3 scripts/verify.py map --xbl artifacts/android/BL/xbl.elf --dtb artifacts/android/hw/live.dtb` | `xbl descriptors: 65, map descriptors: 69`, `verdict: ok` |
| Panel XML | `python3 scripts/verify.py panel --dtb artifacts/android/hw/live.dts --node ss_dsi_panel_S6E3FA9_AMB667UM06_FHD --xml Panel_ss_a71_S6E3FA9_fhd_cmd.xml --ref .../Panel_ss_ea_f10_fhd_cmd.xml` | `44 elements match the reference panel`, `verdict: ok` |
| Firmware volume | `python3 scripts/verify.py fw --uefi uefi` | `listed: 75, disabled: 1`, `verdict: ok` |
| Boot image | `python3 scripts/verify.py bootimg --image .../boot.img --fd .../SILICIUM_UEFI.fd` | `verdict: ok` |
| HakiOS kernel build | `kernel/build.sh -j6` | `built kernel at .../DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837` |
| HakiOS image | `make image DEVICE=a71` | `build/images/a71/a71.payload` |

## LineageOS and stock

`boot-lineage-backup.img`, `boot-lineage-current.img`, the stock boot image in
`a71-work`, and `stock-boot.dtb` all carry the same device tree: extracted DTB
sha256 prefix `451e5946f841fab9` for the three boot images, and `stock-boot.dtb`
decompiles to the same nodes (the file has 173 bytes of trailing pad). The
LineageOS boot image is a locally built `Linux version 4.14.336` kernel. So one
DTS check covers both the stock ROM and LineageOS.

## Values changed in this pass

| File | Value | Source |
| --- | --- | --- |
| `hakios/.../a71/soc.dtsi` | `gcc-disp-ahb-cbcr = <0x00b00c>` | 4.14 `drivers/clk/qcom/gcc-sdmmagpie.c:1467` (the live tree's GCC is `qcom,gcc-sdmmagpie`) |
| `hakios/.../a71/soc.dtsi` | `dispcc-mdss-gdscr = <0x003000>` | mainline `dispcc-sm7150.c:893`, same SoC; 4.14 keeps the GDSC in the display driver |
| `hakios/.../a71/soc.dtsi` | `dispcc-mdss-ahb-cbcr = <0x002080>` | 4.14 `dispcc-sdmmagpie.c:577` and mainline `dispcc-sm7150.c:451` |
| `hakios/.../a71/board.dts` | backlight `dcs`, command, `min 1`, `max 0x1a9`, 2 bytes, lsb-first | live `ss_dsi_panel_S6E3FA9_AMB667UM06_FHD`: `bl_ctrl_dcs`, `dsi_cmd_mode`, `bl-min-level 1`, `bl-max-level 0x1a9`, no `bl-inverted-dbv` |
| `UniXNU-a71/dts/a71.dts` | exported DRAM ends at `0x1FCB00000` (`0xA2B00000`+`0x15A000000`) | live second bank `0x140000000`+`0xBCB00000`; XBL `DRAM Above Kernel` length |
| `UniXNU-a71/socs/sm7150/dts/sm7150.dtsi` | timer PPIs `1,2,3,0`, flag `0xf08` | live tree and `atoll.dtsi:712` |
| same | UART compatible `qcom,msm-geni-console` | stock boot DTB |
| same | UFS `reg` also carries `0x1d90000`+`0x8000` `ufs_ice` | stock boot DTB `reg-names = "ufs_mem", "ufs_ice"` |

## Artifacts

| File | Size | sha256 |
| --- | --- | --- |
| HakiOS kernel `mach.development.bcm2837` | 18,420,656 | `bfde3749f936c98591a135fedb91b8b20aba6ac5e03245a4dee56430a88b4aa1` |
| HakiOS payload `a71.payload` | 18,512,552 | `6baa6d8cf1d52570952725994e19e1cf5d81a739d3d3a79758c1ba751d9a0873` |

The payload manifest names the same kernel hash, so the payload carries this
build. It has not been flashed.

## Not verified

- The DCS backlight path: the register offsets are from the stock kernel, but
  sending 0x51 through the controller needs the phone.
- Any root device: the firmware still has no UFS block device; see the SMMU
  note in `docs/hardware-baseline.md`.
- Touch, audio, cameras, Wi-Fi, GPU and thermal: no board section is enabled
  yet, and none has a hardware result.
