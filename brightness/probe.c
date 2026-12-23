/* One load, no device node, no IOCTLs and no persistent configuration.
 * The only output is a fixed-size value in this temporary service's own key. */
#include <ntddk.h>
#include <initguid.h>
#include <dispmprt.h>

DRIVER_INITIALIZE DriverEntry;
static DRIVER_UNLOAD Unload;
static IO_COMPLETION_ROUTINE Done;

typedef struct {
    NTSTATUS query[3], levelsStatus, currentStatus;
    ULONG count, current;
    UCHAR levels[256];
} Reading;
typedef struct {
    NTSTATUS opened;
    Reading result[3];
} Target;

static NTSTATUS Done(PDEVICE_OBJECT device, PIRP irp, PVOID context)
{
    UNREFERENCED_PARAMETER(device);
    UNREFERENCED_PARAMETER(irp);
    KeSetEvent((PKEVENT)context,IO_NO_INCREMENT,FALSE);
    return STATUS_MORE_PROCESSING_REQUIRED;
}

static NTSTATUS Query(PDEVICE_OBJECT target, const GUID *guid, USHORT version,
                      USHORT size, PINTERFACE data)
{
    KEVENT event;
    KeInitializeEvent(&event,NotificationEvent,FALSE);
    PIRP irp=IoAllocateIrp(target->StackSize,FALSE);
    if (!irp) return STATUS_INSUFFICIENT_RESOURCES;
    irp->IoStatus.Status=STATUS_NOT_SUPPORTED;
    PIO_STACK_LOCATION sp=IoGetNextIrpStackLocation(irp);
    sp->MajorFunction=IRP_MJ_PNP;
    sp->MinorFunction=IRP_MN_QUERY_INTERFACE;
    sp->Parameters.QueryInterface.InterfaceType=guid;
    sp->Parameters.QueryInterface.Size=size;
    sp->Parameters.QueryInterface.Version=version;
    sp->Parameters.QueryInterface.Interface=data;
    sp->Parameters.QueryInterface.InterfaceSpecificData=NULL;
    IoSetCompletionRoutine(irp,Done,&event,TRUE,TRUE,TRUE);
    NTSTATUS status=IoCallDriver(target,irp);
    if (status==STATUS_PENDING)
        KeWaitForSingleObject(&event,Executive,KernelMode,FALSE,NULL);
    status=irp->IoStatus.Status;
    IoFreeIrp(irp);
    return status;
}

static void Inspect(PDEVICE_OBJECT target, Reading *r, USHORT version)
{
    static const GUID *const ids[]={&GUID_DEVINTERFACE_BRIGHTNESS,
        &GUID_DEVINTERFACE_BRIGHTNESS_2,&GUID_DEVINTERFACE_BRIGHTNESS_3};
    static const USHORT sizes[]={sizeof(DXGK_BRIGHTNESS_INTERFACE),
        sizeof(DXGK_BRIGHTNESS_INTERFACE_2),sizeof(DXGK_BRIGHTNESS_INTERFACE_3)};
    union {
        INTERFACE header;
        DXGK_BRIGHTNESS_INTERFACE v1;
        DXGK_BRIGHTNESS_INTERFACE_2 v2;
        DXGK_BRIGHTNESS_INTERFACE_3 v3;
    } data={0};
    USHORT size=sizes[version-1];
    r->query[0]=Query(target,ids[version-1],version,size,&data.header);
    if (r->query[0]!=STATUS_SUCCESS) return;
    r->query[1]=data.header.Size;
    r->query[2]=data.header.Version;
    if (!data.header.InterfaceDereference) return;
    if (data.header.Size==size && data.header.Version==version && version<=2) {
        DXGK_BRIGHTNESS_GET_POSSIBLE getLevels=version==1?
            data.v1.GetPossibleBrightness:data.v2.GetPossibleBrightness;
        DXGK_BRIGHTNESS_GET get=version==1?data.v1.GetBrightness:data.v2.GetBrightness;
        UCHAR count=0,level=0;
        if (getLevels) {
            static const ULONG sizesToTry[]={103, 255, 128, 101, 256};
            for (ULONG j=0;j<RTL_NUMBER_OF(sizesToTry);j++) {
                count=0;
                ULONG limit=sizesToTry[j];
                r->levelsStatus=getLevels(data.header.Context,limit,&count,r->levels);
                if (r->levelsStatus==STATUS_SUCCESS) {
                    if (count<=limit) r->count=count;
                    else r->levelsStatus=STATUS_DATA_ERROR;
                    break;
                }
                if (r->levelsStatus!=STATUS_INVALID_PARAMETER) break;
            }
        }
        if (get) {
            r->currentStatus=get(data.header.Context,&level);
            if (r->currentStatus==STATUS_SUCCESS) r->current=level;
        }
    }
    data.header.InterfaceDereference(data.header.Context);
}

static void Probe(const GUID *kind, PCWSTR match, Target *out)
{
    PWSTR list=NULL;
    UNICODE_STRING prefix;
    RtlInitUnicodeString(&prefix,match);
    out->opened=IoGetDeviceInterfaces(kind,NULL,0,&list);
    if (!NT_SUCCESS(out->opened)) return;
    out->opened=STATUS_NOT_FOUND;
    for (PWSTR p=list; *p; p+=wcslen(p)+1) {
        UNICODE_STRING name;
        RtlInitUnicodeString(&name,p);
        if (!RtlPrefixUnicodeString(&prefix,&name,TRUE)) continue;
        PFILE_OBJECT file;
        PDEVICE_OBJECT device;
        out->opened=IoGetDeviceObjectPointer(&name,FILE_READ_ATTRIBUTES,&file,&device);
        if (NT_SUCCESS(out->opened)) {
            for (USHORT n=1;n<=3;n++) Inspect(device,&out->result[n-1],n);
            ObDereferenceObject(file);
        }
        break;
    }
    ExFreePool(list);
}

static void Unload(PDRIVER_OBJECT driver) { UNREFERENCED_PARAMETER(driver); }

NTSTATUS DriverEntry(PDRIVER_OBJECT driver, PUNICODE_STRING path)
{
    static Target output[2];
    OBJECT_ATTRIBUTES attr;
    HANDLE key;
    UNICODE_STRING value=RTL_CONSTANT_STRING(L"PanelResult");
    InitializeObjectAttributes(&attr,path,OBJ_KERNEL_HANDLE|OBJ_CASE_INSENSITIVE,NULL,NULL);
    NTSTATUS status=ZwOpenKey(&key,KEY_SET_VALUE,&attr);
    if (!NT_SUCCESS(status)) return status;
    driver->DriverUnload=Unload;
    RtlFillMemory(output,sizeof(output),0xff);
    Probe(&GUID_DEVINTERFACE_MONITOR,L"\\??\\DISPLAY#CMN14E6#",output);
    Probe(&GUID_DEVINTERFACE_DISPLAY_ADAPTER,L"\\??\\PCI#VEN_8086&DEV_3EA0&SUBSYS_22128086&",output+1);
    status=ZwSetValueKey(key,&value,0,REG_BINARY,output,sizeof(output));
    ZwClose(key);
    return status;
}
