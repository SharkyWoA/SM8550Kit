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
typedef struct _KDPC KDPC, *PKDPC;
typedef BOOLEAN (*PKSERVICE_ROUTINE)(PKINTERRUPT Interrupt, PVOID ServiceContext);
typedef VOID    (*PKDEFERRED_ROUTINE)(PKDPC Dpc, PVOID DeferredContext, PVOID SystemArgument1, PVOID SystemArgument2);
typedef VOID    (*PIO_WORKITEM_ROUTINE)(PDEVICE_OBJECT DeviceObject, PVOID Context);

struct _KDPC {
    ULONG TargetInfoAsUlong;
    ULONG Pad0;
    LIST_ENTRY DpcListEntry;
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
DLLIMPORT PIO_WORKITEM NTAPI IoAllocateWorkItem(PDEVICE_OBJECT DeviceObject);
DLLIMPORT VOID         NTAPI IoFreeWorkItem(PIO_WORKITEM IoWorkItem);
DLLIMPORT VOID         NTAPI IoQueueWorkItem(PIO_WORKITEM IoWorkItem, PIO_WORKITEM_ROUTINE WorkerRoutine, ULONG QueueType, PVOID Context);

static inline VOID IoMarkIrpPending(PIRP Irp) {
    IoGetCurrentIrpStackLocation(Irp)->Control |= 0x01; /* SL_PENDING_RETURNED */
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
