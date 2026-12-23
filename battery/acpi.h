#pragma once
#include <ntifs.h>
#include <wdf.h>
#include <acpiioct.h>
#include "reading.h"

/* One transport per device, used by a single passive worker. */
typedef struct {
    WDFIOTARGET target;
    PDEVICE_OBJECT ref;
    ULONG output[512];
} Firmware;

static BOOLEAN PlatformMatches(void)
{
    DECLARE_CONST_UNICODE_STRING(path,L"\\Registry\\Machine\\HARDWARE\\DESCRIPTION\\System\\BIOS");
    static const PCWSTR names[]={L"SystemManufacturer",L"SystemProductName",L"BIOSVersion"};
    static const PCWSTR expected[]={L"Dell Inc.",L"Sarien",L"Google_Sarien.12200.222.0"};
    OBJECT_ATTRIBUTES attrs;
    InitializeObjectAttributes(&attrs,(PUNICODE_STRING)&path,OBJ_KERNEL_HANDLE|OBJ_CASE_INSENSITIVE,NULL,NULL);
    HANDLE h;
    if (!NT_SUCCESS(ZwOpenKey(&h,KEY_QUERY_VALUE,&attrs))) return FALSE;
    BOOLEAN valid=TRUE;
    for (unsigned i=0;i<RTL_NUMBER_OF(names);i++) {
        ULONG data[96],used;
        UNICODE_STRING key;
        RtlInitUnicodeString(&key,names[i]);
        PKEY_VALUE_PARTIAL_INFORMATION val=(PVOID)data;
        ULONG len=(ULONG)((wcslen(expected[i])+1)*sizeof(WCHAR));
        if (!NT_SUCCESS(ZwQueryValueKey(h,&key,KeyValuePartialInformation,data,sizeof data,&used))
            || val->Type!=REG_SZ || val->DataLength!=len ||
            RtlCompareMemory(val->Data,expected[i],len)!=len) {valid=FALSE;break;}
    }
    ZwClose(h);
    return valid;
}

static void Disconnect(Firmware *f)
{
    if (f->target) {
        WdfIoTargetClose(f->target);
        WdfObjectDelete(f->target);
        f->target=NULL;
    }
    if (f->ref) {
        ObDereferenceObject(f->ref);
        f->ref=NULL;
    }
}

/* BAT0 and WEVT are siblings. Restrict the target to the unique EC PDO
   of the same ACPI bus driver. Never bind a filter or use a cached name. */
static NTSTATUS Connect(WDFDEVICE device,Firmware *f)
{
    if (!PlatformMatches()) return STATUS_NOT_SUPPORTED;
    PDEVICE_OBJECT self=WdfDeviceWdmGetPhysicalDevice(device);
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
                    if (++matches==1) f->ref=IoGetAttachedDeviceReference(obj);
                }
            }
            ObDereferenceObject(obj);
        }
    }
    ExFreePoolWithTag(objects,'rcAS');
    if (!NT_SUCCESS(st) || matches!=1 || !f->ref || f->ref->DriverObject!=bus) {
        Disconnect(f);
        return STATUS_NO_SUCH_DEVICE;
    }
    WDFIOTARGET t;
    st=WdfIoTargetCreate(device,WDF_NO_OBJECT_ATTRIBUTES,&t);
    if (NT_SUCCESS(st)) {
        WDF_IO_TARGET_OPEN_PARAMS params;
        WDF_IO_TARGET_OPEN_PARAMS_INIT_EXISTING_DEVICE(&params,f->ref);
        st=WdfIoTargetOpen(t,&params);
        if (NT_SUCCESS(st)) f->target=t;
        else WdfObjectDelete(t);
    }
    if (!NT_SUCCESS(st)) Disconnect(f);
    return st;
}

static NTSTATUS Call(Firmware *f,ULONG code,void *input,ULONG len,ULONG *values,ULONG needed)
{
    WDF_MEMORY_DESCRIPTOR in,out;
    WDF_REQUEST_SEND_OPTIONS opt;
    ULONG_PTR got=0;
    RtlZeroMemory(f->output,sizeof f->output);
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&in,input,len);
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&out,f->output,sizeof f->output);
    WDF_REQUEST_SEND_OPTIONS_INIT(&opt,WDF_REQUEST_SEND_OPTION_TIMEOUT);
    WDF_REQUEST_SEND_OPTIONS_SET_TIMEOUT(&opt,WDF_REL_TIMEOUT_IN_MS(1500));
    NTSTATUS st=WdfIoTargetSendIoctlSynchronously(f->target,NULL,code,&in,&out,&opt,&got);
    if (st!=STATUS_SUCCESS) return NT_SUCCESS(st)?STATUS_IO_TIMEOUT:st;
    if (got<12 || got>sizeof f->output || f->output[0]!=ACPI_EVAL_OUTPUT_BUFFER_SIGNATURE_V1 ||
        f->output[1]>got || f->output[1]<12) return STATUS_DEVICE_PROTOCOL_ERROR;
    ULONG left=f->output[1]-12;
    UCHAR *ptr=(UCHAR *)(f->output+3);
    if (f->output[2]==1 && needed>1 && left>=8 && (f->output[3]&65535)==3) {
        ULONG inner=f->output[3]>>16;
        if (inner>left-4) return STATUS_DATA_ERROR;
        left=inner;
        ptr+=4;
    } else if (f->output[2]<needed) return STATUS_DATA_ERROR;
    for (ULONG i=0;i<needed;i++) {
        if (left<8) return STATUS_DATA_ERROR;
        PACPI_METHOD_ARGUMENT_V1 a=(PACPI_METHOD_ARGUMENT_V1)ptr;
        ULONG n=a->DataLength;
        if (a->Type!=ACPI_METHOD_ARGUMENT_INTEGER || (n!=4 && n!=8) || n>left-4)
            return STATUS_DATA_ERROR;
        values[i]=a->Argument;
        if (n==8) {
            ULONG high;
            RtlCopyMemory(&high,a->Data+4,4);
            if (high!=0 && (high!=MAXULONG || values[i]!=MAXULONG)) return STATUS_INTEGER_OVERFLOW;
        }
        ptr+=4+n;
        left-=4+n;
    }
    return STATUS_SUCCESS;
}

#ifdef SARIEN_DIAGNOSTIC
static NTSTATUS Child(Firmware *f,const char *path,ULONG *out,ULONG n)
{
    ACPI_EVAL_INPUT_BUFFER_V1_EX in={0};
    in.Signature=ACPI_EVAL_INPUT_BUFFER_SIGNATURE_V1_EX;
    SIZE_T len=strlen(path)+1;
    if (len>sizeof in.MethodName) return STATUS_INVALID_PARAMETER;
    RtlCopyMemory(in.MethodName,path,len);
    return Call(f,IOCTL_ACPI_EVAL_METHOD_V1_EX,&in,sizeof in,out,n);
}

static NTSTATUS Present(Firmware *f,ULONG *out)
{
    ACPI_EVAL_INPUT_BUFFER_SIMPLE_INTEGER_V1 in={0};
    in.Signature=ACPI_EVAL_INPUT_BUFFER_SIMPLE_INTEGER_SIGNATURE_V1;
    RtlCopyMemory(in.MethodName,"ESTA",4);
    in.IntegerArgument=1;
    return Call(f,IOCTL_ACPI_EVAL_METHOD_V1,&in,sizeof in,out,1);
}

/* Fixed AML inputs only. R(ACEX) is the body of AC._PSR. EBST and
   EBIX hold the firmware BATM mutex and own the slot selection. */
typedef enum { Source, StatusPack, InfoPack } Method;
#endif
/* The only allowed R arguments are read descriptors from this DSDT. */
static NTSTATUS ReadField(Firmware *f,enum Field index,ULONG *out)
{
    static const USHORT fields[][2]={
        {6,1},{6,2},{2,8},{16,255},{18,65535},{20,65535},{22,65535},
        {30,65535},{32,65535},{34,65535},{62,65535},{38,65535},{36,65535}
    };
    if ((unsigned)index>=RTL_NUMBER_OF(fields)) return STATUS_INVALID_PARAMETER;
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
        a[i].Argument=i==2?0:fields[index][i];
    }
    return Call(f,IOCTL_ACPI_EVAL_METHOD_V1,in,sizeof storage,out,1);
}
#ifdef SARIEN_DIAGNOSTIC
static NTSTATUS Parent(Firmware *f,Method op,ULONG *out)
{
    static const ULONG source[]={6,1,0};
    static const ULONG status[]={0,MAXULONG,MAXULONG,MAXULONG};
    static const ULONG info[]={0,1,MAXULONG,MAXULONG,1,MAXULONG,3,MAXULONG,0,98304,500,10,
                                MAXULONG,MAXULONG,1,1,0,0,0,0};
    const ULONG *items=op==Source?source:op==StatusPack?status:info;
    ULONG count=op==Source?3:op==StatusPack?4:20;
    ULONG storage[64]={0};
    PACPI_EVAL_INPUT_BUFFER_COMPLEX_V1 in=(PVOID)storage;
    in->Signature=ACPI_EVAL_INPUT_BUFFER_COMPLEX_SIGNATURE_V1;
    RtlCopyMemory(in->MethodName,op==Source?"R___":op==StatusPack?"EBST":"EBIX",4);
    in->ArgumentCount=op==Source?1:2;
    PACPI_METHOD_ARGUMENT_V1 pkg=in->Argument;
    if (op!=Source) {
        pkg->Type=ACPI_METHOD_ARGUMENT_INTEGER;
        pkg->DataLength=4;
        pkg->Argument=1;
        pkg++;
    }
    pkg->Type=ACPI_METHOD_ARGUMENT_PACKAGE_EX;
    pkg->DataLength=(USHORT)(count*sizeof(*pkg));
    PACPI_METHOD_ARGUMENT_V1 a=(PACPI_METHOD_ARGUMENT_V1)pkg->Data;
    for (ULONG i=0;i<count;i++) {
        a[i].Type=i<16?ACPI_METHOD_ARGUMENT_INTEGER:ACPI_METHOD_ARGUMENT_STRING;
        a[i].DataLength=i<16?4:1;
        a[i].Argument=items[i];
    }
    in->Size=(ULONG)((UCHAR *)(a+count)-(UCHAR *)in->Argument);
    return Call(f,IOCTL_ACPI_EVAL_METHOD_V1,in,16+in->Size,out,op==Source?1:op==StatusPack?4:9);
}
#endif
