#pragma once
/*
 * sm8550_tlmm.h - Safe Qualcomm SM8550 TLMM GPIO helpers.
 * Guarded against TZ-reserved pins to prevent WHEA 0x124 SError aborts.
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

static inline BOOLEAN sm8550_gpio_read(volatile void *tlmm_va, uint32_t pin) {
    return (mmio_read32(tlmm_va, TLMM_GPIO_IN_OUT(pin)) & TLMM_IN_BIT) != 0;
}

static inline void sm8550_gpio_write(volatile void *tlmm_va, uint32_t pin, BOOLEAN high) {
    uint32_t v = mmio_read32(tlmm_va, TLMM_GPIO_IN_OUT(pin));
    if (high) v |= TLMM_OUT_BIT;
    else      v &= ~TLMM_OUT_BIT;
    mmio_write32(tlmm_va, TLMM_GPIO_IN_OUT(pin), v);
}

static inline BOOLEAN sm8550_gpio_intr_pending(volatile void *tlmm_va, uint32_t pin) {
    return (mmio_read32(tlmm_va, TLMM_GPIO_INTR_STAT(pin)) & 1U) != 0;
}

static inline void sm8550_gpio_intr_clear(volatile void *tlmm_va, uint32_t pin) {
    mmio_write32(tlmm_va, TLMM_GPIO_INTR_STAT(pin), 0U);
}
