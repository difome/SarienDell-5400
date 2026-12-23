#pragma once
static BOOLEAN Update(Pack *p,int valid,const Sample *s)
{
    KIRQL irql;
    BOOLEAN changed=FALSE;
    KeAcquireSpinLock(&p->lock,&irql);
    if (valid>=0) p->failures=0;
    else if (p->failures<3) p->failures++;
    if (valid==1) {
        if (!p->tag || p->sample.design!=s->design || p->sample.full!=s->full ||
            p->sample.serial!=s->serial) {
            if (++p->generation==0) ++p->generation;
            p->tag=p->generation;
            changed=TRUE;
        }
        if (p->sample.state!=s->state || p->sample.remaining!=s->remaining)
            changed=TRUE;
        if (p->armed && (s->state!=p->limits.PowerState ||
            s->remaining<p->limits.LowCapacity || s->remaining>p->limits.HighCapacity)) {
            p->armed=FALSE;
            changed=TRUE;
        }
        p->sample=*s;
    } else if (valid==0 || p->failures>=3) {
        changed=p->tag!=0;
        p->tag=0;
        p->armed=FALSE;
    }
    KeReleaseSpinLock(&p->lock,irql);
    return changed;
}

static ULONG Snapshot(Pack *p,Sample *s)
{
    KIRQL irql;
    KeAcquireSpinLock(&p->lock,&irql);
    ULONG tag=p->tag;
    *s=p->sample;
    KeReleaseSpinLock(&p->lock,irql);
    return tag;
}

NTSTATUS Tag(PVOID context,PULONG tag)
{
    Sample s;
    *tag=Snapshot(context,&s);
    return *tag?STATUS_SUCCESS:STATUS_NO_SUCH_DEVICE;
}

NTSTATUS Status(PVOID context,ULONG tag,PBATTERY_STATUS out)
{
    Sample s;
    if (!tag || tag!=Snapshot(context,&s)) return STATUS_NO_SUCH_DEVICE;
    out->PowerState=s.state;
    out->Capacity=s.remaining;
    out->Voltage=s.voltage;
    out->Rate=s.rate;
    return STATUS_SUCCESS;
}

NTSTATUS Information(PVOID context,ULONG tag,BATTERY_QUERY_INFORMATION_LEVEL level,
                     LONG atRate,PVOID buffer,ULONG size,PULONG used)
{
    *used=0;
    Sample s;
    if (!tag || tag!=Snapshot(context,&s)) return STATUS_NO_SUCH_DEVICE;
    BATTERY_INFORMATION info={0};
    BATTERY_REPORTING_SCALE scale={0};
    BATTERY_MANUFACTURE_DATE date={0};
    ULONG seconds;
    const void *data;
    ULONG len;
    static const WCHAR name[]=L"Sarien BAT0";
    WCHAR id[24]={0};
    switch (level) {
    case BatteryInformation:
        info.Capabilities=BATTERY_SYSTEM_BATTERY;
        info.Technology=1;
        RtlCopyMemory(info.Chemistry,"LION",4);
        info.DesignedCapacity=s.design;
        info.FullChargedCapacity=s.full;
        info.DefaultAlert1=s.full/10;
        info.DefaultAlert2=s.full*3/100;
        info.CycleCount=s.cycles;
        data=&info; len=sizeof info; break;
    case BatteryGranularityInformation:
        scale.Granularity=s.step;
        scale.Capacity=s.full;
        data=&scale; len=sizeof scale; break;
    case BatteryEstimatedTime:
        seconds=seconds_left(&s,atRate);
        data=&seconds; len=sizeof seconds; break;
    case BatteryDeviceName:
        data=name; len=sizeof name; break;
    case BatteryManufactureDate: {
        /* Smart Battery Data 1.1, ManufactureDate (0x1b). */
        static const UCHAR days[]={0,31,28,31,30,31,30,31,31,30,31,30,31};
        date.Day=(UCHAR)(s.date&31);
        date.Month=(UCHAR)((s.date>>5)&15);
        date.Year=(USHORT)(1980+(s.date>>9));
        if (!date.Month || date.Month>12 || !date.Day) return STATUS_INVALID_DEVICE_REQUEST;
        int leap=(date.Year%4==0 && (date.Year%100!=0 || date.Year%400==0));
        if (date.Day>days[date.Month]+(date.Month==2 && leap)) return STATUS_INVALID_DEVICE_REQUEST;
        data=&date; len=sizeof date; break;
    }
    case BatteryManufactureName:
        /* No manufacturer string without selecting the EC string bank. */
        data=id; len=sizeof(WCHAR); break;
    case BatteryUniqueID:
    case BatterySerialNumber: {
        unsigned pos=RTL_NUMBER_OF(id)-1;
        Word serial=s.serial;
        while (serial) {
            id[--pos]=(WCHAR)(L'0'+serial%10);
            serial/=10;
        }
        if (level==BatteryUniqueID && s.serial) {
            static const WCHAR prefix[]=L"Sarien-BAT0-";
            pos-=RTL_NUMBER_OF(prefix)-1;
            RtlCopyMemory(id+pos,prefix,sizeof prefix-sizeof(WCHAR));
        }
        data=id+pos;
        len=(ULONG)(sizeof id-pos*sizeof(WCHAR));
        break;
    }
    default: return STATUS_INVALID_DEVICE_REQUEST;
    }
    *used=len;
    if (size<len || !buffer) return STATUS_BUFFER_TOO_SMALL;
    RtlCopyMemory(buffer,data,len);
    return STATUS_SUCCESS;
}

NTSTATUS SetInfo(PVOID context,ULONG tag,BATTERY_SET_INFORMATION_LEVEL level,PVOID buffer)
{
    UNREFERENCED_PARAMETER(context); UNREFERENCED_PARAMETER(tag);
    UNREFERENCED_PARAMETER(level); UNREFERENCED_PARAMETER(buffer);
    return STATUS_NOT_SUPPORTED;
}

NTSTATUS Arm(PVOID context,ULONG tag,PBATTERY_NOTIFY limits)
{
    Pack *p=context;
    KIRQL irql;
    if (!limits) return STATUS_INVALID_PARAMETER;
    KeAcquireSpinLock(&p->lock,&irql);
    BOOLEAN valid=tag && tag==p->tag;
    if (valid) {
        p->limits=*limits;
        p->armed=TRUE;
    }
    KeReleaseSpinLock(&p->lock,irql);
    return valid?STATUS_SUCCESS:STATUS_NO_SUCH_DEVICE;
}

NTSTATUS Disarm(PVOID context)
{
    Pack *p=context;
    KIRQL irql;
    KeAcquireSpinLock(&p->lock,&irql);
    p->armed=FALSE;
    KeReleaseSpinLock(&p->lock,irql);
    return STATUS_SUCCESS;
}
