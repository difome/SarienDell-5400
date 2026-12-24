#include <ntifs.h>
#include <acpiioct.h>
#include <initguid.h>
#include <poclass.h>
DRIVER_INITIALIZE DriverEntry;
static DRIVER_UNLOAD Unload;
static KSTART_ROUTINE Sample;
static HANDLE key,thread;
static KEVENT stop;
typedef struct {ULONG index;NTSTATUS query;ULONG bytes,state;NTSTATUS aml;ULONG length,value;} Reading;
static Reading events[32];

static NTSTATUS Request(PDEVICE_OBJECT device,ULONG code,PVOID input,ULONG size,
                        PVOID output,ULONG length,ULONG *got)
{
    KEVENT event;
    IO_STATUS_BLOCK io={0};
    KeInitializeEvent(&event,NotificationEvent,FALSE);
    PIRP irp=IoBuildDeviceIoControlRequest(code,device,input,size,output,length,FALSE,&event,&io);
    if (!irp) return STATUS_INSUFFICIENT_RESOURCES;
    NTSTATUS s=IoCallDriver(device,irp);
    if (s==STATUS_PENDING) {
        KeWaitForSingleObject(&event,Executive,KernelMode,FALSE,NULL);
        s=io.Status;
    }
    if (NT_SUCCESS(s)) *got=(ULONG)io.Information;
    return s;
}
static NTSTATUS Parent(PDEVICE_OBJECT self,PDEVICE_OBJECT *ec)
{
    *ec=NULL;
    PDRIVER_OBJECT bus=self->DriverObject;
    ULONG count=0;
    NTSTATUS st=IoEnumerateDeviceObjectList(bus,NULL,0,&count);
    if (st!=STATUS_BUFFER_TOO_SMALL || !count || count>2048) return STATUS_DEVICE_NOT_READY;
    ULONG capacity=count+16;
    ULONG bytes=capacity*(ULONG)sizeof(PDEVICE_OBJECT);
    PDEVICE_OBJECT *objects=ExAllocatePool2(POOL_FLAG_NON_PAGED,bytes,'rcAS');
    if (!objects) return STATUS_INSUFFICIENT_RESOURCES;
    st=IoEnumerateDeviceObjectList(bus,objects,bytes,&count);
    unsigned matches=0;
    if (NT_SUCCESS(st) || st==STATUS_BUFFER_TOO_SMALL) {
        for (ULONG i=0;i<min(count,capacity);i++) {
            PDEVICE_OBJECT obj=objects[i];
            if (NT_SUCCESS(st) && obj!=self &&
                (obj->Flags&(DO_BUS_ENUMERATED_DEVICE|DO_DEVICE_INITIALIZING))==DO_BUS_ENUMERATED_DEVICE) {
                static const WCHAR ecId[]=L"ACPI\\VEN_PNP&DEV_0C09";
                WCHAR hw[256];
                ULONG used=0;
                if (NT_SUCCESS(IoGetDeviceProperty(obj,DevicePropertyHardwareID,sizeof hw,hw,&used))
                    && used>=sizeof ecId && RtlEqualMemory(hw,ecId,sizeof ecId)) {
                    if (++matches==1) (*ec)=IoGetAttachedDeviceReference(obj);
                }
            }
            ObDereferenceObject(obj);
        }
    }
    ExFreePoolWithTag(objects,'rcAS');
    if (!NT_SUCCESS(st) || matches!=1 || !(*ec) || (*ec)->DriverObject!=bus) {
        if (*ec) ObDereferenceObject(*ec); *ec=NULL;
        return STATUS_NO_SUCH_DEVICE;
    }
    return STATUS_SUCCESS;
}

static NTSTATUS Read(PDEVICE_OBJECT device,ULONG code,PVOID input,ULONG size,ULONG *length,ULONG *v)
{
    ULONG storage[64]={0};
    PACPI_EVAL_OUTPUT_BUFFER_V1 out=(PVOID)storage;
    NTSTATUS s=Request(device,code,input,size,storage,sizeof(storage),length);
    if (!NT_SUCCESS(s)) return s;
    if (*length<20 || *length>sizeof(storage) || out->Signature!=ACPI_EVAL_OUTPUT_BUFFER_SIGNATURE_V1 ||
        out->Count!=1 || out->Argument[0].Type!=ACPI_METHOD_ARGUMENT_INTEGER ||
        out->Argument[0].DataLength<4) return STATUS_DATA_ERROR;
    *v=out->Argument[0].Argument;
    return STATUS_SUCCESS;
}
static void Inspect(PDEVICE_OBJECT device,Reading *r)
{
    ACPI_EVAL_INPUT_BUFFER_V1_EX child={0};
    child.Signature=ACPI_EVAL_INPUT_BUFFER_SIGNATURE_V1_EX;
    RtlCopyMemory(child.MethodName,"LID_._LID",10);
    r->state=r->value=MAXULONG;
    r->query=Read(device,IOCTL_ACPI_EVAL_METHOD_V1_EX,&child,sizeof(child),&r->bytes,&r->state);
    /* Same read-only package as EC0.R(P1LC), fixed byte, mask, RD. */
    ULONG storage[11]={0};
    PACPI_EVAL_INPUT_BUFFER_COMPLEX_V1 in=(PVOID)storage;
    in->Signature=ACPI_EVAL_INPUT_BUFFER_COMPLEX_SIGNATURE_V1;
    RtlCopyMemory(in->MethodName,"R___",4);
    in->ArgumentCount=1;
    in->Size=28;
    in->Argument[0].Type=ACPI_METHOD_ARGUMENT_PACKAGE_EX;
    in->Argument[0].DataLength=24;
    PACPI_METHOD_ARGUMENT_V1 a=(PACPI_METHOD_ARGUMENT_V1)in->Argument[0].Data;
    for (ULONG i=0;i<3;i++) {
        a[i].Type=ACPI_METHOD_ARGUMENT_INTEGER;
        a[i].DataLength=4;
        a[i].Argument=i==1?0x10:0;
    }
    r->aml=Read(device,IOCTL_ACPI_EVAL_METHOD_V1,in,sizeof(storage),&r->length,&r->value);
}
static VOID Sample(PVOID context)
{
    UNREFERENCED_PARAMETER(context);
    UNICODE_STRING value=RTL_CONSTANT_STRING(L"LidResult");
    UNICODE_STRING prefix=RTL_CONSTANT_STRING(L"\\??\\ACPI#PNP0C0D#1#");
    PWSTR list=NULL;
    PFILE_OBJECT file=NULL;
    PDEVICE_OBJECT device=NULL;
    NTSTATUS s=IoGetDeviceInterfaces(&GUID_DEVICE_SYS_BUTTON,NULL,0,&list);
    if (NT_SUCCESS(s) && list) {
        for (PWSTR p=list;*p;p+=wcslen(p)+1) {
            UNICODE_STRING name;
            RtlInitUnicodeString(&name,p);
            if (!RtlPrefixUnicodeString(&prefix,&name,TRUE)) continue;
            s=IoGetDeviceObjectPointer(&name,FILE_READ_DATA,&file,&device);
            break;
        }
        ExFreePool(list);
    }
    PDEVICE_OBJECT ec=NULL;
    if (file && NT_SUCCESS(s)) {
        PDEVICE_OBJECT base=IoGetDeviceAttachmentBaseRef(device);
        s=Parent(base,&ec);
        ObDereferenceObject(base);
        ObDereferenceObject(file);
    }
    if (ec && NT_SUCCESS(s)) {
        LARGE_INTEGER timeout;
        timeout.QuadPart=-5000000;
        ULONG n=0;
        ULONGLONG start=KeQueryInterruptTime();
        for (ULONG i=0;i<220 && n<RTL_NUMBER_OF(events) && !KeReadStateEvent(&stop);i++){
            Reading r={0};
            Inspect(ec,&r);
            r.index=i;
            if (!n || r.value!=events[n-1].value || r.state!=events[n-1].state ||
                r.aml!=events[n-1].aml || r.query!=events[n-1].query || i%40==0){
                events[n++]=r;
                ZwSetValueKey(key,&value,0,REG_BINARY,events,n*sizeof(r));
            }
            if ((r.value>1 && r.state>1) || KeQueryInterruptTime()-start>1100000000ULL) break;
            if (KeWaitForSingleObject(&stop,Executive,KernelMode,FALSE,&timeout)!=STATUS_TIMEOUT)break;
        }
        ObDereferenceObject(ec);
    } else {
        events[0].query=s;
        events[0].value=events[0].state=MAXULONG;
        ZwSetValueKey(key,&value,0,REG_BINARY,events,sizeof(Reading));
    }
    PsTerminateSystemThread(STATUS_SUCCESS);
}
static VOID Unload(PDRIVER_OBJECT driver)
{
    UNREFERENCED_PARAMETER(driver);
    KeSetEvent(&stop,IO_NO_INCREMENT,FALSE);
    ZwWaitForSingleObject(thread,FALSE,NULL);
    ZwClose(thread);
    ZwClose(key);
}
NTSTATUS DriverEntry(PDRIVER_OBJECT driver,PUNICODE_STRING path)
{
    OBJECT_ATTRIBUTES attr;
    InitializeObjectAttributes(&attr,path,OBJ_KERNEL_HANDLE|OBJ_CASE_INSENSITIVE,NULL,NULL);
    NTSTATUS s=ZwOpenKey(&key,KEY_SET_VALUE,&attr);
    if (!NT_SUCCESS(s))return s;
    driver->DriverUnload=Unload;
    KeInitializeEvent(&stop,NotificationEvent,FALSE);
    InitializeObjectAttributes(&attr,NULL,OBJ_KERNEL_HANDLE,NULL,NULL);
    s=PsCreateSystemThread(&thread,SYNCHRONIZE,&attr,NULL,NULL,Sample,NULL);
    if (!NT_SUCCESS(s))ZwClose(key);
    return s;
}
