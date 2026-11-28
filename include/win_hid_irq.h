#pragma once
/*
 * win_hid_irq.h - Windows ARM64 Interrupt (ISR/DPC/WorkItem) and HIDClass
 * Minidriver declarations for zero-polling, mainline-grade Clang/LLD drivers.
 */
#include "win_nt_min.h"

/* ---- Interrupts (IoConnectInterruptEx / KDPC / PIO_WORKITEM) ---- */
#define CONNECT_FULLY_SPECIFIED         1U
#define CONNECT_LINE_BASED              2U
#define CONNECT_MESSAGE_BASED           3U
#define DelayedWorkQueue                1U
#define CriticalWorkQueue               0U

typedef PVOID PKINTERRUPT;
typedef PVOID PIO_WORKITEM;
typedef struct { ULONG_PTR Count; } EX_RUNDOWN_REF;
typedef struct _KDPC KDPC, *PKDPC;
typedef BOOLEAN (*PKSERVICE_ROUTINE)(PKINTERRUPT Interrupt, PVOID ServiceContext);
typedef VOID    (*PKDEFERRED_ROUTINE)(PKDPC Dpc, PVOID DeferredContext, PVOID SystemArgument1, PVOID SystemArgument2);
typedef VOID    (*PIO_WORKITEM_ROUTINE)(PDEVICE_OBJECT DeviceObject, PVOID Context);

struct _KDPC {
    ULONG TargetInfoAsUlong;
    ULONG Pad0;
    PVOID DpcListNext;
    ULONG_PTR ProcessorHistory;
    PKDEFERRED_ROUTINE DeferredRoutine;
    PVOID DeferredContext;
    PVOID SystemArgument1;
    PVOID SystemArgument2;
    PVOID DpcData;
};

typedef struct _IO_CONNECT_INTERRUPT_PARAMETERS {
    ULONG Version;
    union {
        struct {
            PDEVICE_OBJECT PhysicalDeviceObject;
            PKINTERRUPT *InterruptObject;
            PKSERVICE_ROUTINE ServiceRoutine;
            PVOID ServiceContext;
            PKSPIN_LOCK SpinLock;
            KIRQL SynchronizeIrql;
            BOOLEAN FloatingSave;
            BOOLEAN ShareVector;
            ULONG Vector;
            KIRQL Irql;
            ULONG InterruptMode;
            KAFFINITY ProcessorEnableMask;
            USHORT Group;
        } FullySpecified;
        struct {
            PDEVICE_OBJECT PhysicalDeviceObject;
            PKINTERRUPT *InterruptObject;
            PKSERVICE_ROUTINE ServiceRoutine;
            PVOID ServiceContext;
            PKSPIN_LOCK SpinLock;
            KIRQL SynchronizeIrql;
            BOOLEAN FloatingSave;
        } LineBased;
    };
} IO_CONNECT_INTERRUPT_PARAMETERS, *PIO_CONNECT_INTERRUPT_PARAMETERS;

typedef struct _IO_DISCONNECT_INTERRUPT_PARAMETERS {
    ULONG Version;
    union {
        PVOID Generic;
        PKINTERRUPT InterruptObject;
    } ConnectionContext;
} IO_DISCONNECT_INTERRUPT_PARAMETERS, *PIO_DISCONNECT_INTERRUPT_PARAMETERS;

DLLIMPORT NTSTATUS     NTAPI IoConnectInterruptEx(PIO_CONNECT_INTERRUPT_PARAMETERS Parameters);
DLLIMPORT VOID         NTAPI IoDisconnectInterruptEx(PIO_DISCONNECT_INTERRUPT_PARAMETERS Parameters);
DLLIMPORT VOID         NTAPI KeInitializeDpc(PKDPC Dpc, PKDEFERRED_ROUTINE DeferredRoutine, PVOID DeferredContext);
DLLIMPORT BOOLEAN      NTAPI KeInsertQueueDpc(PKDPC Dpc, PVOID SystemArgument1, PVOID SystemArgument2);
DLLIMPORT BOOLEAN      NTAPI KeRemoveQueueDpc(PKDPC Dpc);
DLLIMPORT VOID         NTAPI KeFlushQueuedDpcs(VOID);
DLLIMPORT VOID         NTAPI ExInitializeRundownProtection(EX_RUNDOWN_REF *RunRef);
DLLIMPORT BOOLEAN      NTAPI ExAcquireRundownProtection(EX_RUNDOWN_REF *RunRef);
DLLIMPORT VOID         NTAPI ExReleaseRundownProtection(EX_RUNDOWN_REF *RunRef);
DLLIMPORT VOID         NTAPI ExWaitForRundownProtectionRelease(EX_RUNDOWN_REF *RunRef);
DLLIMPORT BOOLEAN      NTAPI IoForwardIrpSynchronously(PDEVICE_OBJECT DeviceObject, PIRP Irp);
DLLIMPORT VOID         NTAPI IoAcquireCancelSpinLock(PKIRQL Irql);
DLLIMPORT VOID         NTAPI IoReleaseCancelSpinLock(KIRQL Irql);
DLLIMPORT PIO_WORKITEM NTAPI IoAllocateWorkItem(PDEVICE_OBJECT DeviceObject);
DLLIMPORT VOID         NTAPI IoFreeWorkItem(PIO_WORKITEM IoWorkItem);
DLLIMPORT VOID         NTAPI IoQueueWorkItem(PIO_WORKITEM IoWorkItem, PIO_WORKITEM_ROUTINE WorkerRoutine, ULONG QueueType, PVOID Context);

static inline VOID IoMarkIrpPending(PIRP Irp) {
    IoGetCurrentIrpStackLocation(Irp)->Control |= 0x01; /* SL_PENDING_RETURNED */
}

#define HID_READ_QUEUE_CAP 4U

typedef struct {
    PIRP    Irps[HID_READ_QUEUE_CAP];
    ULONG   Count;
    BOOLEAN Active;
} HID_READ_SLOT;

static inline VOID hid_complete_irp(PIRP Irp, NTSTATUS Status, ULONG_PTR Information) {
    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Information;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
}

static inline VOID hid_cancel_read(PDEVICE_OBJECT Device, PIRP Irp) {
    (void)Device;
    HID_READ_SLOT *slot = (HID_READ_SLOT *)Irp->Tail.DriverContext[0];
    if (slot) {
        for (ULONG i = 0; i < slot->Count; ++i) {
            if (slot->Irps[i] == Irp) {
                for (ULONG j = i + 1; j < slot->Count; ++j)
                    slot->Irps[j - 1] = slot->Irps[j];
                slot->Count--;
                slot->Irps[slot->Count] = NULL;
                break;
            }
        }
    }
    IoReleaseCancelSpinLock(Irp->CancelIrql);
    hid_complete_irp(Irp, STATUS_CANCELLED, 0);
}

static inline NTSTATUS hid_queue_read(HID_READ_SLOT *slot, PIRP irp) {
    KIRQL irql;
    NTSTATUS status;
    IoAcquireCancelSpinLock(&irql);
    if (!slot->Active) {
        status = STATUS_DEVICE_NOT_READY;
    } else if (irp->Cancel) {
        status = STATUS_CANCELLED;
    } else if (slot->Count >= HID_READ_QUEUE_CAP) {
        status = STATUS_DEVICE_BUSY;
    } else {
        IoMarkIrpPending(irp);
        irp->Tail.DriverContext[0] = slot;
        irp->CancelRoutine = (PVOID)hid_cancel_read;
        slot->Irps[slot->Count++] = irp;
        status = STATUS_PENDING;
    }
    IoReleaseCancelSpinLock(irql);
    if (status != STATUS_PENDING)
        hid_complete_irp(irp, status, 0);
    return status;
}

static inline PIRP hid_take_read(HID_READ_SLOT *slot, BOOLEAN stop) {
    KIRQL irql;
    IoAcquireCancelSpinLock(&irql);
    if (stop)
        slot->Active = FALSE;
    PIRP irp = NULL;
    if (slot->Count > 0) {
        irp = slot->Irps[0];
        for (ULONG j = 1; j < slot->Count; ++j)
            slot->Irps[j - 1] = slot->Irps[j];
        slot->Count--;
        slot->Irps[slot->Count] = NULL;
        irp->CancelRoutine = NULL;
    }
    IoReleaseCancelSpinLock(irql);
    return irp;
}

static inline VOID hid_stop_reads(HID_READ_SLOT *slot, NTSTATUS status) {
    PIRP irp;
    while ((irp = hid_take_read(slot, TRUE)) != NULL)
        hid_complete_irp(irp, status, 0);
}

static inline VOID hid_enable_read(HID_READ_SLOT *slot) {
    KIRQL irql;
    IoAcquireCancelSpinLock(&irql);
    slot->Active = TRUE;
    IoReleaseCancelSpinLock(irql);
}

static inline uint16_t hid_scan_time_100us(void) {
    LARGE_INTEGER freq = {0};
    LARGE_INTEGER ctr = KeQueryPerformanceCounter(&freq);
    if (freq.QuadPart <= 0)
        return 0;
    uint64_t c = (uint64_t)ctr.QuadPart;
    uint64_t f = (uint64_t)freq.QuadPart;
    uint64_t sec = c / f;
    uint64_t rem = c % f;
    return (uint16_t)((sec * 10000ULL + (rem * 10000ULL) / f) & 0xFFFFU);
}

/* ---- Windows HIDClass Minidriver Interface ---- */
#define IOCTL_HID_GET_DEVICE_DESCRIPTOR     0x000B0003U
#define IOCTL_HID_GET_REPORT_DESCRIPTOR     0x000B0007U
#define IOCTL_HID_READ_REPORT               0x000B000BU
#define IOCTL_HID_WRITE_REPORT              0x000B000FU
#define IOCTL_HID_GET_STRING                0x000B0013U
#define IOCTL_HID_ACTIVATE_DEVICE           0x000B001FU
#define IOCTL_HID_DEACTIVATE_DEVICE         0x000B0023U
#define IOCTL_HID_GET_DEVICE_ATTRIBUTES     0x000B0027U
#define IOCTL_HID_SET_FEATURE               0x000B0191U
#define IOCTL_HID_GET_FEATURE               0x000B0192U

typedef struct _HID_XFER_PACKET {
    PUCHAR reportBuffer;
    ULONG reportBufferLen;
    UCHAR reportId;
} HID_XFER_PACKET;

#pragma pack(push, 1)
typedef struct _HID_DESCRIPTOR {
    UCHAR  bLength;
    UCHAR  bDescriptorType;
    USHORT bcdHID;
    UCHAR  bCountry;
    UCHAR  bNumDescriptors;
    struct {
        UCHAR  bReportType;
        USHORT wReportLength;
    } DescriptorList[1];
} HID_DESCRIPTOR, *PHID_DESCRIPTOR;

typedef struct _HID_DEVICE_ATTRIBUTES {
    ULONG  Size;
    USHORT VendorID;
    USHORT ProductID;
    USHORT VersionNumber;
    USHORT Reserved[11];
} HID_DEVICE_ATTRIBUTES, *PHID_DEVICE_ATTRIBUTES;
#pragma pack(pop)

typedef struct _HID_MINIDRIVER_REGISTRATION {
    ULONG          Revision;
    PDRIVER_OBJECT DriverObject;
    PUNICODE_STRING RegistryPath;
    ULONG          DeviceExtensionSize;
    BOOLEAN        DevicesArePolled;
    UCHAR          Reserved[3];
} HID_MINIDRIVER_REGISTRATION, *PHID_MINIDRIVER_REGISTRATION;

typedef struct _HID_DEVICE_EXTENSION {
    PDEVICE_OBJECT PhysicalDeviceObject;
    PDEVICE_OBJECT NextDeviceObject;
    PVOID          MiniDeviceExtension;
} HID_DEVICE_EXTENSION, *PHID_DEVICE_EXTENSION;

DLLIMPORT NTSTATUS NTAPI HidRegisterMinidriver(PHID_MINIDRIVER_REGISTRATION MinidriverRegistration);
