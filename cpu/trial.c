#include <ntddk.h>
#include <wdmsec.h>
#include <intrin.h>

static int preflight(void), measure(int index), restored(void);
static int set_target(int on), set_eist(int on);
#include "experiment.h"

typedef struct {
    U64 mperf,aperf,ratio,temp,limits,misc,ctl,package;
} Sample;
typedef struct {
    U64 result, matched;
    U64 before[8][2], after[8][2];
    Sample samples[4][9];
} Report;
static Report report;
static volatile ULONG work;
static int snapshot(U64 values[8][2]){
    int valid=1;
    for(ULONG i=0;i<8;i++){
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        __try {
            values[i][0]=__readmsr(0x1a0);
            values[i][1]=__readmsr(0x199);
            if(values[i][0]!=BASE_MISC || values[i][1]!=(i?BASE_CTL:TURBO_CTL))
                valid=0;
        } __except(EXCEPTION_EXECUTE_HANDLER){valid=0;}
        KeRevertToUserAffinityThreadEx(prev);
    }
    return valid;
}
static int restored(void){
    __try {return __readmsr(0x199)==BASE_CTL && __readmsr(0x1a0)==BASE_MISC;}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
static int preflight(void){
    int f[4];
    __cpuid(f,6);
    if((f[0]&0x83)!=0x83 || !(f[2]&1) || KeGetCurrentProcessorNumber()!=2) return 0;
    __try {
        return restored() && __readmsr(0x770)==0 && __readmsr(0x1ad)==0x25252627 &&
               __readmsr(0xce)==0x4043df1011200ULL && __readmsr(0x1a2)==0xa640080 &&
               __readmsr(0x610)==0x1819800dd8078ULL && valid_temp(__readmsr(0x19c))
               && valid_temp(__readmsr(0x1b1));
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
static int set_eist(int on){
    __try {
        U64 v=__readmsr(0x1a0);
        U64 desired=on ? BASE_MISC|EIST : BASE_MISC;
        if ((v&~EIST)!=BASE_MISC || (on && v!=BASE_MISC)) return 0;
        if(v!=desired)__writemsr(0x1a0,desired);
        return __readmsr(0x1a0)==desired;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
static int set_target(int on){
    __try {
        U64 v=__readmsr(0x199);
        U64 desired=on ? TURBO_CTL : BASE_CTL;
        if (v!=BASE_CTL && v!=TURBO_CTL) return 0;
        if(on && (v!=BASE_CTL || __readmsr(0x1a0)!=(BASE_MISC|EIST)))return 0;
        if(v!=desired)__writemsr(0x199,desired);
        return __readmsr(0x199)==desired;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
static int measure(int index){
    __try {
        for(int i=0;i<9;i++){
            Sample *s=&report.samples[index][i];
            if(i){
                ULONGLONG ticks; ULONGLONG start=KeQueryInterruptTimePrecise(&ticks);
                ULONG x=work;
                do {
                    for(int j=0;j<4096;j++)x=x*1664525U+1013904223U;
                } while(KeQueryInterruptTimePrecise(&ticks)-start<250000);
                work=x;
            }
            s->mperf=__readmsr(0xe7);
            s->aperf=__readmsr(0xe8);
            s->ratio=(__readmsr(0x198)>>8)&255;
            s->temp=__readmsr(0x19c);
            s->package=__readmsr(0x1b1);
            s->limits=__readmsr(0x64f);
            s->misc=__readmsr(0x1a0);
            s->ctl=__readmsr(0x199);
            if(!valid_temp(s->temp)||!valid_temp(s->package)||(s->limits&0x3)
               || KeGetCurrentProcessorNumber()!=2)return 0;
        }
        return 1;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
static void run(void){
    report.result=7;
    if(!snapshot(report.before))return;
    KAFFINITY prev=KeSetSystemAffinityThreadEx(4);
    report.result=(U64)experiment();
    KeRevertToUserAffinityThreadEx(prev);
    report.matched=(U64)snapshot(report.after);
}

static UNICODE_STRING linkName=RTL_CONSTANT_STRING(L"\\DosDevices\\SarienCpuTrial");
static const GUID cls={0x2addedcc,0x109c,0x49dc,{0x97,0x82,0x32,0x62,0x55,0x82,0xf1,0xcd}};
DRIVER_INITIALIZE DriverEntry;
static DRIVER_UNLOAD cleanup;
static DRIVER_DISPATCH dispatch;
static VOID cleanup(PDRIVER_OBJECT drv){
 IoDeleteSymbolicLink(&linkName);
 IoDeleteDevice(drv->DeviceObject);
}
static NTSTATUS dispatch(PDEVICE_OBJECT dev,PIRP irp){
 PIO_STACK_LOCATION sp=IoGetCurrentIrpStackLocation(irp);
 NTSTATUS st=STATUS_SUCCESS;
 ULONG_PTR bytes=0;
 UNREFERENCED_PARAMETER(dev);
 if(sp->MajorFunction==IRP_MJ_DEVICE_CONTROL){

   st=STATUS_INVALID_DEVICE_REQUEST;
   if(sp->Parameters.DeviceIoControl.IoControlCode==CTL_CODE(FILE_DEVICE_UNKNOWN,0x800,METHOD_BUFFERED,FILE_READ_ACCESS)
      &&sp->Parameters.DeviceIoControl.OutputBufferLength>=sizeof(report)){
       RtlCopyMemory(irp->AssociatedIrp.SystemBuffer,&report,sizeof(report));
       bytes=sizeof(report);
       st=STATUS_SUCCESS;
   }
 }
 irp->IoStatus.Status=st;
 irp->IoStatus.Information=bytes;
 IoCompleteRequest(irp,IO_NO_INCREMENT);
 return st;
}
NTSTATUS DriverEntry(PDRIVER_OBJECT drv,PUNICODE_STRING path){
 int info[4];
 PDEVICE_OBJECT dev=NULL;
 UNICODE_STRING name=RTL_CONSTANT_STRING(L"\\Device\\SarienCpuTrial");
 UNICODE_STRING acl=RTL_CONSTANT_STRING(L"D:P(A;;GA;;;SY)(A;;GA;;;BA)");
 UNREFERENCED_PARAMETER(path);
 __cpuid(info,1);
 if(KeGetCurrentIrql()!=PASSIVE_LEVEL || KeQueryActiveProcessors()!=255 || !(info[2]&128) || info[0]!=0x806ec || ((ULONG)info[2]>>31))return STATUS_NOT_SUPPORTED;
 NTSTATUS st=IoCreateDeviceSecure(drv,0,&name,FILE_DEVICE_UNKNOWN,FILE_DEVICE_SECURE_OPEN,TRUE,&acl,&cls,&dev);
 if(!NT_SUCCESS(st))return st;
 drv->DriverUnload=cleanup;
 drv->MajorFunction[IRP_MJ_CREATE]=dispatch;
 drv->MajorFunction[IRP_MJ_CLOSE]=dispatch;
 drv->MajorFunction[IRP_MJ_CLEANUP]=dispatch;
 drv->MajorFunction[IRP_MJ_DEVICE_CONTROL]=dispatch;
 st=IoCreateSymbolicLink(&linkName,&name);
 if(!NT_SUCCESS(st)){IoDeleteDevice(dev);return st;}
 run();
 dev->Flags &= ~DO_DEVICE_INITIALIZING;
 return STATUS_SUCCESS;
}
