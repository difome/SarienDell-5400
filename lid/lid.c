#include "sensor.h"
#include "state.h"
#include <ntstrsafe.h>
typedef struct {
    Firmware fw;
    WDFQUEUE events;
    WDFTIMER poll;
    LidState state;
    KSPIN_LOCK lock;
    BOOLEAN active;
    ULONG last;
} Lid;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(Lid,GetLid)
DRIVER_INITIALIZE DriverEntry;
static EVT_WDF_DRIVER_DEVICE_ADD Add;
static EVT_WDF_DEVICE_D0_ENTRY Enter;
static EVT_WDF_DEVICE_D0_EXIT Exit;
static EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL Control;
static EVT_WDF_TIMER Poll;
static EVT_WDF_OBJECT_CONTEXT_CLEANUP Cleanup;
static REGHANDLE trace;
static const GUID provider={0x6ca9a001,0xe731,0x465f,{0x90,0x52,0x3b,0x1f,0x79,0xed,0x60,0x31}};
static void Log(PCWSTR action,ULONG a,ULONG b)
{
    WCHAR msg[96];
    if(trace && EtwProviderEnabled(trace,4,1) &&
       NT_SUCCESS(RtlStringCchPrintfW(msg,96,L"%ws %08lx %08lx",action,a,b)))
        EtwWriteString(trace,4,1,NULL,msg);
}
static VOID Cleanup(WDFOBJECT obj){
    UNREFERENCED_PARAMETER(obj);
    if(trace)EtwUnregister(trace);
}
static void Reply(WDFREQUEST request,ULONG data)
{
    PULONG out;
    NTSTATUS st=WdfRequestRetrieveOutputBuffer(request,sizeof(ULONG),(PVOID*)&out,NULL);
    if (NT_SUCCESS(st)) *out=data;
    WdfRequestCompleteWithInformation(request,st,NT_SUCCESS(st)?sizeof(ULONG):0);
}
static VOID Control(WDFQUEUE q,WDFREQUEST request,size_t out,size_t in,ULONG code)
{
    UNREFERENCED_PARAMETER(in);
    Lid *p=GetLid(WdfIoQueueGetDevice(q));
    Log(L"Query",code,(ULONG)out);
    if (out<sizeof(ULONG)) {WdfRequestComplete(request,STATUS_BUFFER_TOO_SMALL);return;}
    if (code==IOCTL_GET_SYS_BUTTON_CAPS) {Reply(request,SYS_BUTTON_LID);return;}
    if (code==IOCTL_QUERY_LID) {
        ULONG last=(ULONG)InterlockedCompareExchange((volatile LONG*)&p->last,0,0);
        if(last<=1)Reply(request,last);
        else WdfRequestComplete(request,STATUS_DEVICE_NOT_READY);
        return;
    }
    if (code==IOCTL_GET_SYS_BUTTON_EVENT && WdfRequestGetRequestorMode(request)==KernelMode) {
        NTSTATUS s=WdfRequestForwardToIoQueue(request,p->events);
        if(!NT_SUCCESS(s))WdfRequestComplete(request,s);
        return;
    }
    WdfRequestComplete(request,STATUS_NOT_SUPPORTED);
}
/* Informational IDs in LidSystem.mc. No status samples or initial state. */
static void RecordChange(WDFDEVICE device,ULONG value)
{
    PIO_ERROR_LOG_PACKET packet=IoAllocateErrorLogEntry(WdfDeviceWdmGetDeviceObject(device),
        (UCHAR)sizeof(IO_ERROR_LOG_PACKET));
    if(!packet)return;
    RtlZeroMemory(packet,sizeof(*packet));
    packet->ErrorCode=(value&SYS_BUTTON_LID_OPEN)?(NTSTATUS)0x41230002L:(NTSTATUS)0x41230001L;
    packet->FinalStatus=STATUS_SUCCESS;
    IoWriteErrorLogEntry(packet);
}
static VOID Poll(WDFTIMER timer)
{
    WDFDEVICE device=(WDFDEVICE)WdfTimerGetParentObject(timer);
    Lid *p=GetLid(device);
    ULONG raw=MAXULONG;
    NTSTATUS st=p->fw.target?STATUS_SUCCESS:Connect(device,&p->fw);
    if (NT_SUCCESS(st))st=ReadLid(&p->fw,&raw);
    if (!NT_SUCCESS(st) || raw>1)raw=MAXULONG;
    Log(L"Sample",st,raw);
    observe(&p->state,raw);
    if (p->state.known)InterlockedExchange((volatile LONG*)&p->last,(LONG)p->state.opened);
    if (p->state.pending) {
        WDFREQUEST request;
        if(NT_SUCCESS(WdfIoQueueRetrieveNextRequest(p->events,&request))){
            ULONG value=p->state.pending;
            p->state.pending=0;
            Log(L"Report",value,0);
            Reply(request,value);
            if(value&SYS_BUTTON_LID_CHANGED)RecordChange(device,value);
        }
    }
    unsigned ms=p->state.failures>=3?3000:(!raw && p->state.low==1?100:500);
    KIRQL irql;
    KeAcquireSpinLock(&p->lock,&irql);
    if (p->active)WdfTimerStart(timer,WDF_REL_TIMEOUT_IN_MS(ms));
    KeReleaseSpinLock(&p->lock,irql);
}
static NTSTATUS Enter(WDFDEVICE dev,WDF_POWER_DEVICE_STATE previous)
{
    UNREFERENCED_PARAMETER(previous);
    Lid *p=GetLid(dev);
    RtlZeroMemory(&p->state,sizeof(p->state));
    InterlockedExchange((volatile LONG*)&p->last,-1);
    p->active=TRUE;
    WdfTimerStart(p->poll,WDF_REL_TIMEOUT_IN_MS(100));
    return STATUS_SUCCESS;
}
static NTSTATUS Exit(WDFDEVICE dev,WDF_POWER_DEVICE_STATE next)
{
    UNREFERENCED_PARAMETER(next);
    Lid *p=GetLid(dev);
    KIRQL irql;
    KeAcquireSpinLock(&p->lock,&irql);
    p->active=FALSE;
    KeReleaseSpinLock(&p->lock,irql);
    WdfTimerStop(p->poll,TRUE);
    Disconnect(&p->fw);
    return STATUS_SUCCESS;
}
static NTSTATUS Add(WDFDRIVER driver,PWDFDEVICE_INIT init)
{
    UNREFERENCED_PARAMETER(driver);
    if(!PlatformMatches())return STATUS_NOT_SUPPORTED;
    WDF_PNPPOWER_EVENT_CALLBACKS cb;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&cb);
    cb.EvtDeviceD0Entry=Enter;
    cb.EvtDeviceD0Exit=Exit;
    WdfDeviceInitSetPnpPowerEventCallbacks(init,&cb);
    WDF_OBJECT_ATTRIBUTES attr;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr,Lid);
    WDFDEVICE dev;
    NTSTATUS st=WdfDeviceCreate(&init,&attr,&dev);
    if(!NT_SUCCESS(st))return st;
    Lid *p=GetLid(dev);
    p->last=MAXULONG;
    KeInitializeSpinLock(&p->lock);
    WDF_IO_QUEUE_CONFIG q;
    WDF_IO_QUEUE_CONFIG_INIT(&q,WdfIoQueueDispatchManual);
    q.PowerManaged=WdfFalse;
    st=WdfIoQueueCreate(dev,&q,WDF_NO_OBJECT_ATTRIBUTES,&p->events);
    if(!NT_SUCCESS(st))return st;
    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&q,WdfIoQueueDispatchParallel);
    q.PowerManaged=WdfFalse;
    q.EvtIoDeviceControl=Control;
    st=WdfIoQueueCreate(dev,&q,WDF_NO_OBJECT_ATTRIBUTES,NULL);
    if(!NT_SUCCESS(st))return st;
    WDF_TIMER_CONFIG cfg;
    WDF_TIMER_CONFIG_INIT(&cfg,Poll);
    cfg.AutomaticSerialization=FALSE;
    WDF_OBJECT_ATTRIBUTES_INIT(&attr);
    attr.ParentObject=dev;
    attr.ExecutionLevel=WdfExecutionLevelPassive;
    st=WdfTimerCreate(&cfg,&attr,&p->poll);
    if(!NT_SUCCESS(st))return st;
    return WdfDeviceCreateDeviceInterface(dev,&GUID_DEVICE_SYS_BUTTON,NULL);
}
NTSTATUS DriverEntry(PDRIVER_OBJECT driver,PUNICODE_STRING path)
{
    WDF_DRIVER_CONFIG cfg;
    WDF_DRIVER_CONFIG_INIT(&cfg,Add);
    WDF_OBJECT_ATTRIBUTES attr;
    WDF_OBJECT_ATTRIBUTES_INIT(&attr);
    attr.EvtCleanupCallback=Cleanup;
    NTSTATUS st=WdfDriverCreate(driver,path,&attr,&cfg,WDF_NO_HANDLE);
    if(NT_SUCCESS(st))EtwRegister(&provider,NULL,NULL,&trace);
    return st;
}
