#define INITGUID
#include <ntifs.h>
#include <wdmsec.h>
#include <intrin.h>
#include "adaptive.h"

typedef struct {
    U64 generation,code,limit,enabled,settings[5],requests[8];
    U64 temp,flags,busy[8],mhz[8],time;
} Report;
static Report report;
static FAST_MUTEX mutex;
static KEVENT notify;
static U64 owned[8];
static int acquired;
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
    KeSetEvent(&notify,IO_NO_INCREMENT,FALSE);
    return STATUS_SUCCESS;
}
static void read_settings(U64 *s){
    for(int i=0;i<5;i++)s[i]=(ULONG)InterlockedCompareExchange(&values[i],0,0);
}
static int match(HANDLE key,PCWSTR field,PCWSTR expected){
    UNICODE_STRING name,want;
    RtlInitUnicodeString(&name,field);
    RtlInitUnicodeString(&want,expected);
    ULONG data[80],bytes=0;
    PKEY_VALUE_PARTIAL_INFORMATION info=(PKEY_VALUE_PARTIAL_INFORMATION)data;
    NTSTATUS st=ZwQueryValueKey(key,&name,KeyValuePartialInformation,info,sizeof(data),&bytes);
    return NT_SUCCESS(st) && info->Type==REG_SZ &&
        info->DataLength==(ULONG)want.Length+2 &&
        RtlCompareMemory(info->Data,expected,info->DataLength)==info->DataLength;
}
static int supported(void){
    UNICODE_STRING path=RTL_CONSTANT_STRING(L"\\Registry\\Machine\\HARDWARE\\DESCRIPTION\\System\\BIOS");
    OBJECT_ATTRIBUTES attrs;
    HANDLE key;
    int cpu[4];
    __cpuid(cpu,0);
    if(cpu[1]!=0x756e6547 || cpu[3]!=0x49656e69 || cpu[2]!=0x6c65746e)return 0;
    __cpuid(cpu,6);
    if((cpu[0]&0x482)!=0x482)return 0;
    InitializeObjectAttributes(&attrs,&path,OBJ_KERNEL_HANDLE|OBJ_CASE_INSENSITIVE,NULL,NULL);
    if(!NT_SUCCESS(ZwOpenKey(&key,KEY_QUERY_VALUE,&attrs)))return 0;
    int valid=match(key,L"SystemManufacturer",L"Dell Inc.") &&
              match(key,L"SystemProductName",L"Sarien") &&
              match(key,L"BIOSVersion",L"Google_Sarien.12200.222.0");
    ZwClose(key);
    return valid;
}
static int initialize(void){
    U64 active=__readmsr(0x770);
    if(active>1 || KeQueryActiveProcessors()!=255)return 0;
    for(unsigned i=0;i<8;i++){
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        int ok=0;
        __try {
            U64 misc=__readmsr(0x1a0);
            ok=KeGetCurrentProcessorNumber()==i && __readmsr(0x770)==active &&
                !(misc&(1ULL<<38)) && __readmsr(0xce)==0x4043df1011200ULL &&
                __readmsr(0x1a2)==0xa640080 && valid_temp(__readmsr(0x1b1));
            if(active){
                U64 old=__readmsr(0x774);
                ok=ok && (old==0x60001601 || old==0x80001001);
            }else{
                ok=ok && misc==BASE_MISC && __readmsr(0x199)==(i?BASE_CTL:TURBO_CTL);
            }
        } __finally {KeRevertToUserAffinityThreadEx(prev);}
        if(!ok)return 0;
    }
    if(__readmsr(0x1ad)!=0x25252627)return 0;
    if(!active)__writemsr(0x770,1);
    for(unsigned i=0;i<8;i++){
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        __try {owned[i]=__readmsr(0x774);}
        __finally {KeRevertToUserAffinityThreadEx(prev);}
    }
    acquired=1;
    return 1;
}
static int apply(unsigned limit,Report *result){
    int success=1;
    for(unsigned i=0;i<8;i++){
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        int ok=0;
        __try {
            U64 value,old=__readmsr(0x774);
            U64 capabilities=__readmsr(0x771);
            if(KeGetCurrentProcessorNumber()==i && __readmsr(0x770)==1 &&
               (capabilities>>24 & 255)==1 && old==owned[i] &&
               adaptive_request(capabilities,old,limit,&value)){
                if(value!=old)__writemsr(0x774,value);
                owned[i]=value;
                result->requests[i]=__readmsr(0x774);
                ok=result->requests[i]==value;
            }
        } __except(EXCEPTION_EXECUTE_HANDLER){ok=0;}
        KeRevertToUserAffinityThreadEx(prev);
        if(!ok)success=0;
    }
    return success;
}

typedef struct {U64 time, mperf, aperf;} Counter;
static Counter last[8];
static Adaptive control;

static int observe(Report *r,unsigned *load){
    int fresh=1;
    r->temp=r->flags=0;
    for(unsigned i=0;i<8;i++){
        KAFFINITY prev=KeSetSystemAffinityThreadEx(1ULL<<i);
        int ok=0;
        __try {
            int topology[4];
            __cpuidex(topology,11,0);
            ULONGLONG stamp;
            Counter now;
            now.time=KeQueryInterruptTimePrecise(&stamp);
            now.mperf=__readmsr(0xe7);
            now.aperf=__readmsr(0xe8);
            U64 core=__readmsr(0x19c),pkg=__readmsr(0x1b1);
            U64 flags=__readmsr(0x64f)&0xffff;
            if(KeGetCurrentProcessorNumber()==i && topology[0]==1 &&
               (unsigned)topology[3]/2==i/2 && __readmsr(0x770)==1 &&
               __readmsr(0x774)==owned[i] && (core&0x80000000ULL) && (pkg&0x80000000ULL)){
                U64 dt=now.time-last[i].time, dm=now.mperf-last[i].mperf;
                U64 da=now.aperf-last[i].aperf;
                if(!last[i].time || dt<10000 || dt>4000000 || dm>dt*200 || da>dt*450){
                    fresh=0;
                    load[i]=0;
                    r->mhz[i]=0;
                }else{
                    load[i]=(unsigned)(100*dm/(180*dt));
                    r->mhz[i]=dm?1800*da/dm:0;
                }
                r->busy[i]=load[i];
                last[i]=now;
                U64 c=100-((core>>16)&127),p=100-((pkg>>16)&127);
                if(c>r->temp)r->temp=c;
                if(p>r->temp)r->temp=p;
                r->flags|=flags;
                if(!valid_temp(core)||!valid_temp(pkg))r->flags|=3;
                ok=1;
            }
        } __finally {KeRevertToUserAffinityThreadEx(prev);}
        if(!ok)return -1;
    }
    r->time=last[0].time;
    return fresh;
}
static VOID worker(PVOID arg){
    UNREFERENCED_PARAMETER(arg);
    U64 generation=0;
    Report next={0};
    unsigned priorLimit=0;
    LARGE_INTEGER delay;
    delay.QuadPart=-1000000;
    for(;;){
        KeWaitForSingleObject(&notify,Executive,KernelMode,FALSE,&delay);
        if(KeReadStateEvent(&stop))break;
        read_settings(next.settings);
        if(next.settings[0]>2 || next.settings[1]>100 || next.settings[2]>6 ||
            next.settings[3]>10000 || next.settings[4]>1) {
            if(!acquired)continue;
            next.limit=16;
        }else next.limit=policy_limit(next.settings);
        next.generation=++generation;
        next.code=1;
        __try {
            if(acquired || initialize()){
                unsigned busy[8]={0},sum=0;
                next.enabled=__readmsr(0x770);
                int status=observe(&next,busy);
                if(status>=0){
                    for(int i=0;i<8;i++)sum+=busy[i];
                    if(next.limit==22 && status && policy_ac(next.settings))
                        next.limit=adaptive_limit(&control,busy,(unsigned)next.temp,(unsigned)next.flags,22);
                    else RtlZeroMemory(&control,sizeof(control));
                    if(next.temp>=80 || (next.flags&3)){
                        control.warm=16;
                        if(next.limit>16)next.limit=16;
                    }
                    if(next.limit>22){
                        U64 current[5];
                        read_settings(current);
                        if(!policy_ac(current))next.limit=policy_limit(current);
                    }
                    if(priorLimit==next.limit || apply((unsigned)next.limit,&next)){
                        next.code=0;
                        priorLimit=(unsigned)next.limit;
                    }else next.code=2;
                    delay.QuadPart=next.settings[0]!=0?-2000000:((sum<40 && next.limit<=22)?-1000000:-250000);
                }else next.code=4;
            }
        } __except(EXCEPTION_EXECUTE_HANDLER){next.code=3;}
        if(next.code && acquired)(void)apply(16,&next);
        ExAcquireFastMutex(&mutex);
        report=next;
        ExReleaseFastMutex(&mutex);
        InterlockedExchange(&complete,1);
        if(next.code)break;
    }
    if(acquired)(void)apply(16,&next);
    PsTerminateSystemThread(STATUS_SUCCESS);
}
static void shutdown(void){
    KeSetEvent(&stop,IO_NO_INCREMENT,FALSE);
    KeSetEvent(&notify,IO_NO_INCREMENT,FALSE);
    if(thread){ZwWaitForSingleObject(thread,FALSE,NULL);ZwClose(thread);}
    for(int i=0;i<5;i++)if(cookies[i])PoUnregisterPowerSettingCallback(cookies[i]);
}
static NTSTATUS start(PDEVICE_OBJECT dev){
    ExInitializeFastMutex(&mutex);
    KeInitializeEvent(&notify,SynchronizationEvent,FALSE);
    KeInitializeEvent(&stop,NotificationEvent,FALSE);
    for(int i=0;i<5;i++){
        NTSTATUS st=PoRegisterPowerSettingCallback(dev,settings[i],changed,(PVOID)&values[i],&cookies[i]);
        if(!NT_SUCCESS(st))return st;
    }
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
       ExAcquireFastMutex(&mutex);
       RtlCopyMemory(irp->AssociatedIrp.SystemBuffer,&report,sizeof(report));
       ExReleaseFastMutex(&mutex);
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
 if(!supported())return STATUS_NOT_SUPPORTED;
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
