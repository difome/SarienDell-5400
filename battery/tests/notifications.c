/* Exercise the miniclass entry points with synthetic data, no kernel calls. */
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <poclass.h>
#include <assert.h>
#include <stdio.h>
#include "../reading.h"

typedef struct { ULONG PowerState,LowCapacity,HighCapacity; } BATTERY_NOTIFY,*PBATTERY_NOTIFY;
typedef int KIRQL;
typedef struct {
    int lock;
    ULONG tag,generation,failures;
    BOOLEAN armed;
    BATTERY_NOTIFY limits;
    Sample sample;
} Pack;
static void KeAcquireSpinLock(int *lock,KIRQL *irql) {
    assert(!*lock); *lock=1; *irql=0;
}
static void KeReleaseSpinLock(int *lock,KIRQL irql) {
    assert(*lock && !irql); *lock=0;
}
#include "../callbacks.h"
int main(void)
{
    Pack p={0};
    ULONG tag=0,n;
    BATTERY_NOTIFY limits={Online,500,30000};
    BATTERY_STATUS status;
    BATTERY_INFORMATION info;
    Sample s={Online,20000,11000,40000,35000,10,11,0,12345,40*512+2*32+29};
    assert(Tag(&p,&tag)==STATUS_NO_SUCH_DEVICE && !tag);
    assert(Update(&p,1,&s));
    assert(Tag(&p,&tag)==0 && tag);
    assert(Information(&p,tag,BatteryInformation,0,NULL,0,&n)==STATUS_BUFFER_TOO_SMALL);
    assert(n==sizeof info && Information(&p,tag,BatteryInformation,0,&info,n,&n)==0);
    assert(info.FullChargedCapacity==35000 && info.CycleCount==10);
    WCHAR id[24];
    assert(Information(&p,tag,BatteryUniqueID,0,id,sizeof id,&n)==0);
    assert(!wcscmp(id,L"Sarien-BAT0-12345"));
    assert(Information(&p,tag,BatterySerialNumber,0,id,sizeof id,&n)==0);
    assert(!wcscmp(id,L"12345") && n==12);
    BATTERY_MANUFACTURE_DATE date;
    assert(Information(&p,tag,BatteryManufactureDate,0,&date,sizeof date,&n)==0);
    assert(date.Year==2020 && date.Month==2 && date.Day==29);
    s.date+=512;
    assert(!Update(&p,1,&s));
    assert(Information(&p,tag,BatteryManufactureDate,0,&date,sizeof date,&n)==STATUS_INVALID_DEVICE_REQUEST);
    assert(Arm(&p,tag,&limits)==0 && p.armed);
    assert(!Update(&p,1,&s));
    s.state=Draining;
    assert(Update(&p,1,&s) && !p.armed);
    assert(Status(&p,tag,&status)==0 && status.PowerState==Draining);
    assert(Arm(&p,tag,&limits)==0 && Disarm(&p)==0 && !p.armed);
    limits.PowerState=Draining;
    assert(Arm(&p,tag,&limits)==0);
    s.remaining=499;
    assert(Update(&p,1,&s) && !p.armed);
    assert(!Update(&p,-1,&s) && !Update(&p,-1,&s) && Update(&p,-1,&s));
    assert(Status(&p,tag,&status)==STATUS_NO_SUCH_DEVICE);
    assert(Update(&p,1,&s) && p.tag!=tag);
    assert(Arm(&p,tag,&limits)==STATUS_NO_SUCH_DEVICE);
    assert(Update(&p,0,&s) && !p.tag && !p.lock);
    puts("PASS miniclass queries, notifications, removal, stale tag and retry");
}
