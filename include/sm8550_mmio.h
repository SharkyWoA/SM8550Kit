#pragma once
/*
 * sm8550_mmio.h - Verified Qualcomm SM8550 (Kailua) physical MMIO regions
 * Sources: sm8550.dtsi, sm8550-xiaomi-sheng.dts, UniXNU-sm8550-common, s23-windows-11.
 */
#include <stdint.h>

/* Core Clock & Pin Controllers */
#define SM8550_PA_GCC               0x00100000ULL
#define SM8550_SZ_GCC               0x001F5000U
#define SM8550_PA_TLMM              0x0F100000ULL
#define SM8550_SZ_TLMM              0x00300000U
#define SM8550_TLMM_GPIO_STRIDE     0x1000U

/* Storage & USB */
#define SM8550_PA_UFS_HCI           0x01D84000ULL
#define SM8550_SZ_UFS_HCI           0x00004000U
#define SM8550_PA_USB0_DWC3         0x0A600000ULL
#define SM8550_SZ_USB0_DWC3         0x00200000U

/* Adreno 740 GPU Subsystem */
#define SM8550_PA_KGSL_3D0          0x03D00000ULL
#define SM8550_SZ_KGSL_3D0          0x00040000U
#define SM8550_PA_GMU_AO_DEC0       0x03D40000ULL
#define SM8550_SZ_GMU_AO_DEC0       0x00010000U
#define SM8550_PA_GPU_RSCC          0x03D50000ULL
#define SM8550_SZ_GPU_RSCC          0x00010000U
#define SM8550_PA_GMU_CORE          0x03D6A000ULL
#define SM8550_SZ_GMU_CORE          0x00016000U
#define SM8550_PA_GMU_CX            0x03D7E000ULL
#define SM8550_SZ_GMU_CX            0x00001000U
#define SM8550_PA_GMU_AO_CTRL       0x03D8EC00ULL
#define SM8550_SZ_GMU_AO_CTRL       0x00000100U
#define SM8550_PA_GPUCC             0x03D90000ULL
#define SM8550_SZ_GPUCC             0x0000A000U
#define SM8550_PA_KGSL_SMMU         0x03DA0000ULL
#define SM8550_SZ_KGSL_SMMU         0x00040000U

/* Display Subsystem (MDSS / MDP / DSI0 / DSI1 / DISP_CC) */
#define SM8550_PA_MDSS              0x0AE00000ULL
#define SM8550_SZ_MDSS              0x00001000U
#define SM8550_PA_MDP               0x0AE01000ULL
#define SM8550_SZ_MDP               0x0008F000U
#define SM8550_PA_DSI0              0x0AE94000ULL
#define SM8550_SZ_DSI0              0x00001000U
#define SM8550_PA_DSI1              0x0AE96000ULL
#define SM8550_SZ_DSI1              0x00001000U
#define SM8550_PA_DISP_CC           0x0AF00000ULL
#define SM8550_SZ_DISP_CC           0x00020000U

/* CPU Frequency (EPSS) & Thermal (TSENS) */
#define SM8550_PA_EPSS_L3           0x18590000ULL
#define SM8550_PA_EPSS_SILVER       0x18591000ULL
#define SM8550_PA_EPSS_GOLD         0x18592000ULL
#define SM8550_PA_EPSS_GOLD_PLUS    0x18593000ULL
#define SM8550_SZ_EPSS_DOMAIN       0x00001000U
#define SM8550_PA_TSENS0_SROT       0x0C222000ULL
#define SM8550_PA_TSENS0_TM         0x0C263000ULL
#define SM8550_PA_TSENS1_TM         0x0C265000ULL
#define SM8550_SZ_TSENS_TM          0x00001000U

/* QUPv3 GENI Serial Engines (I2C / SPI / UART) */
#define SM8550_PA_QUP0_BASE         0x00980000ULL  /* SE0..SE7, stride 0x4000 */
#define SM8550_PA_QUP1_BASE         0x00A80000ULL  /* SE0..SE7, stride 0x4000 */
#define SM8550_PA_QUP2_BASE         0x00880000ULL  /* SE0..SE7, stride 0x4000 */
#define SM8550_QUP_SE_STRIDE        0x00004000U

/* PCIe0 (WCN7850 Wi-Fi 6E/7) */
#define SM8550_PA_PCIE0_ECAM        0x60000000ULL
#define SM8550_PA_PCIE0_PARF        0x01C00000ULL

/* Camera Subsystem (CAMSS / CCI / CAMCC) */
#define SM8550_PA_CAMSS             0x0AC00000ULL
#define SM8550_PA_CCI0              0x0AC15000ULL
#define SM8550_PA_CCI1              0x0AC16000ULL
#define SM8550_PA_CAMCC             0x0AD00000ULL

/* RPMh / Command DB / SPMI / GIC */
#define SM8550_PA_APPS_RSC          0x17A00000ULL
#define SM8550_PA_CMD_DB            0x81C60000ULL
#define SM8550_PA_GICD              0x17A00000ULL
#define SM8550_PA_GICR              0x17A60000ULL

/* GPUCC safety checks (MUST be verified before touching KGSL/GMU MMIO to avoid WHEA 0x124) */
#define SM8550_GPUCC_CX_GDSCR       0x9104U
#define SM8550_GPUCC_GX_GDSCR       0x9020U
#define SM8550_GDSCR_PWR_ON_BIT     (1U << 31)

/* Xiaomi Pad 6S Pro (sheng) board-specific verified GPIO & Bus constants */
#define SHENG_PANEL_WIDTH           3048U
#define SHENG_PANEL_HEIGHT          2032U
#define SHENG_PANEL_HZ_DEFAULT      120U
#define SHENG_PANEL_HZ_MAX          144U
#define SHENG_GPIO_PANEL_RESET      133U
#define SHENG_GPIO_BL_ENABLE        128U
#define SHENG_GPIO_BL_VDDPOS        30U
#define SHENG_GPIO_TOUCH_IRQ        25U
#define SHENG_GPIO_KBD_IRQ          62U
#define SHENG_GPIO_KBD_RESET        58U
#define SHENG_GPIO_KBD_SLEEP        57U
#define SHENG_GPIO_KBD_STATUS       56U
#define SHENG_GPIO_FPC_IRQ          40U
#define SHENG_GPIO_FPC_RESET        41U
#define SHENG_GPIO_PS5169_RESET     7U
#define SHENG_GPIO_CAM_DEPTH_RST    117U
#define SHENG_GPIO_CAM_REAR_RST     118U
#define SHENG_GPIO_CAM_FRONT_RST    120U
#define SHENG_I2C_NANOSIC_ADDR      0x4CU
#define SHENG_I2C_KTZ8866_ADDR      0x11U
#define SHENG_I2C_PS5169_ADDR       0x28U
#define SHENG_I2C_FSA4480_ADDR      0x42U
