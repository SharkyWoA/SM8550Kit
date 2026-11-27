#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/sm8550_smmu.h"

#define MAX_PAGES 64
typedef struct {
    uint8_t *pages[MAX_PAGES];
    uint64_t pas[MAX_PAGES];
    int count;
} mock_pool_t;

static int mock_alloc(void *ctx, uint64_t **out_va, uint64_t *out_pa) {
    mock_pool_t *p = (mock_pool_t *)ctx;
    if (p->count >= MAX_PAGES) return -1;
    uint8_t *buf = (uint8_t *)calloc(1, SMMU_PAGE_SIZE);
    p->pages[p->count] = buf;
    p->pas[p->count] = 0x100000000ULL + (uint64_t)p->count * SMMU_PAGE_SIZE;
    *out_va = (uint64_t *)buf;
    *out_pa = p->pas[p->count];
    p->count++;
    return 0;
}

static uint64_t *mock_pa_to_va(void *ctx, uint64_t pa) {
    mock_pool_t *p = (mock_pool_t *)ctx;
    for (int i = 0; i < p->count; i++) {
        if (p->pas[i] == pa) return (uint64_t *)p->pages[i];
    }
    return NULL;
}

int main(void) {
    mock_pool_t pool = {0};
    smmu_pt_t pt;
    smmu_page_alloc_t a = { &pool, mock_alloc, mock_pa_to_va };
    assert(smmu_pt_init(&pt, a) == 0);
    assert(smmu_pt_map_page(&pt, 0x00400000ULL, 0x88001000ULL, SMMU_PTE_ATTR_IDX(SMMU_MAIR_WB) | SMMU_PTE_SH_INNER) == 0);
    assert(smmu_pt_map_page(&pt, 0x40001000ULL, 0x99002000ULL, SMMU_PTE_ATTR_IDX(SMMU_MAIR_NC)) == 0);
    assert(pt.mapped_pages == 2);
    assert(smmu_pt_walk(&pt, 0x00400123ULL) == 0x88001123ULL);
    assert(smmu_pt_walk(&pt, 0x40001ABCULL) == 0x99002ABCULL);
    assert(smmu_pt_unmap_page(&pt, 0x00400000ULL) == 0);
    assert(pt.mapped_pages == 1);
    assert(smmu_pt_walk(&pt, 0x00400123ULL) == 0);
    for (int i = 0; i < pool.count; i++) free(pool.pages[i]);
    printf("PASS: sm8550_smmu 3-level 4KiB page table host test\n");
    return 0;
}
