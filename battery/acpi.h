#pragma once
#include "../firmware/acpi.h"
#include "reading.h"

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
