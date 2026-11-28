#pragma once
#include "win_nt_min.h"
#include "sm8550_mmio.h"

static inline BOOLEAN geni_gcc_clock_ready(volatile void *gcc_va, uint32_t cbcr_off) {
    if (!gcc_va) return FALSE;
    uint32_t v = mmio_read32(gcc_va, cbcr_off);
    return ((v & SM8550_GCC_CBCR_CLK_OFF) == 0U) || ((v & 2U) != 0U);
}

static inline BOOLEAN geni_vote_clocks(volatile void *gcc_va, uint32_t vote_off, uint32_t vote_bits,
                                       const uint32_t *halt_regs, uint32_t halt_cnt) {
    if (!gcc_va) return FALSE;
    /* Vote GPLL0 first (feeds QUP DFS levels) and wait for lock (bit 31 at GCC + 0x0) */
    mmio_write32(gcc_va, SM8550_GCC_GPLL0_VOTE, mmio_read32(gcc_va, SM8550_GCC_GPLL0_VOTE) | 1U);
    for (uint32_t g = 0; g < 2000U; g++) {
        if (mmio_read32(gcc_va, 0x0000U) & (1U << 31)) break;
        KeStallExecutionProcessor(10);
    }
    mmio_write32(gcc_va, vote_off, mmio_read32(gcc_va, vote_off) | vote_bits);
    for (uint32_t t = 0; t < 2000U; t++) {
        BOOLEAN all_ok = TRUE;
        for (uint32_t i = 0; i < halt_cnt; i++) {
            if (!geni_gcc_clock_ready(gcc_va, halt_regs[i])) { all_ok = FALSE; break; }
        }
        if (all_ok) return TRUE;
        KeStallExecutionProcessor(10);
    }
    return FALSE;
}
