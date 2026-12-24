/* Sarien single-pack Battery Class 1.1 miniclass. All AML access is
   serialized at PASSIVE_LEVEL, outside class callbacks and locks. */
#include "acpi.h"
#include "sampling.h"
#include <batclass.h>
#include <wmistr.h>
#include <wmilib.h>

typedef struct {
    Firmware fw;
    PackCache cache;
    Word fields[BCCY+1];
    ULONG failed;
    NTSTATUS readError;
    WDFTIMER timer;
    WDFWAITLOCK gate;
    KSPIN_LOCK lock;
    PVOID port;
    WMILIB_CONTEXT wmi;
    BOOLEAN registered, armed;
    BATTERY_NOTIFY limits;
    volatile LONG running;
    ULONG generation, tag, failures;
    Sample sample;
} Pack;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(Pack,GetPack)
DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD AddPack;
EVT_WDF_DEVICE_SELF_MANAGED_IO_INIT Initialize;
EVT_WDF_DEVICE_SELF_MANAGED_IO_SUSPEND SuspendPoll;
EVT_WDF_DEVICE_SELF_MANAGED_IO_RESTART ResumePoll;
EVT_WDF_DEVICE_SELF_MANAGED_IO_CLEANUP Cleanup;
EVT_WDF_DEVICE_QUERY_STOP QueryStop;
EVT_WDF_TIMER Poll;
EVT_WDFDEVICE_WDM_IRP_PREPROCESS Preprocess;
BCLASS_QUERY_TAG_CALLBACK Tag;
BCLASS_QUERY_INFORMATION_CALLBACK Information;
BCLASS_QUERY_STATUS_CALLBACK Status;
BCLASS_SET_INFORMATION_CALLBACK SetInfo;
BCLASS_SET_STATUS_NOTIFY_CALLBACK Arm;
BCLASS_DISABLE_STATUS_NOTIFY_CALLBACK Disarm;
WMI_QUERY_REGINFO_CALLBACK Registration;
WMI_QUERY_DATABLOCK_CALLBACK WmiQuery;

static UNICODE_STRING registryPath;
static WCHAR pathStorage[512];

static int Fetch(void *context,enum Field field,Word *value)
{
    ULONG raw=0;
    Pack *p=context;
    NTSTATUS st=ReadField(&p->fw,field,&raw);
    if (st!=STATUS_SUCCESS) {
        if (field<=BCCY) {p->failed=(ULONG)field;p->readError=st;}
        return 0;
    }
    if (field<=BCCY) p->fields[field]=raw;
    *value=raw;
    return 1;
}

static int ReadPack(Pack *p,Sample *result)
{
    return sample_pack(&p->cache,KeQueryInterruptTime()/10000,Fetch,p,result);
}

/* Startup only. Never log the pack serial number or manufacture date. */
static NTSTATUS StartError(WDFDEVICE dev,ULONG phase,NTSTATUS st)
{
    Pack *p=GetPack(dev);
    ULONG bytes=sizeof(p->fields)+2*sizeof(ULONG);
    PIO_ERROR_LOG_PACKET e=IoAllocateErrorLogEntry(WdfDeviceWdmGetDeviceObject(dev),
        (UCHAR)(sizeof(IO_ERROR_LOG_PACKET)+bytes));
    if(e) {
        e->ErrorCode=IO_ERR_DRIVER_ERROR;
        e->FinalStatus=st;
        e->UniqueErrorValue=phase;
        e->DumpDataSize=(USHORT)bytes;
        e->DumpData[0]=phase;
        e->DumpData[1]=p->failed;
        RtlCopyMemory(e->DumpData+2,p->fields,sizeof p->fields);
        IoWriteErrorLogEntry(e);
    }
    return st;
}

/* Sarien DSDT BSEL={3,0xff,WR}, BAT0._UID=1. W and ECRW are
   serialized by firmware. BATM does not cover the subsequent sample.
   Only this exact selector is allowed and no values come from callers. */
static NTSTATUS FirstPackStatus(Pack *p)
{
    Firmware *f=&p->fw;
    ULONG present=0,second=1;
    NTSTATUS st=ReadField(f,BTEX,&present);
    if (!NT_SUCCESS(st)) return st;
    st=ReadField(f,P3B2,&second);
    if (!NT_SUCCESS(st)) return st;
    if (present!=1 || second!=0 || !needs_first_pack(p->fields))
        return STATUS_DEVICE_NOT_READY;
    static const ULONG bsel[]={3,0xff,1};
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
    for (unsigned i=0;i<RTL_NUMBER_OF(bsel);i++) {
        a[i].Type=ACPI_METHOD_ARGUMENT_INTEGER;
        a[i].DataLength=4;
        a[i].Argument=bsel[i];
    }
    PACPI_METHOD_ARGUMENT_V1 slot=a+3;
    slot->Type=ACPI_METHOD_ARGUMENT_INTEGER;
    slot->DataLength=4;
    slot->Argument=1;
    in->Size=36;
    st=Call(f,IOCTL_ACPI_EVAL_METHOD_V1,in,sizeof storage,&reply,1);
    if (!NT_SUCCESS(st)) return st;
    return reply==0 ? STATUS_SUCCESS : STATUS_DEVICE_PROTOCOL_ERROR;
}

#include "callbacks.h"

VOID Poll(WDFTIMER timer)
{
    Pack *p=GetPack((WDFDEVICE)WdfTimerGetParentObject(timer));
    if (!InterlockedCompareExchange(&p->running,0,0)) return;
    int ok=1;
    if (!idle_unchanged(&p->cache,KeQueryInterruptTime()/10000,Fetch,p)) {
        Sample next={0};
        ok=ReadPack(p,&next);
        if (Update(p,ok,&next) && p->port) (void)BatteryClassStatusNotify(p->port);
    }
    if (InterlockedCompareExchange(&p->running,0,0))
        WdfTimerStart(timer,WDF_REL_TIMEOUT_IN_MS(ok<0?10000:3000));
}

NTSTATUS SuspendPoll(WDFDEVICE device)
{
    Pack *p=GetPack(device);
    InterlockedExchange(&p->running,0);
    WdfTimerStop(p->timer,TRUE);
    p->cache.valid=0;
    Disconnect(&p->fw);
    return STATUS_SUCCESS;
}

NTSTATUS ResumePoll(WDFDEVICE device)
{
    Pack *p=GetPack(device);
    NTSTATUS st=Connect(device,&p->fw);
    if (!NT_SUCCESS(st)) return st;
    InterlockedExchange(&p->running,1);
    WdfTimerStart(p->timer,WDF_REL_TIMEOUT_IN_MS(50));
    return STATUS_SUCCESS;
}

NTSTATUS QueryStop(WDFDEVICE device)
{
    UNREFERENCED_PARAMETER(device);
    /* Battery Class stays bound until final removal. */
    return STATUS_UNSUCCESSFUL;
}

NTSTATUS Registration(PDEVICE_OBJECT obj,PULONG flags,PUNICODE_STRING instance,
                      PUNICODE_STRING *path,PUNICODE_STRING mof,PDEVICE_OBJECT *pdo)
{
    UNREFERENCED_PARAMETER(instance);
    UNREFERENCED_PARAMETER(mof);
    *flags=WMIREG_FLAG_INSTANCE_PDO;
    *path=&registryPath;
    *pdo=WdfDeviceWdmGetPhysicalDevice(WdfWdmDeviceGetWdfDeviceHandle(obj));
    return STATUS_SUCCESS;
}

NTSTATUS WmiQuery(PDEVICE_OBJECT obj,PIRP irp,ULONG guid,ULONG index,ULONG count,
                  PULONG lengths,ULONG size,PUCHAR buffer)
{
    Pack *p=GetPack(WdfWdmDeviceGetWdfDeviceHandle(obj));
    if (!lengths || index || count!=1)
        return WmiCompleteRequest(obj,irp,STATUS_INVALID_PARAMETER,0,IO_NO_INCREMENT);
    NTSTATUS st=BatteryClassQueryWmiDataBlock(p->port,obj,irp,guid,lengths,size,buffer);
    if (st==STATUS_WMI_GUID_NOT_FOUND)
        return WmiCompleteRequest(obj,irp,st,0,IO_NO_INCREMENT);
    return st;
}

NTSTATUS Preprocess(WDFDEVICE device,PIRP irp)
{
    Pack *p=GetPack(device);
    NTSTATUS st=STATUS_NOT_SUPPORTED;
    SYSCTL_IRP_DISPOSITION action=IrpForward;
    if (KeGetCurrentIrql()==PASSIVE_LEVEL && p->gate) {
        WdfWaitLockAcquire(p->gate,NULL);
        if (p->port) {
            if (IoGetCurrentIrpStackLocation(irp)->MajorFunction==IRP_MJ_DEVICE_CONTROL) {
                st=BatteryClassIoctl(p->port,irp);
                if (st!=STATUS_NOT_SUPPORTED) action=IrpProcessed;
            } else {
                st=BatteryClassSystemControl(p->port,&p->wmi,WdfDeviceWdmGetDeviceObject(device),irp,&action);
            }
        }
        WdfWaitLockRelease(p->gate);
    }
    if (action==IrpProcessed) return st;
    if (action==IrpNotCompleted) {IoCompleteRequest(irp,IO_NO_INCREMENT);return st;}
    IoSkipCurrentIrpStackLocation(irp);
    return WdfDeviceWdmDispatchPreprocessedIrp(device,irp);
}

VOID Cleanup(WDFDEVICE device)
{
    Pack *p=GetPack(device);
    (void)SuspendPoll(device);
    if (p->registered) {
        IoWMIRegistrationControl(WdfDeviceWdmGetDeviceObject(device),WMIREG_ACTION_DEREGISTER);
        p->registered=FALSE;
    }
    WdfWaitLockAcquire(p->gate,NULL);
    if (p->port) {
        (void)BatteryClassUnload(p->port);
        p->port=NULL;
    }
    WdfWaitLockRelease(p->gate);
}

NTSTATUS Initialize(WDFDEVICE device)
{
    Pack *p=GetPack(device);
    /* Do not expose a second battery on systems with a native battery. */
    static const GUID batteryId={0x72631e54,0x78a4,0x11d0,
        {0xbc,0xf7,0,0xaa,0,0xb7,0xb3,0x2a}};
    PWSTR paths=NULL;
    NTSTATUS check=IoGetDeviceInterfaces(&batteryId,NULL,0,&paths);
    if (!NT_SUCCESS(check)) return StartError(device,1,check);
    if (paths) {
        BOOLEAN conflict=*paths!=0;
        ExFreePool(paths);
        if (conflict) return StartError(device,2,STATUS_OBJECT_NAME_COLLISION);
    }
    NTSTATUS st;
    Sample initial={0};
    ULONGLONG start=KeQueryInterruptTime();
    for (unsigned attempt=0;;attempt++) {
        p->failed=MAXULONG;
        p->readError=STATUS_SUCCESS;
        RtlFillMemory(p->fields,sizeof p->fields,0xff);
        p->cache.valid=0;
        st=Connect(device,&p->fw);
        ULONG phase=3;
        if (NT_SUCCESS(st)) {
            int valid=ReadPack(p,&initial);
            if (!attempt && valid<0 && p->readError==STATUS_SUCCESS &&
                needs_first_pack(p->fields)) {
                NTSTATUS selectStatus=FirstPackStatus(p);
                if (!NT_SUCCESS(selectStatus)) StartError(device,7,selectStatus);
                /* Use only a new, fully validated sample for Windows. */
                p->cache.valid=0;
                p->failed=MAXULONG;
                p->readError=STATUS_SUCCESS;
                RtlFillMemory(p->fields,sizeof p->fields,0xff);
                valid=ReadPack(p,&initial);
            }
            if (valid==1) break;
            Disconnect(&p->fw);
            phase=valid==0 ? 4 : 5;
            st=p->readError==STATUS_SUCCESS ? STATUS_DEVICE_NOT_READY : p->readError;
        }
        if (attempt>=2 || KeQueryInterruptTime()-start>=10000000ULL ||
            (phase==3 && st!=STATUS_DEVICE_NOT_READY && st!=STATUS_NO_SUCH_DEVICE))
            return StartError(device,phase,st);
        LARGE_INTEGER delay;
        delay.QuadPart=WDF_REL_TIMEOUT_IN_MS(attempt ? 350 : 100);
        KeDelayExecutionThread(KernelMode,FALSE,&delay);
    }
    Update(p,1,&initial);
    p->wmi.QueryWmiRegInfo=Registration;
    p->wmi.QueryWmiDataBlock=WmiQuery;
    BATTERY_MINIPORT_INFO_V1_1 port={0};
    port.MajorVersion=BATTERY_CLASS_MAJOR_VERSION;
    port.MinorVersion=BATTERY_CLASS_MINOR_VERSION_1;
    port.Context=p;
    port.QueryTag=Tag;
    port.QueryInformation=Information;
    port.QueryStatus=Status;
    port.SetInformation=SetInfo;
    port.SetStatusNotify=Arm;
    port.DisableStatusNotify=Disarm;
    port.Pdo=WdfDeviceWdmGetPhysicalDevice(device);
    port.Fdo=WdfDeviceWdmGetDeviceObject(device);
    WdfWaitLockAcquire(p->gate,NULL);
    st=BatteryClassInitializeDevice((PBATTERY_MINIPORT_INFO)&port,&p->port);
    if (!NT_SUCCESS(st)) p->port=NULL;
    WdfWaitLockRelease(p->gate);
    if (!NT_SUCCESS(st)) {Disconnect(&p->fw);return StartError(device,6,st);}
    p->registered=NT_SUCCESS(IoWMIRegistrationControl(port.Fdo,WMIREG_ACTION_REGISTER));
    InterlockedExchange(&p->running,1);
    WdfTimerStart(p->timer,WDF_REL_TIMEOUT_IN_MS(3000));
    return STATUS_SUCCESS;
}

NTSTATUS AddPack(WDFDRIVER driver,PWDFDEVICE_INIT init)
{
    UNREFERENCED_PARAMETER(driver);
    WDF_PNPPOWER_EVENT_CALLBACKS cb;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&cb);
    cb.EvtDeviceSelfManagedIoInit=Initialize;
    cb.EvtDeviceSelfManagedIoSuspend=SuspendPoll;
    cb.EvtDeviceSelfManagedIoRestart=ResumePoll;
    cb.EvtDeviceSelfManagedIoCleanup=Cleanup;
    cb.EvtDeviceQueryStop=QueryStop;
    WdfDeviceInitSetPnpPowerEventCallbacks(init,&cb);
    NTSTATUS st=WdfDeviceInitAssignWdmIrpPreprocessCallback(init,Preprocess,IRP_MJ_DEVICE_CONTROL,NULL,0);
    if (!NT_SUCCESS(st)) return st;
    st=WdfDeviceInitAssignWdmIrpPreprocessCallback(init,Preprocess,IRP_MJ_SYSTEM_CONTROL,NULL,0);
    if (!NT_SUCCESS(st)) return st;
    WDF_OBJECT_ATTRIBUTES attr;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr,Pack);
    WDFDEVICE device;
    st=WdfDeviceCreate(&init,&attr,&device);
    if (!NT_SUCCESS(st)) return st;
    Pack *p=GetPack(device);
    KeInitializeSpinLock(&p->lock);
    WDF_OBJECT_ATTRIBUTES_INIT(&attr);
    attr.ParentObject=device;
    st=WdfWaitLockCreate(&attr,&p->gate);
    if (!NT_SUCCESS(st)) return st;
    WDF_TIMER_CONFIG cfg;
    WDF_TIMER_CONFIG_INIT(&cfg,Poll);
    cfg.AutomaticSerialization=FALSE;
    attr.ExecutionLevel=WdfExecutionLevelPassive;
    return WdfTimerCreate(&cfg,&attr,&p->timer);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT driver,PUNICODE_STRING path)
{
    if (path->Length>=sizeof pathStorage) return STATUS_NAME_TOO_LONG;
    RtlInitEmptyUnicodeString(&registryPath,pathStorage,sizeof pathStorage);
    RtlCopyUnicodeString(&registryPath,path);
    WDF_DRIVER_CONFIG cfg;
    WDF_DRIVER_CONFIG_INIT(&cfg,AddPack);
    return WdfDriverCreate(driver,path,WDF_NO_OBJECT_ATTRIBUTES,&cfg,WDF_NO_HANDLE);
}
