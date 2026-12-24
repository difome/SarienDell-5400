#define INITGUID
#include <ntifs.h>
#include <wdmsec.h>
#include <intrin.h>
#include "control.h"

#define FRAMES 1400
typedef struct {
    U64 code, equal, count, failure, original[8][2], final[8][2];
    Frame rows[FRAMES];
    U64 peaks[FRAMES][3];
} Report;
static Report report;
static Controller gov;
static KEVENT stop;
static HANDLE thread;
static PEX_TIMER timer;
static volatile LONG complete;
static const GUID *const settings[]={
    &GUID_ACDC_POWER_SOURCE, &GUID_PROCESSOR_THROTTLE_MAXIMUM,
    &GUID_PROCESSOR_PERF_BOOST_MODE, &GUID_PROCESSOR_FREQUENCY_LIMIT,
    &GUID_POWER_SAVING_STATUS
};
static volatile LONG values[5]={-1,-1,-1,-1,-1};
static PVOID cookies[5];
static POWER_SETTING_CALLBACK changed;
static NTSTATUS changed(LPCGUID id,PVOID value,ULONG len,PVOID ctx){
    LONG v=-1;
    UNREFERENCED_PARAMETER(id);
    if(len==sizeof(v) && value)RtlCopyMemory(&v,value,sizeof(v));
    InterlockedExchange((volatile LONG*)ctx,v);
    return STATUS_SUCCESS;
}
static void read_settings(U64 *s){
    for(int i=0;i<5;i++)s[i]=(ULONG)InterlockedCompareExchange(&values[i],0,0);
}
static int allowed(void){
    U64 s[5];
    read_settings(s);
    return !KeReadStateEvent(&stop) && permitted(s);
}
static int pause_ms(LONG ms){
    LARGE_INTEGER delay;
    delay.QuadPart=-10000LL*ms;
    return KeWaitForSingleObject(&stop,Executive,KernelMode,FALSE,&delay)==STATUS_TIMEOUT;
}
static int snapshot(U64 pairs[8][2]){
    int valid=1;
    for(ULONG i=0;i<8;i++){
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        __try {
            pairs[i][0]=__readmsr(0x1a0);
            pairs[i][1]=__readmsr(0x199);
            if(KeGetCurrentProcessorNumber()!=i || pairs[i][0]!=BASE_MISC ||
               pairs[i][1]!=(i?BASE_CTL:TURBO_CTL))valid=0;
        } __except(EXCEPTION_EXECUTE_HANDLER){valid=0;}
        KeRevertToUserAffinityThreadEx(prev);
    }
    return valid;
}
static int capture(Frame *f,int initial){
    read_settings(f->settings);
    for(ULONG i=0;i<8;i++){
        Reading *r=&f->cpu[i];
        int ok=0;
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        __try {
            ULONGLONG ticks;
            r->time=KeQueryInterruptTimePrecise(&ticks);
            r->mperf=__readmsr(0xe7);
            r->aperf=__readmsr(0xe8);
            r->ctl=__readmsr(0x199);
            r->misc=__readmsr(0x1a0);
            r->status=__readmsr(0x198);
            r->flags=__readmsr(0x64f);
            r->core=__readmsr(0x19c);
            r->package=__readmsr(0x1b1);
            r->energy=__readmsr(0x611);
            ok=KeGetCurrentProcessorNumber()==i && __readmsr(0x770)==0 &&
               __readmsr(0x610)==0x1819800dd8078ULL &&
               (!initial || (__readmsr(0x1ad)==0x25252627 && __readmsr(0xce)==0x4043df1011200ULL &&
                  __readmsr(0x1a2)==0xa640080 && valid_temp(r->core) &&
                  valid_temp(r->package) && !(r->flags&3)));
        } __except(EXCEPTION_EXECUTE_HANDLER){ok=0;}
        KeRevertToUserAffinityThreadEx(prev);
        if(!ok)return 0;
    }
    return 1;
}
static U64 expected[8];
static int set_ratio(unsigned i,U64 ratio,int restoring){
    if(ratio<16 || (ratio>18 && !(restoring && !i && ratio==39)))return 0;
    KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
    int ok=0;
    __try {
        U64 target=ratio<<8;
        U64 v=__readmsr(0x199);
        if(KeGetCurrentProcessorNumber()==i && (v==expected[i] || (restoring && v==target)) &&
           (restoring || (__readmsr(0x1a0)==(BASE_MISC|EIST) && allowed()))){
            if(v!=target)__writemsr(0x199,target);
            expected[i]=target;
            ok=__readmsr(0x199)==target;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER){ok=0;}
    KeRevertToUserAffinityThreadEx(prev);
    return ok;
}
static int eist(int enable){
    KAFFINITY prev=KeSetSystemAffinityThreadEx(4);
    int ok=0;
    __try {
        U64 now=__readmsr(0x1a0);
        U64 target=enable?BASE_MISC|EIST:BASE_MISC;
        if(KeGetCurrentProcessorNumber()==2 && (now&~EIST)==BASE_MISC &&
           (!enable || (now==BASE_MISC && allowed()))){
            if(now!=target)__writemsr(0x1a0,target);
            ok=__readmsr(0x1a0)==target;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER){ok=0;}
    KeRevertToUserAffinityThreadEx(prev);
    return ok;
}
static void rollback(void){
    for(int retry=0;retry<2;retry++){
        for(unsigned i=0;i<8;i++)(void)set_ratio(i,16,1);
        LARGE_INTEGER wait;
        wait.QuadPart=-100000;
        KeDelayExecutionThread(KernelMode,FALSE,&wait);
        (void)eist(0);
        (void)set_ratio(0,39,1);
        if(snapshot(report.final)){report.equal=1;return;}
    }
    report.code=9;
}
static void control(void){
    for(int i=0;i<20 && !allowed();i++)if(!pause_ms(50))return;
    Frame *first=&report.rows[0];
    read_settings(first->settings);
    if(!allowed()){report.code=1;return;}
    if(!snapshot(report.original) || !capture(first,1)){report.code=2;return;}
    report.count=1;
    for(unsigned i=0;i<8;i++)expected[i]=report.original[i][1];

    report.code=3;
    if(!eist(1))return;
    for(unsigned i=0;i<8;i++){
        first->requested[i]=16;
        if(!set_ratio(i,16,0)){report.failure=i;return;}
    }
    for(unsigned j=1;j<FRAMES;j++){
        if(j>1 && report.peaks[j-1][0]){
            ExSetTimer(timer,-120000,0,NULL);
            LARGE_INTEGER timeout;
            timeout.QuadPart=-500000;
            if(KeWaitForSingleObject(timer,Executive,KernelMode,FALSE,&timeout)!=STATUS_SUCCESS ||
               KeReadStateEvent(&stop)){report.code=4;return;}
        }else if(!pause_ms(50)){report.code=4;return;}
        Frame *f=&report.rows[j];
        if(!capture(f,0)){report.code=5;return;}
        report.count=j+1;
        if(!plan(&gov,f,f-1)){report.code=6;return;}
        if(f->cpu[0].time-first->cpu[0].time>=160000000ULL)break;
        /* Record the same workload at the base ratio before enabling boost. */
        if(f->cpu[0].time-first->cpu[0].time<40000000ULL)
            gov.delay=0;
        if(!gov.delay){
            for(unsigned i=0;i<8;i++)f->requested[i]=16;
            continue;
        }
        unsigned chosen=j%8;
        for(unsigned k=0;k<8 && f->requested[chosen]==16;k++)chosen=(chosen+1)%8;
        for(unsigned k=0;k<8;k++)if(k!=chosen)f->requested[k]=16;
        KAFFINITY prior=KeSetSystemAffinityThreadEx(1ULL<<chosen);
        __try {
            ULONGLONG ticks;
            U64 startTime=KeQueryInterruptTimePrecise(&ticks);
            ExSetTimer(timer,-10000LL*gov.delay,0,NULL);
            if(!set_ratio(chosen,18,0)){report.code=7;report.failure=chosen;return;}
            LARGE_INTEGER timeout;
            timeout.QuadPart=-100000;
            NTSTATUS st=KeWaitForSingleObject(timer,Executive,KernelMode,FALSE,&timeout);
            if(!set_ratio(chosen,16,1)){report.code=7;report.failure=chosen;return;}
            U64 duration=KeQueryInterruptTimePrecise(&ticks)-startTime;
            report.peaks[j][0]=duration;
            report.peaks[j][1]=__readmsr(0x1b1);
            report.peaks[j][2]=__readmsr(0x198);
            if(!valid_temp(report.peaks[j][1]) || duration>100000 || st!=STATUS_SUCCESS){
                report.code=10;return;
            }
        } __finally {KeRevertToUserAffinityThreadEx(prior);}
    }
    report.code=0;
}
static VOID worker(PVOID arg){
    UNREFERENCED_PARAMETER(arg);
    KeSetPriorityThread(KeGetCurrentThread(), LOW_REALTIME_PRIORITY-1);
    report.code=8;
    __try {control();} __except(EXCEPTION_EXECUTE_HANDLER){report.code=8;}
    if(report.count)rollback();
    InterlockedExchange(&complete,1);
    PsTerminateSystemThread(STATUS_SUCCESS);
}
static void shutdown(void){
    KeSetEvent(&stop,IO_NO_INCREMENT,FALSE);
    if(thread){ZwWaitForSingleObject(thread,FALSE,NULL);ZwClose(thread);}
    if(timer)ExDeleteTimer(timer,TRUE,TRUE,NULL);
    for(int i=0;i<5;i++)if(cookies[i])PoUnregisterPowerSettingCallback(cookies[i]);
}
static NTSTATUS start(PDEVICE_OBJECT dev){
    KeInitializeEvent(&stop,NotificationEvent,FALSE);
    for(int i=0;i<5;i++){
        NTSTATUS st=PoRegisterPowerSettingCallback(dev,settings[i],changed,(PVOID)&values[i],&cookies[i]);
        if(!NT_SUCCESS(st))return st;
    }
    timer=ExAllocateTimer(NULL,NULL,EX_TIMER_HIGH_RESOLUTION);
    if(!timer)return STATUS_INSUFFICIENT_RESOURCES;
    OBJECT_ATTRIBUTES attrs;
    InitializeObjectAttributes(&attrs,NULL,OBJ_KERNEL_HANDLE,NULL,NULL);
    return PsCreateSystemThread(&thread,SYNCHRONIZE,&attrs,NULL,NULL,worker,NULL);
}
static UNICODE_STRING linkName=RTL_CONSTANT_STRING(L"\\DosDevices\\SarienCpu");
static const GUID cls={0x60ff351d,0x109c,0x49dc,{0x97,0x82,0x32,0x62,0x55,0x82,0xf1,0xcd}};
DRIVER_INITIALIZE DriverEntry;
static DRIVER_UNLOAD cleanup;
static DRIVER_DISPATCH dispatch;
static VOID cleanup(PDRIVER_OBJECT drv){
 shutdown();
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
       if(!InterlockedCompareExchange(&complete,0,0)){st=STATUS_DEVICE_NOT_READY;}else{
       RtlCopyMemory(irp->AssociatedIrp.SystemBuffer,&report,sizeof(report));
       bytes=sizeof(report);
       st=STATUS_SUCCESS;}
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
 UNICODE_STRING name=RTL_CONSTANT_STRING(L"\\Device\\SarienCpu");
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
 st=start(dev);
 if(!NT_SUCCESS(st)){cleanup(drv);return st;}
 dev->Flags &= ~DO_DEVICE_INITIALIZING;
 return STATUS_SUCCESS;
}
