#pragma once
/*
 * sm8550_geni.h - Qualcomm QUPv3 GENI Serial Engine (I2C & SPI) MMIO primitives
 * Shared across WinNovatekTouch (SPI), WinNanosicKeyboard (I2C), WinQcomPower, WinQcomUsb.
 */
#include "win_nt_min.h"

/* Common GENI SE registers */
#define GENI_STATUS             0x0040U
#define GENI_M_CMD0             0x0600U
#define GENI_M_CMD_CTRL         0x0604U
#define GENI_M_IRQ_STATUS       0x0610U
#define GENI_M_IRQ_CLEAR        0x0618U
#define GENI_TX_FIFOn           0x0700U
#define GENI_RX_FIFOn           0x0780U
#define GENI_TX_FIFO_STATUS     0x0800U
#define GENI_RX_FIFO_STATUS     0x0804U

#define GENI_M_CMD_DONE_EN      (1U << 0)
#define GENI_M_CMD_CANCEL_EN    (1U << 11)
#define GENI_M_CMD_ABORT_EN     (1U << 5)

/* I2C specific registers */
#define SE_I2C_TX_TRANS_LEN     0x026CU
#define SE_I2C_RX_TRANS_LEN     0x0270U
#define I2C_WRITE_OPCODE        (1U << 27)
#define I2C_READ_OPCODE         (2U << 27)
#define I2C_SLV_ADDR_SHFT       9U

/* SPI specific registers */
#define SE_SPI_TX_TRANS_LEN     0x026CU
#define SE_SPI_RX_TRANS_LEN     0x0270U
#define SPI_TX_ONLY             (1U << 27)
#define SPI_RX_ONLY             (2U << 27)
#define SPI_TX_RX               (3U << 27)

static inline NTSTATUS geni_wait_m_done(volatile void *se_va, uint32_t max_us) {
    for (uint32_t t = 0; t < max_us; t += 10) {
        uint32_t st = mmio_read32(se_va, GENI_M_IRQ_STATUS);
        if (st & GENI_M_CMD_DONE_EN) {
            mmio_write32(se_va, GENI_M_IRQ_CLEAR, st);
            return STATUS_SUCCESS;
        }
        KeStallExecutionProcessor(10);
    }
    return STATUS_IO_TIMEOUT;
}

static inline NTSTATUS geni_i2c_write(volatile void *se_va, uint8_t addr7, const uint8_t *buf, uint32_t len) {
    if (!se_va || !buf || len == 0 || len > 64) return STATUS_INVALID_PARAMETER;
    mmio_write32(se_va, GENI_M_IRQ_CLEAR, 0xFFFFFFFFU);
    mmio_write32(se_va, SE_I2C_TX_TRANS_LEN, len);
    mmio_write32(se_va, GENI_M_CMD0, I2C_WRITE_OPCODE | ((uint32_t)(addr7 & 0x7FU) << I2C_SLV_ADDR_SHFT));
    for (uint32_t i = 0; i < len; i += 4) {
        uint32_t w = 0;
        for (uint32_t b = 0; b < 4 && (i + b) < len; b++) w |= ((uint32_t)buf[i + b]) << (8 * b);
        mmio_write32(se_va, GENI_TX_FIFOn, w);
    }
    return geni_wait_m_done(se_va, 20000);
}

static inline NTSTATUS geni_i2c_read(volatile void *se_va, uint8_t addr7, uint8_t *buf, uint32_t len) {
    if (!se_va || !buf || len == 0 || len > 64) return STATUS_INVALID_PARAMETER;
    mmio_write32(se_va, GENI_M_IRQ_CLEAR, 0xFFFFFFFFU);
    mmio_write32(se_va, SE_I2C_RX_TRANS_LEN, len);
    mmio_write32(se_va, GENI_M_CMD0, I2C_READ_OPCODE | ((uint32_t)(addr7 & 0x7FU) << I2C_SLV_ADDR_SHFT));
    NTSTATUS st = geni_wait_m_done(se_va, 20000);
    if (!NT_SUCCESS(st)) return st;
    for (uint32_t i = 0; i < len; i += 4) {
        uint32_t w = mmio_read32(se_va, GENI_RX_FIFOn);
        for (uint32_t b = 0; b < 4 && (i + b) < len; b++) buf[i + b] = (uint8_t)((w >> (8 * b)) & 0xFFU);
    }
    return STATUS_SUCCESS;
}

static inline NTSTATUS geni_spi_xfer(volatile void *se_va, const uint8_t *tx, uint8_t *rx, uint32_t len) {
    if (!se_va || len == 0 || len > 256) return STATUS_INVALID_PARAMETER;
    mmio_write32(se_va, GENI_M_IRQ_CLEAR, 0xFFFFFFFFU);
    if (tx) mmio_write32(se_va, SE_SPI_TX_TRANS_LEN, len);
    if (rx) mmio_write32(se_va, SE_SPI_RX_TRANS_LEN, len);
    uint32_t op = (tx && rx) ? SPI_TX_RX : (tx ? SPI_TX_ONLY : SPI_RX_ONLY);
    mmio_write32(se_va, GENI_M_CMD0, op);
    if (tx) {
        for (uint32_t i = 0; i < len; i += 4) {
            uint32_t w = 0;
            for (uint32_t b = 0; b < 4 && (i + b) < len; b++) w |= ((uint32_t)tx[i + b]) << (8 * b);
            mmio_write32(se_va, GENI_TX_FIFOn, w);
        }
    }
    NTSTATUS st = geni_wait_m_done(se_va, 25000);
    if (!NT_SUCCESS(st)) return st;
    if (rx) {
        for (uint32_t i = 0; i < len; i += 4) {
            uint32_t w = mmio_read32(se_va, GENI_RX_FIFOn);
            for (uint32_t b = 0; b < 4 && (i + b) < len; b++) rx[i + b] = (uint8_t)((w >> (8 * b)) & 0xFFU);
        }
    }
    return STATUS_SUCCESS;
}
