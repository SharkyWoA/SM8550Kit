# WinSM8550Kit

Shared Qualcomm SM8550 (Kailua) Windows 11 ARM64 platform kit:
- Freestanding Windows ARM64 kernel definitions (`include/win_nt_min.h`)
- Verified SM8550 + Xiaomi Pad 6S Pro (`sheng`) MMIO/GPIO/Bus definitions (`include/sm8550_mmio.h`)
- Safe TLMM GPIO, QUPv3 GENI SPI/I2C, TrustZone SCM, and 3-level 4 KiB KGSL-SMMU helpers
- Cross-platform Clang/LLD + `osslsigncode` ARM64 `.sys` driver builder (`tools/win_arm64_build.py`)

## License

This repository is licensed under the **GNU Affero General Public License v3.0 or later (`AGPL-3.0-or-later`)**. See [LICENSE](LICENSE) for the full license text.
