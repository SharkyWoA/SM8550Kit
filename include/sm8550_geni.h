#pragma once
/*
 * sm8550_geni.h - Qualcomm QUPv3 GENI Serial Engine (I2C & SPI) MMIO primitives
 * Shared across WinNovatekTouch (SPI), WinNanosicKeyboard (I2C), WinQcomPower, WinQcomUsb.
 * Supports full FIFO streaming for >64B I2C (68B Nanosic) and >5KB SPI (Novatek THP frames).
 */
#include "win_nt_min.h"
#include "sm8550_mmio.h"

#ifndef STATUS_IO_DEVICE_ERROR
#define STATUS_IO_DEVICE_ERROR  ((NTSTATUS)0xC0000185L)
#endif

/* Common GENI SE registers */
#define GENI_FW_REVISION        0x0000U
#define GENI_FORCE_DEFAULT      0x0020U
#define GENI_OUTPUT_CTRL        0x0024U
#define GENI_CGC_CTRL           0x0028U
#define GENI_STATUS             0x0040U
#define GENI_SER_M_CLK_CFG      0x0048U
#define GENI_CLK_SEL            0x007CU
#define GENI_BYTE_GRAN          0x0254U
#define GENI_DMA_MODE_EN        0x0258U
#define GENI_TX_PACKING_CFG0    0x0260U
#define GENI_TX_PACKING_CFG1    0x0264U
#define GENI_RX_PACKING_CFG0    0x0284U
#define GENI_RX_PACKING_CFG1    0x0288U
#define GENI_M_CMD0             0x0600U
#define GENI_M_CMD_CTRL         0x0604U
#define GENI_M_IRQ_STATUS       0x0610U
#define GENI_M_IRQ_EN           0x0614U
#define GENI_M_IRQ_CLEAR        0x0618U
#define GENI_TX_FIFOn           0x0700U
#define GENI_RX_FIFOn           0x0780U
#define GENI_TX_FIFO_STATUS     0x0800U
#define GENI_RX_FIFO_STATUS     0x0804U
#define GENI_TX_WATERMARK       0x080CU
#define GENI_RX_WATERMARK       0x0810U
#define GENI_SE_HW_PARAM_0      0x0E24U
#define GENI_SE_HW_PARAM_1      0x0E28U

#define GENI_PROTO_SPI          1U
#define GENI_PROTO_UART         2U
#define GENI_PROTO_I2C          3U

#define GENI_M_CMD_DONE_EN      (1U << 0)
#define GENI_M_CMD_OVERRUN_EN   (1U << 1)
#define GENI_M_ILLEGAL_CMD_EN   (1U << 2)
#define GENI_M_CMD_FAILURE_EN   (1U << 3)
#define GENI_M_CMD_CANCEL_EN    (1U << 4)
#define GENI_M_CMD_ABORT_EN     (1U << 5)
#define GENI_M_GP_IRQ_MASK      (0x3FU << 9)
#define GENI_M_ERR_MASK         (GENI_M_CMD_OVERRUN_EN | GENI_M_ILLEGAL_CMD_EN | GENI_M_CMD_FAILURE_EN | GENI_M_GP_IRQ_MASK)

/* I2C specific registers */
#define SE_I2C_TX_TRANS_LEN     0x026CU
#define SE_I2C_RX_TRANS_LEN     0x0270U
#define SE_I2C_SCL_COUNTERS     0x0278U
#define I2C_WRITE_OPCODE        (1U << 27)
#define I2C_READ_OPCODE         (2U << 27)
#define I2C_SLV_ADDR_SHFT       9U

/* SPI specific registers */
#define SE_SPI_TRANS_CFG        0x025CU
#define SE_SPI_WORD_LEN         0x0268U
#define SE_SPI_TX_TRANS_LEN     0x026CU
#define SE_SPI_RX_TRANS_LEN     0x0270U
#define SPI_TX_ONLY             (1U << 27)
#define SPI_RX_ONLY             (2U << 27)
#define SPI_TX_RX               (3U << 27)

static inline void geni_abort_cmd(volatile void *se_va) {
    mmio_write32(se_va, GENI_M_CMD_CTRL, (1U << 2)); /* CANCEL */
    for (uint32_t i = 0; i < 200; i++) {
        uint32_t st = mmio_read32(se_va, GENI_M_IRQ_STATUS);
        if (st & GENI_M_CMD_CANCEL_EN) { mmio_write32(se_va, GENI_M_IRQ_CLEAR, st); return; }
        KeStallExecutionProcessor(10);
    }
    mmio_write32(se_va, GENI_M_CMD_CTRL, (1U << 1)); /* ABORT */
    for (uint32_t i = 0; i < 200; i++) {
        uint32_t st = mmio_read32(se_va, GENI_M_IRQ_STATUS);
        if (st & GENI_M_CMD_ABORT_EN) { mmio_write32(se_va, GENI_M_IRQ_CLEAR, st); return; }
        KeStallExecutionProcessor(10);
    }
}

static inline BOOLEAN geni_gcc_clock_ready(volatile void *gcc_va, uint32_t cbcr_off) {
    if (!gcc_va) return FALSE;
    uint32_t v = mmio_read32(gcc_va, cbcr_off);
    return ((v & SM8550_GCC_CBCR_CLK_OFF) == 0U) || ((v & 2U) != 0U);
}

static inline BOOLEAN geni_vote_clocks(volatile void *gcc_va, uint32_t vote_off, uint32_t vote_bits,
                                       const uint32_t *halt_regs, uint32_t halt_cnt) {
    if (!gcc_va) return FALSE;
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

static inline void geni_setup_fifo_packing(volatile void *se_va) {
    /* 4 bytes per FIFO word, LSB first (standard 8-bit byte packing matching Linux geni_se_config_packing) */
    mmio_write32(se_va, GENI_DMA_MODE_EN, 0U);
    mmio_write32(se_va, GENI_TX_PACKING_CFG0, 0x000F80FEU);
    mmio_write32(se_va, GENI_TX_PACKING_CFG1, 0x000FFEFEU);
    mmio_write32(se_va, GENI_RX_PACKING_CFG0, 0x000F80FEU);
    mmio_write32(se_va, GENI_RX_PACKING_CFG1, 0x000FFEFEU);
}

static inline NTSTATUS geni_i2c_write(volatile void *se_va, uint8_t addr7, const uint8_t *buf, uint32_t len) {
    if (!se_va || !buf || len == 0 || len > 128U) return STATUS_INVALID_PARAMETER;
    uint32_t tx_depth = ((mmio_read32(se_va, GENI_SE_HW_PARAM_0) >> 16) & 0x3FU);
    if (tx_depth == 0) tx_depth = 16U;

    mmio_write32(se_va, GENI_M_IRQ_CLEAR, 0xFFFFFFFFU);
    mmio_write32(se_va, SE_I2C_TX_TRANS_LEN, len);
    mmio_write32(se_va, GENI_M_CMD0, I2C_WRITE_OPCODE | ((uint32_t)(addr7 & 0x7FU) << I2C_SLV_ADDR_SHFT));

    uint32_t i = 0;
    for (uint32_t t = 0; t < 4000U; t++) {
        while (i < len) {
            uint32_t used = mmio_read32(se_va, GENI_TX_FIFO_STATUS) & 0x0FFFFFFFU;
            if (used + 1U >= tx_depth) break;
            uint32_t w = 0;
            for (uint32_t b = 0; b < 4U && (i + b) < len; b++) w |= ((uint32_t)buf[i + b]) << (8U * b);
            mmio_write32(se_va, GENI_TX_FIFOn, w);
            i += 4U;
        }
        uint32_t st = mmio_read32(se_va, GENI_M_IRQ_STATUS);
        if (st & GENI_M_ERR_MASK) {
            mmio_write32(se_va, GENI_M_IRQ_CLEAR, st);
            geni_abort_cmd(se_va);
            return STATUS_IO_DEVICE_ERROR;
        }
        if (st & GENI_M_CMD_DONE_EN) {
            mmio_write32(se_va, GENI_M_IRQ_CLEAR, st);
            return STATUS_SUCCESS;
        }
        KeStallExecutionProcessor(10);
    }
    geni_abort_cmd(se_va);
    return STATUS_IO_TIMEOUT;
}

static inline NTSTATUS geni_i2c_read(volatile void *se_va, uint8_t addr7, uint8_t *buf, uint32_t len) {
    if (!se_va || !buf || len == 0 || len > 128U) return STATUS_INVALID_PARAMETER;
    mmio_write32(se_va, GENI_M_IRQ_CLEAR, 0xFFFFFFFFU);
    mmio_write32(se_va, SE_I2C_RX_TRANS_LEN, len);
    mmio_write32(se_va, GENI_M_CMD0, I2C_READ_OPCODE | ((uint32_t)(addr7 & 0x7FU) << I2C_SLV_ADDR_SHFT));

    uint32_t got = 0;
    for (uint32_t t = 0; t < 4000U; t++) {
        uint32_t rx_words = mmio_read32(se_va, GENI_RX_FIFO_STATUS) & 0x01FFFFFFU;
        while (rx_words > 0U && got < len) {
            uint32_t w = mmio_read32(se_va, GENI_RX_FIFOn);
            for (uint32_t b = 0; b < 4U && got < len; b++) buf[got++] = (uint8_t)((w >> (8U * b)) & 0xFFU);
            rx_words--;
        }
        uint32_t st = mmio_read32(se_va, GENI_M_IRQ_STATUS);
        if (st & GENI_M_ERR_MASK) {
            mmio_write32(se_va, GENI_M_IRQ_CLEAR, st);
            geni_abort_cmd(se_va);
            return STATUS_IO_DEVICE_ERROR;
        }
        if ((st & GENI_M_CMD_DONE_EN) && got >= len) {
            mmio_write32(se_va, GENI_M_IRQ_CLEAR, st);
            return STATUS_SUCCESS;
        }
        KeStallExecutionProcessor(10);
    }
    geni_abort_cmd(se_va);
    return STATUS_IO_TIMEOUT;
}

static inline NTSTATUS geni_spi_xfer(volatile void *se_va, const uint8_t *tx, uint8_t *rx, uint32_t len) {
    if (!se_va || len == 0 || len > 8192U) return STATUS_INVALID_PARAMETER;
    uint32_t tx_depth = ((mmio_read32(se_va, GENI_SE_HW_PARAM_0) >> 16) & 0x3FU);
    if (tx_depth == 0) tx_depth = 16U;

    mmio_write32(se_va, GENI_M_IRQ_CLEAR, 0xFFFFFFFFU);
    mmio_write32(se_va, SE_SPI_WORD_LEN, 4U); /* 8-bit words: (8 - 4) = 4 */
    if (tx) mmio_write32(se_va, SE_SPI_TX_TRANS_LEN, len);
    if (rx) mmio_write32(se_va, SE_SPI_RX_TRANS_LEN, len);
    uint32_t op = (tx && rx) ? SPI_TX_RX : (tx ? SPI_TX_ONLY : SPI_RX_ONLY);
    mmio_write32(se_va, GENI_M_CMD0, op);

    uint32_t sent = 0, got = 0;
    for (uint32_t t = 0; t < 20000U; t++) {
        if (tx && sent < len) {
            uint32_t used = mmio_read32(se_va, GENI_TX_FIFO_STATUS) & 0x0FFFFFFFU;
            while (sent < len && (used + 1U) < tx_depth) {
                uint32_t w = 0;
                for (uint32_t b = 0; b < 4U && (sent + b) < len; b++) w |= ((uint32_t)tx[sent + b]) << (8U * b);
                mmio_write32(se_va, GENI_TX_FIFOn, w);
                sent += 4U;
                used++;
            }
        }
        if (rx && got < len) {
            uint32_t rx_words = mmio_read32(se_va, GENI_RX_FIFO_STATUS) & 0x01FFFFFFU;
            while (rx_words > 0U && got < len) {
                uint32_t w = mmio_read32(se_va, GENI_RX_FIFOn);
                for (uint32_t b = 0; b < 4U && got < len; b++) rx[got++] = (uint8_t)((w >> (8U * b)) & 0xFFU);
                rx_words--;
            }
        }
        uint32_t st = mmio_read32(se_va, GENI_M_IRQ_STATUS);
        if (st & (GENI_M_CMD_OVERRUN_EN | GENI_M_ILLEGAL_CMD_EN | GENI_M_CMD_FAILURE_EN)) {
            mmio_write32(se_va, GENI_M_IRQ_CLEAR, st);
            geni_abort_cmd(se_va);
            return STATUS_IO_DEVICE_ERROR;
        }
        if ((st & GENI_M_CMD_DONE_EN) && (!rx || got >= len)) {
            mmio_write32(se_va, GENI_M_IRQ_CLEAR, st);
            return STATUS_SUCCESS;
        }
        KeStallExecutionProcessor(5);
    }
    geni_abort_cmd(se_va);
    return STATUS_IO_TIMEOUT;
}
