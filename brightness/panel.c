#include <ntddk.h>
#include <wdf.h>
#include <initguid.h>
#include <dispmprt.h>
#include "levels.h"

typedef struct {
    WDFWAITLOCK lock;
    DXGK_BRIGHTNESS_INTERFACE intel;
    BOOLEAN ready;
} Panel;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(Panel,GetPanel)

#include <ntstrsafe.h>
static REGHANDLE trace;
static const GUID traceProvider={0x6cb74f98,0xc129,0x4c47,{0xaa,0x6e,0x55,0x91,0x44,0x45,0x12,0xdd}};
static void Log(PCWSTR name, ULONG a, ULONG b, ULONG c)
{
    WCHAR msg[96];
    if (trace && KeGetCurrentIrql()<=APC_LEVEL &&
        NT_SUCCESS(RtlStringCchPrintfW(msg,96,L"%ws %08lx %08lx %08lx",name,a,b,c)))
        EtwWriteString(trace,4,1,NULL,msg);
}
static EVT_WDF_OBJECT_CONTEXT_CLEANUP Cleanup;
static void Cleanup(WDFOBJECT obj)
{
    UNREFERENCED_PARAMETER(obj);
    if (trace) EtwUnregister(trace);
}
DRIVER_INITIALIZE DriverEntry;
static EVT_WDF_DRIVER_DEVICE_ADD Add;
static EVT_WDF_DEVICE_D0_ENTRY Enter;
static EVT_WDF_DEVICE_D0_EXIT Exit;

/* Keep monitor startup independent of brightness availability. */
static NTSTATUS Enter(WDFDEVICE device,WDF_POWER_DEVICE_STATE previous)
{
    UNREFERENCED_PARAMETER(previous);
    Panel *p=GetPanel(device);
    DXGK_BRIGHTNESS_INTERFACE b={0};
    NTSTATUS s=WdfFdoQueryForInterface(device,&GUID_DEVINTERFACE_BRIGHTNESS,
        (PINTERFACE)&b,sizeof(b),1,NULL);
    if (s!=STATUS_SUCCESS) return STATUS_SUCCESS;
    if (b.Size!=sizeof(b) || b.Version!=1 || !b.GetBrightness ||
        !b.SetBrightness || !b.InterfaceDereference) {
        if (b.InterfaceDereference) b.InterfaceDereference(b.Context);
        return STATUS_SUCCESS;
    }
    WdfWaitLockAcquire(p->lock,NULL);
    p->intel=b;
    p->ready=TRUE;
    WdfWaitLockRelease(p->lock);
    return STATUS_SUCCESS;
}

static NTSTATUS Exit(WDFDEVICE device,WDF_POWER_DEVICE_STATE next)
{
    UNREFERENCED_PARAMETER(next);
    Panel *p=GetPanel(device);
    WdfWaitLockAcquire(p->lock,NULL);
    DXGK_BRIGHTNESS_INTERFACE b=p->intel;
    p->ready=FALSE;
    RtlZeroMemory(&p->intel,sizeof(p->intel));
    WdfWaitLockRelease(p->lock);
    if (b.InterfaceDereference) b.InterfaceDereference(b.Context);
    return STATUS_SUCCESS;
}

static NTSTATUS Output(PIRP irp,ULONG capacity,const UCHAR *data,UCHAR count)
{
    ULONG bytes=FIELD_OFFSET(ACPI_EVAL_OUTPUT_BUFFER,Argument)+count*sizeof(ACPI_METHOD_ARGUMENT);
    if (capacity<bytes) return STATUS_BUFFER_TOO_SMALL;
    PACPI_EVAL_OUTPUT_BUFFER out=irp->AssociatedIrp.SystemBuffer;
    RtlZeroMemory(out,bytes);
    out->Signature=ACPI_EVAL_OUTPUT_BUFFER_SIGNATURE;
    out->Length=bytes;
    out->Count=count;
    for (ULONG i=0;i<count;i++) {
        out->Argument[i].Type=ACPI_METHOD_ARGUMENT_INTEGER;
        out->Argument[i].DataLength=sizeof(ULONG);
        out->Argument[i].Argument=data[i];
    }
    irp->IoStatus.Information=bytes;
    return STATUS_SUCCESS;
}

static NTSTATUS Handle(Panel *p,PIRP irp,ULONG method,ULONG size,ULONG capacity)
{
    PACPI_EVAL_INPUT_BUFFER in=irp->AssociatedIrp.SystemBuffer;
    if (method=='LCB_') {
        UCHAR levels[103],count;
        if (in->Signature!=ACPI_EVAL_INPUT_BUFFER_SIGNATURE ||
            !CopyLevels(sizeof(levels),&count,levels)) return STATUS_INVALID_PARAMETER;
        return Output(irp,capacity,levels,count);
    }
    ULONG requested=0;
    if (method=='MCB_') {
        if (in->Signature==ACPI_EVAL_INPUT_BUFFER_SIMPLE_INTEGER_SIGNATURE &&
            size>=sizeof(ACPI_EVAL_INPUT_BUFFER_SIMPLE_INTEGER))
            requested=((PACPI_EVAL_INPUT_BUFFER_SIMPLE_INTEGER)in)->IntegerArgument;
        else if (in->Signature==ACPI_EVAL_INPUT_BUFFER_COMPLEX_SIGNATURE &&
                 size>=sizeof(ACPI_EVAL_INPUT_BUFFER_COMPLEX)) {
            PACPI_EVAL_INPUT_BUFFER_COMPLEX c=(PVOID)in;
            if (c->ArgumentCount!=1 || c->Argument[0].Type!=ACPI_METHOD_ARGUMENT_INTEGER ||
                c->Argument[0].DataLength!=sizeof(ULONG)) return STATUS_INVALID_PARAMETER;
            requested=c->Argument[0].Argument;
        } else return STATUS_INVALID_PARAMETER;
        if (requested>100) return STATUS_INVALID_PARAMETER;
    } else if (in->Signature!=ACPI_EVAL_INPUT_BUFFER_SIGNATURE) return STATUS_INVALID_PARAMETER;
    UCHAR current=0;
    WdfWaitLockAcquire(p->lock,NULL);
    NTSTATUS s=STATUS_DEVICE_NOT_READY;
    if (p->ready) {
        if (method=='MCB_') s=p->intel.SetBrightness(p->intel.Context,Nearest((UCHAR)requested));
        else s=p->intel.GetBrightness(p->intel.Context,&current);
    }
    WdfWaitLockRelease(p->lock);
    if (NT_SUCCESS(s) && method=='CQB_') {
        if (current>100) return STATUS_DATA_ERROR;
        return Output(irp,capacity,&current,1);
    }
    return s;
}

static EVT_WDFDEVICE_WDM_IRP_PREPROCESS Control;
static NTSTATUS Control(WDFDEVICE device,PIRP irp)
{
    PIO_STACK_LOCATION sp=IoGetCurrentIrpStackLocation(irp);
    ULONG code=sp->Parameters.DeviceIoControl.IoControlCode;
    ULONG size=sp->Parameters.DeviceIoControl.InputBufferLength;
    ULONG capacity=sp->Parameters.DeviceIoControl.OutputBufferLength;
    PACPI_EVAL_INPUT_BUFFER in=irp->AssociatedIrp.SystemBuffer;
    if (code==IOCTL_ACPI_EVAL_METHOD && irp->RequestorMode==KernelMode &&
        size>=sizeof(*in) && in && KeGetCurrentIrql()==PASSIVE_LEVEL) {
        ULONG method=in->MethodNameAsUlong;
        Log(L"Query",method,size,capacity);
        if (method=='LCB_' || method=='MCB_' || method=='CQB_') {
            irp->IoStatus.Information=0;
            NTSTATUS status=Handle(GetPanel(device),irp,method,size,capacity);
            Log(L"Complete",method,status,(ULONG)irp->IoStatus.Information);
            irp->IoStatus.Status=status;
            IoCompleteRequest(irp,IO_NO_INCREMENT);
            return status;
        }
    }
    IoSkipCurrentIrpStackLocation(irp);
    return WdfDeviceWdmDispatchPreprocessedIrp(device,irp);
}

static NTSTATUS Add(WDFDRIVER driver,PWDFDEVICE_INIT init)
{
    UNREFERENCED_PARAMETER(driver);
    WdfFdoInitSetFilter(init);
    NTSTATUS traceStatus=WdfDeviceInitAssignWdmIrpPreprocessCallback(init,Control,IRP_MJ_DEVICE_CONTROL,NULL,0);
    if (!NT_SUCCESS(traceStatus)) return traceStatus;
    traceStatus=WdfDeviceInitAssignWdmIrpPreprocessCallback(init,Control,IRP_MJ_INTERNAL_DEVICE_CONTROL,NULL,0);
    if (!NT_SUCCESS(traceStatus)) return traceStatus;
    WDF_PNPPOWER_EVENT_CALLBACKS callbacks;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&callbacks);
    callbacks.EvtDeviceD0Entry=Enter;
    callbacks.EvtDeviceD0Exit=Exit;
    WdfDeviceInitSetPnpPowerEventCallbacks(init,&callbacks);
    WDF_OBJECT_ATTRIBUTES attr;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr,Panel);
    WDFDEVICE device;
    NTSTATUS s=WdfDeviceCreate(&init,&attr,&device);
    if (!NT_SUCCESS(s)) return s;
    WDF_OBJECT_ATTRIBUTES_INIT(&attr);
    attr.ParentObject=device;
    s=WdfWaitLockCreate(&attr,&GetPanel(device)->lock);
    return s;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT driver,PUNICODE_STRING path)
{
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config,Add);
    WDF_OBJECT_ATTRIBUTES attr;
    WDF_OBJECT_ATTRIBUTES_INIT(&attr);
    attr.EvtCleanupCallback=Cleanup;
    NTSTATUS status=WdfDriverCreate(driver,path,&attr,&config,WDF_NO_HANDLE);
    if (NT_SUCCESS(status)) {
        EtwRegister(&traceProvider,NULL,NULL,&trace);
        Log(L"Loaded",0,0,0);
    }
    return status;
}
