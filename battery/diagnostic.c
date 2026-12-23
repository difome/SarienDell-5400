#define SARIEN_DIAGNOSTIC
#include "acpi.h"

typedef struct {
    Firmware fw;
    ULONG data[56];
    BOOLEAN complete;
} Probe;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(Probe,GetProbe)
DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD Add;
EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL ReadOnce;
EVT_WDF_DEVICE_D0_EXIT Stop;

NTSTATUS DriverEntry(PDRIVER_OBJECT driver,PUNICODE_STRING path)
{
    WDF_DRIVER_CONFIG cfg;
    WDF_DRIVER_CONFIG_INIT(&cfg,Add);
    return WdfDriverCreate(driver,path,WDF_NO_OBJECT_ATTRIBUTES,&cfg,WDF_NO_HANDLE);
}

NTSTATUS Stop(WDFDEVICE dev,WDF_POWER_DEVICE_STATE state)
{
    UNREFERENCED_PARAMETER(state);
    Probe *p=GetProbe(dev);
    Disconnect(&p->fw);
    p->complete=FALSE;
    return STATUS_SUCCESS;
}

VOID ReadOnce(WDFQUEUE queue,WDFREQUEST req,size_t outLen,size_t inLen,ULONG code)
{
    UNREFERENCED_PARAMETER(outLen);
    WDFDEVICE dev=WdfIoQueueGetDevice(queue);
    Probe *p=GetProbe(dev);
    if (code!=CTL_CODE(FILE_DEVICE_UNKNOWN,0x812,METHOD_BUFFERED,FILE_READ_ACCESS) || inLen) {
        WdfRequestComplete(req,STATUS_INVALID_DEVICE_REQUEST);return;
    }
    PVOID reply;
    NTSTATUS st=WdfRequestRetrieveOutputBuffer(req,sizeof p->data,&reply,NULL);
    if (!NT_SUCCESS(st)) { WdfRequestComplete(req,st);return; }
    if (!p->complete) {
        ULONG *d=p->data;
        Firmware *f=&p->fw;
        RtlFillMemory(d,sizeof p->data,0xff);
        d[0]=Connect(dev,f);
        if (!d[0]) {
            d[1]=Child(f,"BAT0._STA",d+10,1);
            d[2]=Present(f,d+11);
            d[3]=Child(f,"AC__._PSR",d+12,1);
            d[4]=Parent(f,Source,d+13);
            for (unsigned i=0;i<BSSL;i++) d[28+i]=ReadField(f,(enum Field)i,d+40+i);
            if ((!d[1] && d[10]==31) || (!d[2] && d[11]==31) || (!d[29] && d[41]==1)) {
                d[5]=Child(f,"BAT0._BST",d+14,4);
                if (d[5]) d[6]=Parent(f,StatusPack,d+14);
                d[7]=Child(f,"BAT0._BIX",d+18,9);
                if (d[7]) d[8]=Parent(f,InfoPack,d+18);
            }
            Disconnect(f);
        }
        p->complete=TRUE;
    }
    RtlCopyMemory(reply,p->data,sizeof p->data);
    WdfRequestCompleteWithInformation(req,STATUS_SUCCESS,sizeof p->data);
}

NTSTATUS Add(WDFDRIVER driver,PWDFDEVICE_INIT init)
{
    UNREFERENCED_PARAMETER(driver);
    WDF_OBJECT_ATTRIBUTES attr;
    WDFDEVICE dev;
    WDF_PNPPOWER_EVENT_CALLBACKS cb;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&cb);
    cb.EvtDeviceD0Exit=Stop;
    WdfDeviceInitSetPnpPowerEventCallbacks(init,&cb);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr,Probe);
    attr.ExecutionLevel=WdfExecutionLevelPassive;
    NTSTATUS st=WdfDeviceCreate(&init,&attr,&dev);
    if (!NT_SUCCESS(st)) return st;
    DECLARE_CONST_UNICODE_STRING(link,L"\\DosDevices\\Global\\SarienBatteryCheck");
    st=WdfDeviceCreateSymbolicLink(dev,&link);
    if (!NT_SUCCESS(st)) return st;
    WDF_IO_QUEUE_CONFIG q;
    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&q,WdfIoQueueDispatchSequential);
    q.EvtIoDeviceControl=ReadOnce;
    return WdfIoQueueCreate(dev,&q,WDF_NO_OBJECT_ATTRIBUTES,WDF_NO_HANDLE);
}
