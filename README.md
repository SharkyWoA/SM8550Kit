# SM8550Kit

> [!CAUTION]
> **分发声明：请勿将本项目及其发布文件发布或转载至酷安，严禁使用任何中国的网盘进行分发。**

Shared Qualcomm SM8550 (Kailua) Windows 11 ARM64 kernel driver platform kit and cross-compilation toolchain for [`SharkyWoA/SharkyWoA-sheng`](https://github.com/SharkyWoA/SharkyWoA-sheng).

## Contents

- **Freestanding Windows ARM64 Kernel Headers**: `include/win_nt_min.h`, `include/win_hid_irq.h`, `include/win_file_log.h`, `include/winsheng_klog.h`, `include/string.h` (including `ZwDeviceIoControlFile` and non-blocking KLog helpers)
- **SM8550 Hardware & Bus Helpers**:
  - `include/sm8550_mmio.h` & `include/sm8550_tlmm.h`: Verified SM8550 / `sheng` MMIO bases (`SM8550_PA_GICD = 0x17100000` with `0x8000` window), TLMM GPIO, GIC-600 SPI diagnostics & stuck-SPI `1/1/0` self-heal, and DIRQL stray-IRQ defense
  - `include/sm8550_geni.h` & `include/sm8550_qup_clocks.h`: QUPv3 GENI SPI / I2C (100 kHz / repeated-start) helpers
  - `include/sm8550_scm.h` & `include/sm8550_smmu.h`: TrustZone SCM SMC calls and 3-level 4 KiB KGSL-SMMU helpers
- **Cross-Build & Packaging Tools**:
  - `tools/win_arm64_build.py`: Cross-platform Clang + `lld-link` + WDK + `osslsigncode` ARM64 `.sys` builder
  - `tools/make_cat.py`: Deterministic `.cat` security catalog generator
- **Host Unit Tests**: `tests/test_smmu_host.c`, `tests/smoke_drv.c`

## License

This project is free software: you can redistribute it and/or modify it under the terms of the **GNU Affero General Public License** as published by the Free Software Foundation, either **version 3** of the License, or (at your option) any later version (`AGPL-3.0-or-later`).

This program is distributed in the hope that it will be useful, but **WITHOUT ANY WARRANTY**; without even the implied warranty of **MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE**. See the [LICENSE](LICENSE) file for the full GNU Affero General Public License v3.0 text.
