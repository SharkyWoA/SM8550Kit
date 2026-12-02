#pragma once
/*
 * sm8550_tlmm.h - Safe Qualcomm SM8550 TLMM GPIO helpers.
 * Guarded against TZ-reserved pins (GPIO 36..39 on sheng) to prevent WHEA 0x124 SError aborts.
 */
#include "win_nt_min.h"
#include "sm8550_mmio.h"

#define TLMM_GPIO_CFG(n)        ((uint32_t)(n) * SM8550_TLMM_GPIO_STRIDE + 0x0000U)
#define TLMM_GPIO_IN_OUT(n)     ((uint32_t)(n) * SM8550_TLMM_GPIO_STRIDE + 0x0004U)
#define TLMM_GPIO_INTR_CFG(n)   ((uint32_t)(n) * SM8550_TLMM_GPIO_STRIDE + 0x0008U)
#define TLMM_GPIO_INTR_STAT(n)  ((uint32_t)(n) * SM8550_TLMM_GPIO_STRIDE + 0x000CU)

#define TLMM_IN_BIT             (1U << 0)
#define TLMM_OUT_BIT            (1U << 1)
#define TLMM_OE_BIT             (1U << 9)

#define TLMM_PULL_NONE          0U
#define TLMM_PULL_DOWN          1U
#define TLMM_PULL_KEEPER        2U
#define TLMM_PULL_UP            3U

static inline BOOLEAN sm8550_gpio_is_tz_reserved(uint32_t pin) {
    return (pin >= 36U && pin <= 39U) || (pin >= 211U);
}

static inline void sm8550_gpio_cfg(volatile void *tlmm_va, uint32_t pin, uint32_t func,
                                   uint32_t drv_code, uint32_t pull, BOOLEAN output_enable) {
    if (!tlmm_va || sm8550_gpio_is_tz_reserved(pin)) return;
    uint32_t v = (pull & 3U) | ((func & 0xFU) << 2) | ((drv_code & 7U) << 6) | (output_enable ? TLMM_OE_BIT : 0U);
    mmio_write32(tlmm_va, TLMM_GPIO_CFG(pin), v);
}

static inline BOOLEAN sm8550_gpio_read(volatile void *tlmm_va, uint32_t pin) {
    if (!tlmm_va || sm8550_gpio_is_tz_reserved(pin)) return FALSE;
    return (mmio_read32(tlmm_va, TLMM_GPIO_IN_OUT(pin)) & TLMM_IN_BIT) != 0;
}

static inline void sm8550_gpio_write(volatile void *tlmm_va, uint32_t pin, BOOLEAN high) {
    if (!tlmm_va || sm8550_gpio_is_tz_reserved(pin)) return;
    uint32_t v = mmio_read32(tlmm_va, TLMM_GPIO_IN_OUT(pin));
    if (high) v |= TLMM_OUT_BIT;
    else      v &= ~TLMM_OUT_BIT;
    mmio_write32(tlmm_va, TLMM_GPIO_IN_OUT(pin), v);
}

static inline BOOLEAN sm8550_gpio_intr_pending(volatile void *tlmm_va, uint32_t pin) {
    if (!tlmm_va || sm8550_gpio_is_tz_reserved(pin)) return FALSE;
    return (mmio_read32(tlmm_va, TLMM_GPIO_INTR_STAT(pin)) & 1U) != 0;
}

static inline void sm8550_gpio_intr_clear(volatile void *tlmm_va, uint32_t pin) {
    if (!tlmm_va || sm8550_gpio_is_tz_reserved(pin)) return;
    mmio_write32(tlmm_va, TLMM_GPIO_INTR_STAT(pin), 0U);
    /* Mandatory readback + dsb sy: ensure posted write reaches TLMM BEFORE GICv3 ICC_EOIR1_EL1
     * retires on shared level-triggered GSIV 240 (prevents spurious re-entry / interrupt storm). */
    (void)mmio_read32(tlmm_va, TLMM_GPIO_INTR_STAT(pin));
    __asm__ volatile("dsb sy" ::: "memory");
}

/* Arm TLMM summary IRQ (GIC SPI 208 -> GSIV 240) for a pin.
 * detect: 0=level, 1=rising, 2=falling, 3=both edges. target=3 (APPS).
 * Matches mainline pinctrl-msm.c / pinctrl-sm8550.c: clears DIR_CONN_EN (bit 8),
 * sets TARGET=3 (APPS), RAW_STATUS_EN (bit 4), POLARITY=1, DETECT, clears latched status,
 * then enables INTR_ENABLE (bit 0) with readback barrier. */
static inline void sm8550_gpio_intr_arm(volatile void *tlmm_va, uint32_t pin, uint32_t detect, BOOLEAN enable) {
    if (!tlmm_va || sm8550_gpio_is_tz_reserved(pin)) return;
    uint32_t cfg = mmio_read32(tlmm_va, TLMM_GPIO_INTR_CFG(pin));
    cfg &= ~((1U << 8) | (7U << 5) | (3U << 2) | (1U << 1) | 1U);
    cfg |= (3U << 5) | ((detect & 3U) << 2) | (1U << 1) | (1U << 4);
    mmio_write32(tlmm_va, TLMM_GPIO_INTR_CFG(pin), cfg);
    mmio_write32(tlmm_va, TLMM_GPIO_INTR_STAT(pin), 0U);
    if (enable) mmio_write32(tlmm_va, TLMM_GPIO_INTR_CFG(pin), cfg | 1U);
    (void)mmio_read32(tlmm_va, TLMM_GPIO_INTR_CFG(pin));
    __asm__ volatile("dsb sy" ::: "memory");
}

/* Known sheng APPS-owned TLMM summary IRQ pins (all share GIC SPI 208 / GSIV 240). */
static inline BOOLEAN sm8550_sheng_is_owned_tlmm_irq(uint32_t pin) {
    return pin == 25U || pin == 40U || pin == 62U || pin == 171U || pin == 172U;
}

/* Sweep all non-TZ, non-owned SM8550 TLMM GPIOs (0..210) and mask/clear any stray
 * APPS-targeted summary IRQ (INTR_ENABLE=1 && TARGET=3) left armed by XBL/ABL/UEFI
 * or peripherals (e.g., CS35L43 LEVEL_LOW IRQs). Returns count of masked stray pins. */
static inline uint32_t sm8550_tlmm_mask_stray_irqs(volatile void *tlmm_va, uint32_t *first_pin_out, uint32_t *first_cfg_out) {
    if (first_pin_out) *first_pin_out = 0xFFFFFFFFU;
    if (first_cfg_out) *first_cfg_out = 0U;
    if (!tlmm_va) return 0U;
    uint32_t masked = 0U;
    for (uint32_t pin = 0U; pin < 211U; ++pin) {
        if (sm8550_gpio_is_tz_reserved(pin) || sm8550_sheng_is_owned_tlmm_irq(pin))
            continue;
        uint32_t cfg = mmio_read32(tlmm_va, TLMM_GPIO_INTR_CFG(pin));
        if ((cfg & 1U) != 0U && ((cfg >> 5) & 7U) == 3U) {
            if (masked == 0U) {
                if (first_pin_out) *first_pin_out = pin;
                if (first_cfg_out) *first_cfg_out = cfg;
            }
            mmio_write32(tlmm_va, TLMM_GPIO_INTR_CFG(pin), cfg & ~1U);
            mmio_write32(tlmm_va, TLMM_GPIO_INTR_STAT(pin), 0U);
            masked++;
        }
    }
    if (masked > 0U) {
        (void)mmio_read32(tlmm_va, TLMM_GPIO_INTR_STAT(0U));
        __asm__ volatile("dsb sy" ::: "memory");
    }
    return masked;
}

/* Fast check (5 MMIO reads) whether any sheng APPS-owned TLMM summary IRQ pin is pending. */
static inline BOOLEAN sm8550_sheng_any_owned_tlmm_irq_pending(volatile void *tlmm_va) {
    if (!tlmm_va) return FALSE;
    return sm8550_gpio_intr_pending(tlmm_va, 25U) ||
           sm8550_gpio_intr_pending(tlmm_va, 40U) ||
           sm8550_gpio_intr_pending(tlmm_va, 62U) ||
           sm8550_gpio_intr_pending(tlmm_va, 171U) ||
           sm8550_gpio_intr_pending(tlmm_va, 172U);
}

/* DIRQL-safe stray-IRQ defense for shared level-high TLMM summary GSIV 240:
 * Called ONLY after a driver checks its own pin(s) and finds them NOT pending.
 *  - If any sibling owned pin (25/40/62/171/172) is pending: returns FALSE immediately so
 *    Windows chains GSIV 240 to the owning driver's ISR (zero chance of swallowing real IRQs).
 *  - If NO owned pin is pending: sweeps pins 0..210 (skipping TZ 36..39) to mask & clear any
 *    stray APPS-targeted pending pin (INTR_STAT=1 && INTR_ENABLE=1 && TARGET=3) and returns TRUE
 *    so GSIV 240 drops LOW before GICv3 EOI and NEVER trips Windows ARM64 HAL GICD_ICENABLER
 *    interrupt-storm protection! */
static inline BOOLEAN sm8550_tlmm_isr_defend_stray(volatile void *tlmm_va,
                                                   uint32_t *stray_pin_out,
                                                   uint32_t *stray_cfg_out,
                                                   uint32_t *stray_cnt_out) {
    if (stray_pin_out) *stray_pin_out = 0xFFFFFFFFU;
    if (stray_cfg_out) *stray_cfg_out = 0U;
    if (stray_cnt_out) *stray_cnt_out = 0U;
    if (!tlmm_va) return FALSE;
    if (sm8550_sheng_any_owned_tlmm_irq_pending(tlmm_va))
        return FALSE;

    uint32_t masked = 0U;
    for (uint32_t pin = 0U; pin < 211U; ++pin) {
        if (sm8550_gpio_is_tz_reserved(pin) || sm8550_sheng_is_owned_tlmm_irq(pin))
            continue;
        if ((mmio_read32(tlmm_va, TLMM_GPIO_INTR_STAT(pin)) & 1U) == 0U)
            continue;
        uint32_t cfg = mmio_read32(tlmm_va, TLMM_GPIO_INTR_CFG(pin));
        if ((cfg & 1U) != 0U && ((cfg >> 5) & 7U) == 3U) {
            if (masked == 0U) {
                if (stray_pin_out) *stray_pin_out = pin;
                if (stray_cfg_out) *stray_cfg_out = cfg;
            }
            mmio_write32(tlmm_va, TLMM_GPIO_INTR_CFG(pin), cfg & ~1U);
            mmio_write32(tlmm_va, TLMM_GPIO_INTR_STAT(pin), 0U);
            masked++;
        }
    }
    if (masked > 0U) {
        (void)mmio_read32(tlmm_va, TLMM_GPIO_INTR_STAT(0U));
        __asm__ volatile("dsb sy" ::: "memory");
    }
    if (stray_cnt_out) *stray_cnt_out = masked;
    return TRUE;
}

/* Read SM8550 GIC-600 Distributor enable/pending/active bits for an SPI INTID (e.g. 240). */
static inline BOOLEAN sm8550_gic_spi_state(volatile void *gicd_va, uint32_t intid,
                                           uint32_t *en_out, uint32_t *pend_out, uint32_t *act_out) {
    if (en_out) *en_out = 0U;
    if (pend_out) *pend_out = 0U;
    if (act_out) *act_out = 0U;
    if (!gicd_va || intid < 32U || intid >= 1020U) return FALSE;
    uint32_t reg = (intid >> 5) * 4U;
    uint32_t bit = intid & 31U;
    if (en_out)   *en_out   = (mmio_read32(gicd_va, 0x0100U + reg) >> bit) & 1U;
    if (pend_out) *pend_out = (mmio_read32(gicd_va, 0x0200U + reg) >> bit) & 1U;
    if (act_out)  *act_out  = (mmio_read32(gicd_va, 0x0300U + reg) >> bit) & 1U;
    return TRUE;
}

/* Atomically set GICD_ISENABLER bit for an SPI INTID (only call AFTER sweeping stray TLMM IRQs). */
static inline void sm8550_gic_spi_reenable(volatile void *gicd_va, uint32_t intid) {
    if (!gicd_va || intid < 32U || intid >= 1020U) return;
    uint32_t reg = (intid >> 5) * 4U;
    uint32_t mask = 1U << (intid & 31U);
    mmio_write32(gicd_va, 0x0100U + reg, mask);
    (void)mmio_read32(gicd_va, 0x0100U + reg);
    __asm__ volatile("dsb sy" ::: "memory");
}
