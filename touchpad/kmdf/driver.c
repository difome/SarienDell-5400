/* Sarien ELAN0000 test driver. */
#include "../../firmware/acpi.h"
#define RESHUB_USE_HELPER_ROUTINES
#include <reshub.h>
#include <spb.h>
#include <vhf.h>
#include "../reports.h"
#include "../init.h"

typedef struct {
    WDFIOTARGET bus;
    VHFHANDLE hid;
    volatile LONG running;
    ElanInfo info;
    UCHAR tx[4],rx[158];
    NTSTATUS ioError;
    ULONG reg, expected, actual, response;
    NTSTATUS probeStatus,wakeStatus,mouseStatus;
    BOOLEAN attemptedMouse;
    Firmware fw;
    Reports reports;
    UCHAR negotiation;
    KSPIN_LOCK lock;
} PAD;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(PAD, Pad)
DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD AddPad;
EVT_WDF_DEVICE_PREPARE_HARDWARE Prepare;
EVT_WDF_DEVICE_RELEASE_HARDWARE Release;
EVT_WDF_DEVICE_D0_ENTRY Enter;
EVT_WDF_DEVICE_D0_EXIT_PRE_INTERRUPTS_DISABLED Cancel;
EVT_WDF_DEVICE_D0_EXIT ExitPad;
EVT_WDF_INTERRUPT_ISR Interrupt;

NTSTATUS DriverEntry(PDRIVER_OBJECT driver, PUNICODE_STRING path)
{
    WDF_DRIVER_CONFIG cfg;
    WDF_DRIVER_CONFIG_INIT(&cfg, AddPad);
    return WdfDriverCreate(driver,path,WDF_NO_OBJECT_ATTRIBUTES,&cfg,WDF_NO_HANDLE);
}

NTSTATUS AddPad(WDFDRIVER driver, PWDFDEVICE_INIT init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS cb;
    WDF_OBJECT_ATTRIBUTES attr;
    WDFDEVICE dev;
    UNREFERENCED_PARAMETER(driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&cb);
    cb.EvtDevicePrepareHardware=Prepare;
    cb.EvtDeviceReleaseHardware=Release;
    cb.EvtDeviceD0Entry=Enter;
    cb.EvtDeviceD0ExitPreInterruptsDisabled=Cancel;
    cb.EvtDeviceD0Exit=ExitPad;
    WdfDeviceInitSetPnpPowerEventCallbacks(init,&cb);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr,PAD);
    return WdfDeviceCreate(&init,&attr,&dev);
}

NTSTATUS Prepare(WDFDEVICE dev, WDFCMRESLIST raw, WDFCMRESLIST translated)
{
    PAD *p=Pad(dev);
    KeInitializeSpinLock(&p->lock);
    PCM_PARTIAL_RESOURCE_DESCRIPTOR conn=NULL, irq=NULL, line=NULL;
    ULONG count=WdfCmResourceListGetCount(translated);
    if (WdfCmResourceListGetCount(raw)!=count) return STATUS_DEVICE_CONFIGURATION_ERROR;
    for (ULONG i=0;i<count;i++) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR r=WdfCmResourceListGetDescriptor(translated,i);
        if (!r) return STATUS_DEVICE_CONFIGURATION_ERROR;
        if (r->Type==CmResourceTypeConnection &&
            r->u.Connection.Class==CM_RESOURCE_CONNECTION_CLASS_SERIAL &&
            r->u.Connection.Type==CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C) {
            if (conn) return STATUS_DEVICE_CONFIGURATION_ERROR;
            conn=r;
        }
        if (r->Type==CmResourceTypeInterrupt) {
            if (irq || r->ShareDisposition==CmResourceShareShared)
                return STATUS_DEVICE_CONFIGURATION_ERROR;
            irq=r;
            line=WdfCmResourceListGetDescriptor(raw,i);
        }
    }
    if (!conn || !irq || !line || line->Type!=CmResourceTypeInterrupt)
        return STATUS_DEVICE_CONFIGURATION_ERROR;

    WDF_INTERRUPT_CONFIG ic;
    WDFINTERRUPT interrupt;
    WDF_INTERRUPT_CONFIG_INIT(&ic,Interrupt,NULL);
    ic.PassiveHandling=TRUE;
    ic.InterruptRaw=line;
    ic.InterruptTranslated=irq;
    NTSTATUS st=WdfInterruptCreate(dev,&ic,WDF_NO_OBJECT_ATTRIBUTES,&interrupt);
    if (!NT_SUCCESS(st)) return st;

    DECLARE_UNICODE_STRING_SIZE(name,RESOURCE_HUB_PATH_SIZE);
    st=RESOURCE_HUB_CREATE_PATH_FROM_ID(&name,conn->u.Connection.IdLowPart,
                                       conn->u.Connection.IdHighPart);
    if (!NT_SUCCESS(st)) return st;
    WDF_IO_TARGET_OPEN_PARAMS op;
    WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME(&op,&name,GENERIC_READ|GENERIC_WRITE);
    st=WdfIoTargetCreate(dev,WDF_NO_OBJECT_ATTRIBUTES,&p->bus);
    if (!NT_SUCCESS(st)) return st;
    st=WdfIoTargetOpen(p->bus,&op);
    if (!NT_SUCCESS(st)) {
        WdfObjectDelete(p->bus);
        p->bus=NULL;
    }
    return st;
}

/* Log only control register diagnostics, never input frames. KMDF masks
   D0 callback errors as STATUS_DEVICE_POWER_FAILURE in device manager. */
static NTSTATUS InitFailure(WDFDEVICE dev, ULONG phase, NTSTATUS st)
{
    PAD *p=Pad(dev);
    PIO_ERROR_LOG_PACKET e=IoAllocateErrorLogEntry(WdfDeviceWdmGetDeviceObject(dev),
        (UCHAR)(sizeof(IO_ERROR_LOG_PACKET)+9*sizeof(ULONG)));
    if (e) {
        e->ErrorCode=IO_ERR_DRIVER_ERROR;
        e->FinalStatus=st;
        e->UniqueErrorValue=phase;
        e->DumpDataSize=9*sizeof(ULONG);
        e->DumpData[0]=0x53415249;
        e->DumpData[1]=phase;
        e->DumpData[2]=p->reg;
        e->DumpData[3]=p->expected;
        e->DumpData[4]=p->actual;
        e->DumpData[5]=p->response;
        e->DumpData[6]=(ULONG)p->probeStatus;
        e->DumpData[7]=(ULONG)p->wakeStatus;
        e->DumpData[8]=(ULONG)p->mouseStatus;
        IoWriteErrorLogEntry(e);
    }
    return st;
}

static void ResetDelay(void *context)
{
    LARGE_INTEGER delay;
    UNREFERENCED_PARAMETER(context);
    delay.QuadPart=WDF_REL_TIMEOUT_IN_MS(100);
    KeDelayExecutionThread(KernelMode,FALSE,&delay);
}

static void BeforeRetry(void *context,unsigned ms)
{
    PAD *p=context;
    LARGE_INTEGER delay;
    delay.QuadPart=WDF_REL_TIMEOUT_IN_MS(ms);
    KeDelayExecutionThread(KernelMode,FALSE,&delay);
    p->ioError=STATUS_DEVICE_PROTOCOL_ERROR;
}

/* Only initialization uses these nonpaged buffers, before IRQ enable. */
static int Transfer(void *context,const uint8_t *tx,unsigned nt,uint8_t *rx,unsigned nr)
{
    PAD *p=context;
    WDF_MEMORY_DESCRIPTOR mem;
    WDF_REQUEST_SEND_OPTIONS opt;
    ULONG_PTR done=0;
    NTSTATUS st;
    if (nt>sizeof p->tx || nr>sizeof p->rx || !(nt|nr)) return 0;
    p->reg=nt ? le_word(tx) : 0xffff;
    p->expected=nt+nr;
    if (nt) RtlCopyMemory(p->tx,tx,nt);
    WDF_REQUEST_SEND_OPTIONS_INIT(&opt,WDF_REQUEST_SEND_OPTION_TIMEOUT);
    WDF_REQUEST_SEND_OPTIONS_SET_TIMEOUT(&opt,WDF_REL_TIMEOUT_IN_MS(250));
    if (nt && nr) {
        SPB_TRANSFER_LIST_AND_ENTRIES(2) seq;
        SPB_TRANSFER_LIST_INIT(&seq.List,2);
        seq.List.Transfers[0]=SPB_TRANSFER_LIST_ENTRY_INIT_NON_PAGED(
            SpbTransferDirectionToDevice,0,p->tx,nt);
        seq.ExtraTransfers[0]=SPB_TRANSFER_LIST_ENTRY_INIT_NON_PAGED(
            SpbTransferDirectionFromDevice,0,p->rx,nr);
        WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&mem,&seq,sizeof seq);
        st=WdfIoTargetSendIoctlSynchronously(p->bus,NULL,IOCTL_SPB_EXECUTE_SEQUENCE,
                                            &mem,NULL,&opt,&done);
    } else if (nt) {
        WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&mem,p->tx,nt);
        st=WdfIoTargetSendWriteSynchronously(p->bus,NULL,&mem,NULL,&opt,&done);
    } else {
        WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&mem,p->rx,nr);
        st=WdfIoTargetSendReadSynchronously(p->bus,NULL,&mem,NULL,&opt,&done);
    }
    p->actual=(ULONG)done;
    p->response=(nr>=2 && done==nt+nr) ? le_word(p->rx) : 0;
    if (st!=STATUS_SUCCESS || done!=nt+nr) {
        p->ioError=NT_SUCCESS(st) ? STATUS_DEVICE_DATA_ERROR : st;
        return 0;
    }
    if (nr) RtlCopyMemory(rx,p->rx,nr);
    return 1;
}

static USHORT Tick(void)
{
    return (USHORT)(KeQueryInterruptTime()/1000);
}

static int Submit(void *context,uint8_t *data,unsigned length)
{
    PAD *p=context;
    HID_XFER_PACKET packet={data,length,data[0]};
    /* Default VHF buffering copies data before returning. */
    return NT_SUCCESS(VhfReadReportSubmit(p->hid,&packet));
}

EVT_VHF_ASYNC_OPERATION GetFeature;
EVT_VHF_ASYNC_OPERATION SetFeature;

VOID GetFeature(PVOID context,VHFOPERATIONHANDLE op,PVOID scratch,PHID_XFER_PACKET packet)
{
    PAD *p=context;
    KIRQL irql;
    UNREFERENCED_PARAMETER(scratch);
    KeAcquireSpinLock(&p->lock,&irql);
    int ok;
    if (packet->reportId==7 && packet->reportBufferLen>=2 && packet->reportBuffer) {
        packet->reportBuffer[0]=7;
        packet->reportBuffer[1]=p->negotiation;
        ok=1;
    } else {
        if (packet->reportId==2) p->negotiation|=1;
        if (packet->reportId==3) p->negotiation|=2;
        ok=get_feature(&p->reports,packet->reportId,packet->reportBuffer,
                       packet->reportBufferLen);
    }
    KeReleaseSpinLock(&p->lock,irql);
    VhfAsyncOperationComplete(op,ok ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER);
}

VOID SetFeature(PVOID context,VHFOPERATIONHANDLE op,PVOID scratch,PHID_XFER_PACKET packet)
{
    PAD *p=context;
    KIRQL irql;
    UNREFERENCED_PARAMETER(scratch);
    KeAcquireSpinLock(&p->lock,&irql);
    int ok=set_feature(&p->reports,packet->reportId,packet->reportBuffer,
                       packet->reportBufferLen,Tick(),Submit,p);
    if (packet->reportId==4) p->negotiation|=4;
    if (packet->reportId==5) p->negotiation|=8;
    if (!ok) p->negotiation|=16;
    if (p->reports.mode==3) p->negotiation|=32;
    KeReleaseSpinLock(&p->lock,irql);
    VhfAsyncOperationComplete(op,ok ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER);
}

static NTSTATUS StartHid(WDFDEVICE dev,PAD *p)
{
    VHF_CONFIG cfg;
    VHFHANDLE handle;
    RtlZeroMemory(&p->reports,sizeof p->reports);
    p->reports.switches=3;
    VHF_CONFIG_INIT(&cfg,WdfDeviceWdmGetDeviceObject(dev),
                    (USHORT)sizeof descriptor,(PUCHAR)descriptor);
    cfg.VhfClientContext=p;
    cfg.VendorID=0x04f3;
    cfg.ProductID=SAR_PRODUCT;
    cfg.VersionNumber=1;
    cfg.EvtVhfAsyncOperationGetFeature=GetFeature;
    cfg.EvtVhfAsyncOperationSetFeature=SetFeature;
    NTSTATUS st=VhfCreate(&cfg,&handle);
    if (!NT_SUCCESS(st)) return InitFailure(dev,3,st);
    p->hid=handle;
    st=VhfStart(handle);
    if (!NT_SUCCESS(st)) {
        VhfDelete(handle,TRUE);
        p->hid=NULL;
        return InitFailure(dev,4,st);
    }
    return st;
}

/* Google_Sarien.12200.222.0 EC0._REG calls W(PS2M, Zero).
   Restrict this fallback to one attempt for a nonresponding ELAN PDO.
   The EC command is fixed and unavailable through any user IOCTL. */
static NTSTATUS DisableMouseEmulation(WDFDEVICE dev,Firmware *f)
{
    NTSTATUS st=Connect(dev,f);
    if (!NT_SUCCESS(st)) return st;
    static const ULONG ps2m[]={0x20,0xff,1};
    ULONG storage[13]={0},reply=MAXULONG;
    PACPI_EVAL_INPUT_BUFFER_COMPLEX_V1 in=(PVOID)storage;
    C_ASSERT(sizeof(ACPI_METHOD_ARGUMENT_V1)==8);
    C_ASSERT(FIELD_OFFSET(ACPI_EVAL_INPUT_BUFFER_COMPLEX_V1,Argument)==16);
    in->Signature=ACPI_EVAL_INPUT_BUFFER_COMPLEX_SIGNATURE_V1;
    RtlCopyMemory(in->MethodName,"W___",4);
    in->ArgumentCount=2;
    PACPI_METHOD_ARGUMENT_V1 pkg=in->Argument;
    pkg->Type=ACPI_METHOD_ARGUMENT_PACKAGE_EX;
    pkg->DataLength=24;
    PACPI_METHOD_ARGUMENT_V1 a=(PVOID)pkg->Data;
    for (unsigned i=0;i<RTL_NUMBER_OF(ps2m);i++) {
        a[i].Type=ACPI_METHOD_ARGUMENT_INTEGER;
        a[i].DataLength=4;
        a[i].Argument=ps2m[i];
    }
    PACPI_METHOD_ARGUMENT_V1 mode=a+3;
    mode->Type=ACPI_METHOD_ARGUMENT_INTEGER;
    mode->DataLength=4;
    mode->Argument=0;
    in->Size=36;
    st=Call(f,IOCTL_ACPI_EVAL_METHOD_V1,in,sizeof storage,&reply,1);
    Disconnect(f);
    if (!NT_SUCCESS(st)) return st;
    return reply==0 ? STATUS_SUCCESS : STATUS_DEVICE_PROTOCOL_ERROR;
}

NTSTATUS Enter(WDFDEVICE dev,WDF_POWER_DEVICE_STATE previous)
{
    PAD *p=Pad(dev);
    UNREFERENCED_PARAMETER(previous);
    InterlockedExchange(&p->running,0);
    if (WdfIoTargetGetState(p->bus)!=WdfIoTargetStarted) {
        NTSTATUS st=WdfIoTargetStart(p->bus);
        if (!NT_SUCCESS(st)) return InitFailure(dev,1,st);
    }
    /* elan_probe reads a single byte before reset. Discard its contents.
       If the address did not respond, try the normal wake command once. */
    UCHAR discard=0;
    p->ioError=STATUS_DEVICE_PROTOCOL_ERROR;
    p->wakeStatus=STATUS_NOT_SUPPORTED;
    p->probeStatus=Transfer(p,NULL,0,&discard,1) ? STATUS_SUCCESS : p->ioError;
    if (!NT_SUCCESS(p->probeStatus)) {
        p->wakeStatus=command(p,Transfer,5,0x0800) ? STATUS_SUCCESS : p->ioError;
        if (!p->attemptedMouse && p->probeStatus==STATUS_DEVICE_DATA_ERROR &&
            p->wakeStatus==STATUS_DEVICE_DATA_ERROR && p->actual==0) {
            p->attemptedMouse=TRUE;
            p->mouseStatus=DisableMouseEmulation(dev,&p->fw);
        }
        BeforeRetry(p,200);
    }
    p->ioError=STATUS_DEVICE_PROTOCOL_ERROR;
    if (!initialize_elan(p,Transfer,ResetDelay,&p->info,BeforeRetry))
        return InitFailure(dev,2,p->ioError);
    KIRQL irql;
    KeAcquireSpinLock(&p->lock,&irql);
    p->negotiation &= 0x3f;
    KeReleaseSpinLock(&p->lock,irql);
    if (!p->hid) {
        NTSTATUS st=StartHid(dev,p);
        if (!NT_SUCCESS(st)) return st;
    }
    InterlockedExchange(&p->running,1);
    return STATUS_SUCCESS;
}

/* Exclusive passive ISR serializes state. One raw SPB read per edge. */
BOOLEAN Interrupt(WDFINTERRUPT interrupt, ULONG message)
{
    PAD *p=Pad(WdfInterruptGetDevice(interrupt));
    UCHAR bytes[39];
    ULONG_PTR got=0;
    WDF_MEMORY_DESCRIPTOR buf;
    WDF_REQUEST_SEND_OPTIONS options;
    Frame next;
    UNREFERENCED_PARAMETER(message);
    if (!InterlockedCompareExchange(&p->running,0,0)) return FALSE;
    KIRQL irql;
    KeAcquireSpinLock(&p->lock,&irql);
    p->negotiation |= 0x40;
    KeReleaseSpinLock(&p->lock,irql);
    if (p->info.length!=34 && p->info.length!=39) return FALSE;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&buf,bytes,p->info.length);
    WDF_REQUEST_SEND_OPTIONS_INIT(&options,WDF_REQUEST_SEND_OPTION_TIMEOUT);
    WDF_REQUEST_SEND_OPTIONS_SET_TIMEOUT(&options,WDF_REL_TIMEOUT_IN_MS(50));
    NTSTATUS st=WdfIoTargetSendReadSynchronously(p->bus,NULL,&buf,NULL,&options,&got);
    if (st==STATUS_SUCCESS && got==p->info.length) {
        KeAcquireSpinLock(&p->lock,&irql);
        if (InterlockedCompareExchange(&p->running,0,0) &&
            decode(bytes,got,p->info.offset,&p->reports.last,&next)) {
            p->negotiation |= 0x80;
            (void)input_frame(&p->reports,&next,Tick(),Submit,p);
        }
        KeReleaseSpinLock(&p->lock,irql);
    }
    return TRUE;
}

NTSTATUS Cancel(WDFDEVICE dev,WDF_POWER_DEVICE_STATE target)
{
    PAD *p=Pad(dev);
    UNREFERENCED_PARAMETER(target);
    InterlockedExchange(&p->running,0);
    WdfIoTargetPurge(p->bus,WdfIoTargetPurgeIoAndWait);
    return STATUS_SUCCESS;
}

NTSTATUS ExitPad(WDFDEVICE dev,WDF_POWER_DEVICE_STATE target)
{
    PAD *p=Pad(dev);
    Frame up={0};
    UNREFERENCED_PARAMETER(target);
    KIRQL irql;
    KeAcquireSpinLock(&p->lock,&irql);
    p->reports.waitUp=0;
    int ok=input_frame(&p->reports,&up,Tick(),Submit,p);
    KeReleaseSpinLock(&p->lock,irql);
    return ok ? STATUS_SUCCESS : STATUS_DEVICE_DATA_ERROR;
}

NTSTATUS Release(WDFDEVICE dev,WDFCMRESLIST resources)
{
    PAD *p=Pad(dev);
    UNREFERENCED_PARAMETER(resources);
    InterlockedExchange(&p->running,0);
    if (p->bus) {
        WdfIoTargetPurge(p->bus,WdfIoTargetPurgeIoAndWait);
        WdfIoTargetClose(p->bus);
        WdfObjectDelete(p->bus);
        p->bus=NULL;
    }
    if (p->hid) {
        VhfDelete(p->hid,TRUE);
        p->hid=NULL;
    }
    RtlZeroMemory(&p->reports,sizeof p->reports);
    return STATUS_SUCCESS;
}
