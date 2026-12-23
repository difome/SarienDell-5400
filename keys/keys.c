#include <ntddk.h>
#include <wdf.h>
#include "map.h"

DRIVER_INITIALIZE DriverEntry;
static EVT_WDF_DRIVER_DEVICE_ADD Add;
static EVT_WDF_IO_QUEUE_IO_READ Read;
static EVT_WDF_REQUEST_COMPLETION_ROUTINE Complete;

static void Complete(WDFREQUEST request,WDFIOTARGET target,
                     PWDF_REQUEST_COMPLETION_PARAMS params,WDFCONTEXT context)
{
    UNREFERENCED_PARAMETER(target);
    UNREFERENCED_PARAMETER(context);
    NTSTATUS status=params->IoStatus.Status;
    ULONG_PTR transferred=params->IoStatus.Information;
    if (status==STATUS_SUCCESS && transferred==3) {
        PVOID buffer;
        if (NT_SUCCESS(WdfRequestRetrieveOutputBuffer(request,3,&buffer,NULL)))
            Remap(buffer,transferred);
    }
    WdfRequestCompleteWithInformation(request,status,transferred);
}

static void Read(WDFQUEUE queue,WDFREQUEST request,size_t length)
{
    UNREFERENCED_PARAMETER(length);
    WDFIOTARGET target=WdfDeviceGetIoTarget(WdfIoQueueGetDevice(queue));
    WdfRequestFormatRequestUsingCurrentType(request);
    WdfRequestSetCompletionRoutine(request,Complete,NULL);
    if (!WdfRequestSend(request,target,NULL))
        WdfRequestComplete(request,WdfRequestGetStatus(request));
}

static NTSTATUS Add(WDFDRIVER driver,PWDFDEVICE_INIT init)
{
    UNREFERENCED_PARAMETER(driver);
    WdfFdoInitSetFilter(init);
    WDFDEVICE device;
    NTSTATUS status=WdfDeviceCreate(&init,WDF_NO_OBJECT_ATTRIBUTES,&device);
    if (!NT_SUCCESS(status)) return status;
    WDF_IO_QUEUE_CONFIG q;
    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&q,WdfIoQueueDispatchParallel);
    q.PowerManaged=WdfFalse;
    q.EvtIoRead=Read;
    return WdfIoQueueCreate(device,&q,WDF_NO_OBJECT_ATTRIBUTES,WDF_NO_HANDLE);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT driver,PUNICODE_STRING path)
{
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config,Add);
    return WdfDriverCreate(driver,path,WDF_NO_OBJECT_ATTRIBUTES,&config,WDF_NO_HANDLE);
}
