#pragma once
/*
 * sm8550_smmu.h - ARM64 3-level 4 KiB page table & GPU VA allocator for
 * Adreno 740 KGSL-SMMU (qsmmu-v500). Host-testable with ASan/UBSan.
 */
#include <stdint.h>
#include <stddef.h>

#define SMMU_PAGE_SIZE      4096ULL
#define SMMU_PAGE_SHIFT     12U
#define SMMU_ENTRIES        512U
#define SMMU_VA_BITS        39U  /* 3-level 4 KiB: L1(9) + L2(9) + L3(9) + off(12) */

/* ARM64 Stage-1 4 KiB descriptor bits */
#define SMMU_PTE_VALID      (1ULL << 0)
#define SMMU_PTE_TABLE      (1ULL << 1)  /* L1/L2 table descriptor */
#define SMMU_PTE_PAGE       (1ULL << 1)  /* L3 page descriptor */
#define SMMU_PTE_ATTR_IDX(n) (((uint64_t)(n) & 7ULL) << 2)
#define SMMU_PTE_AP_RW      (0ULL << 6)
#define SMMU_PTE_AP_RO      (2ULL << 6)
#define SMMU_PTE_SH_INNER   (3ULL << 8)
#define SMMU_PTE_AF         (1ULL << 10)
#define SMMU_PTE_UXN        (1ULL << 54)
#define SMMU_PTE_PXN        (1ULL << 53)
#define SMMU_PTE_ADDR_MASK  0x0000FFFFFFFFF000ULL

/* MAIR index conventions matching Adreno740 / Linux arm-smmu */
#define SMMU_MAIR_NC        0U   /* Non-cacheable (WC / Device-safe) */
#define SMMU_MAIR_WB        1U   /* Normal Write-Back Cacheable (Coherent) */

typedef struct smmu_page_alloc {
    void *ctx;
    int (*alloc_page)(void *ctx, uint64_t **out_va, uint64_t *out_pa);
    uint64_t *(*pa_to_va)(void *ctx, uint64_t pa);
} smmu_page_alloc_t;

typedef struct smmu_pt {
    uint64_t *l1_va;
    uint64_t  l1_pa;
    smmu_page_alloc_t alloc;
    uint64_t  mapped_pages;
} smmu_pt_t;

static inline int smmu_pt_init(smmu_pt_t *pt, smmu_page_alloc_t alloc) {
    pt->alloc = alloc;
    pt->mapped_pages = 0;
    if (alloc.alloc_page(alloc.ctx, &pt->l1_va, &pt->l1_pa) != 0)
        return -1;
    for (uint32_t i = 0; i < SMMU_ENTRIES; i++) pt->l1_va[i] = 0;
    return 0;
}

static inline int smmu_pt_map_page(smmu_pt_t *pt, uint64_t va, uint64_t pa, uint64_t flags) {
    if ((va & 0xFFFULL) || (pa & 0xFFFULL) || (va >= (1ULL << SMMU_VA_BITS)))
        return -1;
    uint32_t i1 = (uint32_t)((va >> 30) & 0x1FFU);
    uint32_t i2 = (uint32_t)((va >> 21) & 0x1FFU);
    uint32_t i3 = (uint32_t)((va >> 12) & 0x1FFU);

    uint64_t *l2_va = NULL;
    if (!(pt->l1_va[i1] & SMMU_PTE_VALID)) {
        uint64_t l2_pa = 0;
        if (pt->alloc.alloc_page(pt->alloc.ctx, &l2_va, &l2_pa) != 0) return -1;
        for (uint32_t i = 0; i < SMMU_ENTRIES; i++) l2_va[i] = 0;
        pt->l1_va[i1] = (l2_pa & SMMU_PTE_ADDR_MASK) | SMMU_PTE_VALID | SMMU_PTE_TABLE;
    } else {
        l2_va = pt->alloc.pa_to_va(pt->alloc.ctx, pt->l1_va[i1] & SMMU_PTE_ADDR_MASK);
    }

    uint64_t *l3_va = NULL;
    if (!(l2_va[i2] & SMMU_PTE_VALID)) {
        uint64_t l3_pa = 0;
        if (pt->alloc.alloc_page(pt->alloc.ctx, &l3_va, &l3_pa) != 0) return -1;
        for (uint32_t i = 0; i < SMMU_ENTRIES; i++) l3_va[i] = 0;
        l2_va[i2] = (l3_pa & SMMU_PTE_ADDR_MASK) | SMMU_PTE_VALID | SMMU_PTE_TABLE;
    } else {
        l3_va = pt->alloc.pa_to_va(pt->alloc.ctx, l2_va[i2] & SMMU_PTE_ADDR_MASK);
    }

    if (!(l3_va[i3] & SMMU_PTE_VALID)) pt->mapped_pages++;
    l3_va[i3] = (pa & SMMU_PTE_ADDR_MASK) | SMMU_PTE_VALID | SMMU_PTE_PAGE | SMMU_PTE_AF | flags;
    return 0;
}

static inline int smmu_pt_unmap_page(smmu_pt_t *pt, uint64_t va) {
    if ((va & 0xFFFULL) || (va >= (1ULL << SMMU_VA_BITS))) return -1;
    uint32_t i1 = (uint32_t)((va >> 30) & 0x1FFU);
    uint32_t i2 = (uint32_t)((va >> 21) & 0x1FFU);
    uint32_t i3 = (uint32_t)((va >> 12) & 0x1FFU);
    if (!(pt->l1_va[i1] & SMMU_PTE_VALID)) return 0;
    uint64_t *l2_va = pt->alloc.pa_to_va(pt->alloc.ctx, pt->l1_va[i1] & SMMU_PTE_ADDR_MASK);
    if (!(l2_va[i2] & SMMU_PTE_VALID)) return 0;
    uint64_t *l3_va = pt->alloc.pa_to_va(pt->alloc.ctx, l2_va[i2] & SMMU_PTE_ADDR_MASK);
    if (l3_va[i3] & SMMU_PTE_VALID) {
        l3_va[i3] = 0;
        pt->mapped_pages--;
    }
    return 0;
}

static inline uint64_t smmu_pt_walk(const smmu_pt_t *pt, uint64_t va) {
    if (va >= (1ULL << SMMU_VA_BITS)) return 0;
    uint32_t i1 = (uint32_t)((va >> 30) & 0x1FFU);
    uint32_t i2 = (uint32_t)((va >> 21) & 0x1FFU);
    uint32_t i3 = (uint32_t)((va >> 12) & 0x1FFU);
    if (!(pt->l1_va[i1] & SMMU_PTE_VALID)) return 0;
    uint64_t *l2_va = pt->alloc.pa_to_va(pt->alloc.ctx, pt->l1_va[i1] & SMMU_PTE_ADDR_MASK);
    if (!(l2_va[i2] & SMMU_PTE_VALID)) return 0;
    uint64_t *l3_va = pt->alloc.pa_to_va(pt->alloc.ctx, l2_va[i2] & SMMU_PTE_ADDR_MASK);
    if (!(l3_va[i3] & SMMU_PTE_VALID)) return 0;
    return (l3_va[i3] & SMMU_PTE_ADDR_MASK) | (va & 0xFFFULL);
}
