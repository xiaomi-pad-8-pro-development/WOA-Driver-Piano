# WOA-Driver-Piano

Windows 11 ARM64 drivers for **Xiaomi Pad 8 Pro (`xiaomi-piano`, SM8750 / Pakala)**, cross-compiled with LLVM/Clang (`aarch64-pc-windows-msvc`).

## Components

- **`PianoTouch/`** (`PianoTouch.sys`, `PianoTouchAgent.exe`, `PianoTouchSvc.exe`)
  - QUP1 SE2 GENI SPI2 (`0xa88000`) + SMMUv2 bypass (`SID 0xa3`) + Novatek NT36532 THP driver (`CSOT` / `BOE` panel auto-detect via GPIO 100).
  - User-mode elevated `InjectTouchInput` service (`PianoTouchSvc.exe` -> `PianoTouchAgent.exe`) supporting multi-touch, long-press right-click, and high-integrity windows.
- **`PianoWcn7860/`** (`PianoWcn7860.sys`)
  - SM8750 `pcie0` (`0x01c00000`) + QMP v7 PHY (`0x01c06000`) + `wcn7860-pmu` power/clocks/AOSS PDC bring-up (`17cb:110e`, Gen2 x2 L0, 2 MiB BAR0).
  - MHI + `Ath12kWifi` (Linux v7.0.14 `ath12k`/`mhi`/`qmi`/`qrtr`) bring-up + SM8750 SCMI PERF CPU frequency scaling (`scmi::probe` + `levelSet`).
- **`scripts/`**
  - Offline registry registration scripts (`register_touch_drv.ps1`, `register_wcn7860_drv.ps1`, `disable_uac_sd.ps1`).
