#pragma once
/*
 * sm8550_scm.h - ARM64 Qualcomm TrustZone SCM (SMC) call wrapper for
 * PIL authentication (ZAP shader, ADSP, WCN7850) and secure memory handoff.
 */
#include <stdint.h>

typedef struct sm8550_scm_res {
    uint64_t r0, r1, r2, r3;
} sm8550_scm_res_t;

static inline sm8550_scm_res_t sm8550_smc64(
    uint64_t fn_id, uint64_t arginfo,
    uint64_t a0, uint64_t a1, uint64_t a2)
{
    register uint64_t x0 __asm__("x0") = fn_id;
    register uint64_t x1 __asm__("x1") = arginfo;
    register uint64_t x2 __asm__("x2") = a0;
    register uint64_t x3 __asm__("x3") = a1;
    register uint64_t x4 __asm__("x4") = a2;
    __asm__ volatile("smc #0"
        : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3)
        : "r"(x4)
        : "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12",
          "x13", "x14", "x15", "x16", "x17", "memory");
    sm8550_scm_res_t res = { x0, x1, x2, x3 };
    return res;
}

/* Standard Qualcomm PIL PAS SMC IDs (AArch64 fast/std owning calls) */
#define QCOM_SCM_PIL_PAS_INIT_IMAGE   0xC2000201ULL
#define QCOM_SCM_PIL_PAS_MEM_SETUP    0xC2000202ULL
#define QCOM_SCM_PIL_PAS_AUTH_RESET   0xC2000205ULL
#define QCOM_SCM_PIL_PAS_SHUTDOWN     0xC2000206ULL
#define QCOM_SCM_GPU_ZAP_PAS_ID       13U
