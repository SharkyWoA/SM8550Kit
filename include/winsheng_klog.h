#pragma once
/*
 * winsheng_klog.h - Bounded write-through kernel logger for WinSheng ARM64 drivers.
 * Uses only freestanding ntoskrnl ZwCreateFile/ZwWriteFile/ZwClose at PASSIVE_LEVEL.
 * Zero dynamic allocation, zero stack bloat (<256B stack frame).
 */
#include "win_nt_min.h"

#define WINSHENG_KLOG_CAP 16384U

typedef struct _WINSHENG_KLOG {
    char     buf[WINSHENG_KLOG_CAP];
    uint32_t len;
} WINSHENG_KLOG;

static inline void klog_reset(WINSHENG_KLOG *l) {
    l->len = 0;
}

static inline void klog_char(WINSHENG_KLOG *l, char c) {
    if (l->len + 1U < WINSHENG_KLOG_CAP) l->buf[l->len++] = c;
}

static inline void klog_str(WINSHENG_KLOG *l, const char *s) {
    if (!s) return;
    while (*s) klog_char(l, *s++);
}

static inline void klog_hex32(WINSHENG_KLOG *l, uint32_t v) {
    static const char hx[] = "0123456789ABCDEF";
    klog_str(l, "0x");
    for (int i = 28; i >= 0; i -= 4) klog_char(l, hx[(v >> i) & 0xFU]);
}

static inline void klog_hex8(WINSHENG_KLOG *l, uint8_t v) {
    static const char hx[] = "0123456789ABCDEF";
    klog_char(l, hx[(v >> 4) & 0xFU]);
    klog_char(l, hx[v & 0xFU]);
}

static inline void klog_u32(WINSHENG_KLOG *l, uint32_t v) {
    char tmp[16];
    int n = 0;
    if (v == 0U) { klog_char(l, '0'); return; }
    while (v > 0U && n < 15) { tmp[n++] = (char)('0' + (v % 10U)); v /= 10U; }
    while (n > 0) klog_char(l, tmp[--n]);
}

static inline void klog_i32(WINSHENG_KLOG *l, int32_t v) {
    if (v < 0) {
        klog_char(l, '-');
        klog_u32(l, (uint32_t)(-(int64_t)v));
    } else {
        klog_u32(l, (uint32_t)v);
    }
}

static inline void klog_nl(WINSHENG_KLOG *l) {
    klog_char(l, '\r');
    klog_char(l, '\n');
}

static inline void klog_flush(WINSHENG_KLOG *l, const WCHAR *nt_path) {
    if (!l || !nt_path || l->len == 0U) return;
    UNICODE_STRING us;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    HANDLE hFile = NULL;
    LARGE_INTEGER off;
    RtlInitUnicodeString(&us, nt_path);
    InitializeObjectAttributes(&oa, &us, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&hFile, FILE_WRITE_DATA | SYNCHRONIZE, &oa, &iosb, NULL,
                                 FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 FILE_OVERWRITE_IF,
                                 FILE_WRITE_THROUGH | FILE_SYNCHRONOUS_IO_NONALERT,
                                 NULL, 0))) {
        return;
    }
    off.QuadPart = 0;
    (void)ZwWriteFile(hFile, NULL, NULL, NULL, &iosb, l->buf, l->len, &off, NULL);
    (void)ZwClose(hFile);
}
