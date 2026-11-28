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
}

/* Arm TLMM summary IRQ (GIC SPI 208 -> GSIV 240) for a pin.
 * detect: 0=level, 1=rising, 2=falling, 3=both edges. target=3 (APPS). */
static inline void sm8550_gpio_intr_arm(volatile void *tlmm_va, uint32_t pin, uint32_t detect, BOOLEAN enable) {
    if (!tlmm_va || sm8550_gpio_is_tz_reserved(pin)) return;
    uint32_t cfg = mmio_read32(tlmm_va, TLMM_GPIO_INTR_CFG(pin));
    cfg &= ~((7U << 5) | (3U << 2) | (1U << 1) | 1U);
    cfg |= (3U << 5) | ((detect & 3U) << 2) | (1U << 1) | (1U << 4);
    mmio_write32(tlmm_va, TLMM_GPIO_INTR_CFG(pin), cfg);
    mmio_write32(tlmm_va, TLMM_GPIO_INTR_STAT(pin), 0U);
    if (enable) mmio_write32(tlmm_va, TLMM_GPIO_INTR_CFG(pin), cfg | 1U);
}
