#include "../include/win_nt_min.h"
#include "../include/sm8550_mmio.h"
#include "../include/sm8550_tlmm.h"
#include "../include/sm8550_geni.h"

static VOID SmokeUnload(PDRIVER_OBJECT DriverObject) {
    (void)DriverObject;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    (void)RegistryPath;
    DriverObject->DriverUnload = SmokeUnload;
    return STATUS_SUCCESS;
}
