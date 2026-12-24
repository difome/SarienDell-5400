#define INITGUID
#include <ntifs.h>
#include <wdmsec.h>
#include <intrin.h>
#include "adaptive.h"
static Adaptive policy;
typedef struct {
    U64 time, mperf, aperf, core, package, flags, request, caps, status, energy;
} Reading;
typedef struct {
    Reading cpu[8];
    U64 settings[5], state[8];
} Frame;

#define FRAMES 1100
typedef struct {
    U64 code, verified, count, failure, original[8][2], final[8][2];
    Frame rows[FRAMES];

} Report;
static Report report;

static KEVENT stop;
static HANDLE thread;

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
    return !KeReadStateEvent(&stop) && policy_ac(s);
}
static int pause_ms(LONG ms){
    LARGE_INTEGER delay;
    delay.QuadPart=-10000LL*ms;
    return KeWaitForSingleObject(&stop,Executive,KernelMode,FALSE,&delay)==STATUS_TIMEOUT;
}
static U64 owned[8];
static int acquired;
static int preflight(void){
    for(unsigned i=0;i<8;i++){
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        int ok=0;
        __try {
            int cp[4];
            __cpuid(cp,6);
            ok=KeGetCurrentProcessorNumber()==i && (cp[0]&0x482)==0x482 && (cp[2]&1)
              && __readmsr(0x770)==1 && __readmsr(0x774)==0x80001001
              && (__readmsr(0x771)&255)>=39 && __readmsr(0x1ad)==0x25252627
              && __readmsr(0x610)==0x1819800dd8078ULL && __readmsr(0xce)==0x4043df1011200ULL
              && __readmsr(0x1a2)==0xa640080 && valid_temp(__readmsr(0x19c))
              && valid_temp(__readmsr(0x1b1)) && ((__readmsr(0x1b1)>>16)&127)>=35
              && !(__readmsr(0x64f)&3);
        } __except(EXCEPTION_EXECUTE_HANDLER){ok=0;}
        KeRevertToUserAffinityThreadEx(prev);
        if(!ok){report.failure=i;return 0;}
    }
    return allowed();
}
static int capture(Frame *f){
    int acceptable=1;
    read_settings(f->settings);
    for(unsigned i=0;i<8;i++){
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        Reading *r=&f->cpu[i];
        __try {
            ULONGLONG ticks;
            r->time=KeQueryInterruptTimePrecise(&ticks);
            r->mperf=__readmsr(0xe7);
            r->aperf=__readmsr(0xe8);
            r->core=__readmsr(0x19c);
            r->package=__readmsr(0x1b1);
            r->flags=__readmsr(0x64f);
            r->status=__readmsr(0x198);
            r->energy=__readmsr(0x611);
            f->state[i]=__readmsr(0x770);
            if(f->state[i]==1){
                r->caps=__readmsr(0x771);
                r->request=__readmsr(0x774);
            }
            if(KeGetCurrentProcessorNumber()!=i || f->state[i]!=1 || (r->flags&3) ||
               !valid_temp(r->core) || !valid_temp(r->package) ||
               (acquired && owned[i]!=r->request))acceptable=0;
        } __except(EXCEPTION_EXECUTE_HANDLER){acceptable=0;}
        KeRevertToUserAffinityThreadEx(prev);
    }
    return acceptable && allowed();
}
static int configure(unsigned ceiling){
    int success=1;
    for(unsigned i=0;i<8;i++){
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        int ok=0;
        __try {
            U64 desired, prior=__readmsr(0x774);
            if(KeGetCurrentProcessorNumber()==i && owned[i]==prior &&
               __readmsr(0x770)==1 && (ceiling==16 || allowed()) &&
               adaptive_request(__readmsr(0x771),prior,ceiling,&desired)){
                if(prior!=desired)__writemsr(0x774,desired);
                owned[i]=desired;
                ok=__readmsr(0x774)==desired;
            }
        } __except(EXCEPTION_EXECUTE_HANDLER){ok=0;}
        KeRevertToUserAffinityThreadEx(prev);
        if(!ok){success=0;report.failure=i;if(ceiling>16)break;}
    }
    return success;
}
static void control(void){
    for(int i=0;i<20 && !allowed();i++)if(!pause_ms(50))return;
    if(!allowed()){report.code=1;return;}
    if(!preflight()){report.code=2;return;}
    int ready=capture(&report.rows[0]);
    report.count=1;
    for(unsigned i=0;i<8;i++){
        Reading *r=&report.rows[0].cpu[i];
        report.original[i][0]=r->caps;
        report.original[i][1]=owned[i]=r->request;
    }
    acquired=1;
    if(!ready || !configure(22)){report.code=3;return;}
    unsigned ceiling=22;
    for(unsigned j=1;j<FRAMES;j++){
        if(!pause_ms(25)){report.code=4;return;}
        Frame *f=&report.rows[j];
        report.count=j+1;
        if(!capture(f)){report.code=5;return;}
        U64 elapsed=f->cpu[0].time-report.rows[0].cpu[0].time;
        if(elapsed>250000000ULL)break;
        unsigned busy[8],temp=0,flags=0;
        for(int k=0;k<8;k++){
            Reading *r=&f->cpu[k],*p=&(f-1)->cpu[k];
            U64 dt=r->time-p->time,dm=r->mperf-p->mperf;
            if(dt<1000 || dt>2500000 || dm>dt*200){report.code=10;return;}
            busy[k]=(unsigned)(dm*100/(180*dt));
            unsigned c=100-((unsigned)(r->core>>16)&127);
            unsigned pkg=100-((unsigned)(r->package>>16)&127);
            if(c>temp)temp=c;
            if(pkg>temp)temp=pkg;
            flags|=(unsigned)r->flags;
        }
        unsigned next=adaptive_limit(&policy,busy,temp,flags,policy_limit(f->settings));
        if(ceiling!=next){
            ceiling=next;
            if(!configure(ceiling)){report.code=6;return;}
        }
    }
    report.code=0;
}
static VOID worker(PVOID arg){
    UNREFERENCED_PARAMETER(arg);
    report.code=8;
    __try {control();} __except(EXCEPTION_EXECUTE_HANDLER){report.code=8;}
    if(acquired){
        if(!configure(16) && !configure(16))report.code=9;
        Frame last={0};
        (void)capture(&last);
        report.verified=1;
        for(unsigned i=0;i<8;i++){
            report.final[i][0]=last.state[i];
            report.final[i][1]=last.cpu[i].request;
            if(last.state[i]!=1 || !owned[i] || last.cpu[i].request!=0x80001001)report.verified=0;
        }
    }
    InterlockedExchange(&complete,1);
    PsTerminateSystemThread(STATUS_SUCCESS);
}
static void shutdown(void){
    KeSetEvent(&stop,IO_NO_INCREMENT,FALSE);
    if(thread){ZwWaitForSingleObject(thread,FALSE,NULL);ZwClose(thread);}
    for(int i=0;i<5;i++)if(cookies[i])PoUnregisterPowerSettingCallback(cookies[i]);
}
static NTSTATUS start(PDEVICE_OBJECT dev){
    KeInitializeEvent(&stop,NotificationEvent,FALSE);
    for(int i=0;i<5;i++){
        NTSTATUS st=PoRegisterPowerSettingCallback(dev,settings[i],changed,(PVOID)&values[i],&cookies[i]);
        if(!NT_SUCCESS(st))return st;
    }
    OBJECT_ATTRIBUTES attrs;
    InitializeObjectAttributes(&attrs,NULL,OBJ_KERNEL_HANDLE,NULL,NULL);
    return PsCreateSystemThread(&thread,SYNCHRONIZE,&attrs,NULL,NULL,worker,NULL);
}
static UNICODE_STRING linkName=RTL_CONSTANT_STRING(L"\\DosDevices\\SarienCpuSweep");
static const GUID cls={0xf2b148a3,0x109c,0x49dc,{0x97,0x82,0x32,0x62,0x55,0x82,0xf1,0xcd}};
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
 UNICODE_STRING name=RTL_CONSTANT_STRING(L"\\Device\\SarienCpuSweep");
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
