#include "SarienI8042.h"

/* Keyboard plus a 16-bit Consumer Control usage for Chromebook action keys. */
static UCHAR g_ReportDescriptor[] = {
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x06,       /* Usage (Keyboard) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, SARIEN_KEYBOARD_REPORT_ID, /*   Report ID */
    0x05, 0x07,       /*   Usage Page (Keyboard) */
    0x19, 0xE0,       /*   Usage Minimum (Left Control) */
    0x29, 0xE7,       /*   Usage Maximum (Right GUI) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x25, 0x01,       /*   Logical Maximum (1) */
    0x75, 0x01,       /*   Report Size (1) */
    0x95, 0x08,       /*   Report Count (8) */
    0x81, 0x02,       /*   Input (Data, Variable, Absolute) */
    0x95, 0x01,       /*   Report Count (1) */
    0x75, 0x08,       /*   Report Size (8) */
    0x81, 0x01,       /*   Input (Constant) */
    0x95, MaxHeld,    /*   Report Count */
    0x75, 0x08,       /*   Report Size (8) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x25, 0x73,       /*   Logical Maximum (115) */
    0x05, 0x07,       /*   Usage Page (Keyboard) */
    0x19, 0x00,       /*   Usage Minimum (0) */
    0x29, 0x73,       /*   Usage Maximum (115) */
    0x81, 0x00,       /*   Input (Data, Array, Absolute) */
    0xC0,             /* End Collection */

    0x05, 0x0C,       /* Usage Page (Consumer) */
    0x09, 0x01,       /* Usage (Consumer Control) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, SARIEN_CONSUMER_REPORT_ID, /*   Report ID */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x26, 0xFF, 0x02, /*   Logical Maximum (0x2ff) */
    0x19, 0x00,       /*   Usage Minimum (0) */
    0x2A, 0xFF, 0x02, /*   Usage Maximum (0x2ff) */
    0x75, 0x10,       /*   Report Size (16) */
    0x95, 0x01,       /*   Report Count (1) */
    0x81, 0x00,       /*   Input (Data, Array, Absolute) */
    0xC0,             /* End Collection */
    /* Separate vendor feature, no key data or input injection. */
    0x06,0x31,0xff, 0x09,0x01, 0xa1,0x01, 0x85,0x03,
    0x09,0x02, 0x15,0x00, 0x25,0x01, 0x75,0x08, 0x95,0x01,
    0xb1,0x02, 0xc0
};

static EVT_VHF_ASYNC_OPERATION setMode;
static EVT_VHF_ASYNC_OPERATION getMode;

static BOOLEAN isModePacket(PHID_XFER_PACKET p)
{
    return p && p->reportId==3 && p->reportBufferLen==2 && p->reportBuffer;
}

static VOID setMode(PVOID client,VHFOPERATIONHANDLE op,PVOID unused,PHID_XFER_PACKET p)
{
    PDEVICE_CONTEXT ctx=(PDEVICE_CONTEXT)client;
    NTSTATUS status=STATUS_INVALID_PARAMETER;
    UNREFERENCED_PARAMETER(unused);
    if (isModePacket(p) && p->reportBuffer[0]==3 && p->reportBuffer[1]<=1) {
        InterlockedExchange(&ctx->mode,(LONG)p->reportBuffer[1]);
        status=STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(op,status);
}

static VOID getMode(PVOID client,VHFOPERATIONHANDLE op,PVOID unused,PHID_XFER_PACKET p)
{
    PDEVICE_CONTEXT ctx=(PDEVICE_CONTEXT)client;
    NTSTATUS status=STATUS_INVALID_PARAMETER;
    UNREFERENCED_PARAMETER(unused);
    if (isModePacket(p)) {
        p->reportBuffer[0]=3;
        p->reportBuffer[1]=(Byte)InterlockedCompareExchange(&ctx->mode,0,0);
        status=STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(op,status);
}

static BOOLEAN
SarienWaitForInputEmpty(VOID)
{
    ULONG attempt;

    for (attempt = 0; attempt < 2000; ++attempt) {
        if ((READ_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_STATUS_PORT) &
            I8042_STATUS_INPUT_FULL) == 0) {
            return TRUE;
        }
        KeStallExecutionProcessor(50);
    }
    return FALSE;
}

static BOOLEAN
SarienReadControllerByte(_Out_ PUCHAR commandByte)
{
    ULONG attempt;

    *commandByte = 0;

    /* Remove stale output before asking for a controller response. */
    for (attempt = 0; attempt < 32; ++attempt) {
        UCHAR status = READ_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_STATUS_PORT);
        if ((status & I8042_STATUS_OUTPUT_FULL) == 0) break;
        if (status & I8042_STATUS_AUX_DATA) return FALSE;
        (void)READ_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_DATA_PORT);
    }

    if (attempt == 32 || !SarienWaitForInputEmpty()) return FALSE;
    WRITE_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_STATUS_PORT,
        I8042_COMMAND_READ_BYTE);

    for (attempt = 0; attempt < 2000; ++attempt) {
        UCHAR status = READ_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_STATUS_PORT);
        if ((status & I8042_STATUS_OUTPUT_FULL) != 0) {
            UCHAR value = READ_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_DATA_PORT);
            if ((status & I8042_STATUS_AUX_DATA) == 0) {
                *commandByte = value;
                return TRUE;
            }
        }
        KeStallExecutionProcessor(50);
    }
    return FALSE;
}

static BOOLEAN
SarienWriteControllerByte(_In_ UCHAR commandByte)
{
    if (!SarienWaitForInputEmpty()) return FALSE;
    WRITE_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_STATUS_PORT,
        I8042_COMMAND_WRITE_BYTE);
    if (!SarienWaitForInputEmpty()) return FALSE;
    WRITE_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_DATA_PORT, commandByte);
    return SarienWaitForInputEmpty();
}

static BOOLEAN
SarienSendKeyboardCommand(_In_ UCHAR command)
{
    ULONG attempt;
    ULONG retry;

    for (retry = 0; retry < 2; ++retry) {
        if (!SarienWaitForInputEmpty()) return FALSE;
        WRITE_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_DATA_PORT, command);

        for (attempt = 0; attempt < 2000; ++attempt) {
            UCHAR status = READ_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_STATUS_PORT);
            if ((status & I8042_STATUS_OUTPUT_FULL) != 0) {
                UCHAR response = READ_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_DATA_PORT);
                if ((status & I8042_STATUS_AUX_DATA) != 0) continue;
                if (response == AT_KEYBOARD_ACK) return TRUE;
                if (response == AT_KEYBOARD_RESEND) break;
            }
            KeStallExecutionProcessor(50);
        }
    }
    return FALSE;
}

/* The root device has no IRQ resource. Never race another instance. */
static volatile LONG claimed;

static int sendReport(void *arg, Byte *bytes, unsigned length)
{
    PDEVICE_CONTEXT ctx = (PDEVICE_CONTEXT)arg;
    HID_XFER_PACKET report = {0};
    report.reportId = bytes[0];
    report.reportBuffer = bytes;
    report.reportBufferLen = length;
    return NT_SUCCESS(VhfReadReportSubmit(ctx->VhfHandle, &report));
}

static void stopController(PDEVICE_CONTEXT ctx)
{
    if (!ctx->owner) return;
    KIRQL old;
    KeAcquireSpinLock(&ctx->armLock,&old);
    ctx->polling=FALSE;
    KeReleaseSpinLock(&ctx->armLock,old);
    WdfTimerStop(ctx->PollTimer, TRUE);
    clearKeys(&ctx->keys);
    (void)publish(&ctx->keys, sendReport, ctx);
    if (ctx->restore && !SarienWriteControllerByte(ctx->original)) {
        KdPrintEx((DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL,
            "SarienI8042: controller restore failed\n"));
    }
    ctx->restore = ctx->owner = FALSE;
    InterlockedExchange(&claimed,0);
}

NTSTATUS
SarienEvtDeviceD0Entry(WDFDEVICE device, WDF_POWER_DEVICE_STATE previous)
{
    PDEVICE_CONTEXT ctx = SarienGetContext(device);
    UCHAR control;
    UNREFERENCED_PARAMETER(previous);
    if (InterlockedCompareExchange(&claimed,1,0)) return STATUS_DEVICE_BUSY;
    ctx->owner = TRUE;
    clearKeys(&ctx->keys);
    if (!SarienReadControllerByte(&ctx->original)) goto failed;
    control = (UCHAR)((ctx->original | I8042_COMMAND_BYTE_TRANSLATE |
               I8042_COMMAND_BYTE_AUX_DISABLED) &
              ~(I8042_COMMAND_BYTE_KEYBOARD_IRQ | I8042_COMMAND_BYTE_KEYBOARD_DISABLED));
    ctx->restore = TRUE;
    if (!SarienWriteControllerByte(control) ||
        !SarienSendKeyboardCommand(AT_KEYBOARD_ENABLE_SCANNING) ||
        !SarienSendKeyboardCommand(AT_KEYBOARD_SET_TYPEMATIC) ||
        !SarienSendKeyboardCommand(0)) goto failed;
    ctx->keys.fastUntil=KeQueryInterruptTime()/10000+TailMs;
    ctx->polling=TRUE;
    WdfTimerStart(ctx->PollTimer,WDF_REL_TIMEOUT_IN_MS(ActivePollMs));
    return STATUS_SUCCESS;
failed:
    stopController(ctx);
    return STATUS_DEVICE_CONFIGURATION_ERROR;
}

NTSTATUS
SarienEvtDeviceD0Exit(WDFDEVICE device, WDF_POWER_DEVICE_STATE target)
{
    UNREFERENCED_PARAMETER(target);
    stopController(SarienGetContext(device));
    return STATUS_SUCCESS;
}

VOID
SarienEvtPollTimer(WDFTIMER timer)
{
    PDEVICE_CONTEXT ctx = SarienGetContext(WdfTimerGetParentObject(timer));
    unsigned count;
    Tick now = KeQueryInterruptTime()/10000;
    (void)serviceDue(&ctx->keys,now,sendReport,ctx);
    for (count=0;count<64;count++) {
        UCHAR status = READ_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_STATUS_PORT);
        UCHAR b;
        if (!(status & I8042_STATUS_OUTPUT_FULL)) break;
        b = READ_PORT_UCHAR((PUCHAR)(ULONG_PTR)I8042_DATA_PORT);
        if (status & I8042_STATUS_AUX_DATA) continue;
        ctx->keys.fastUntil=now+TailMs;
        ctx->keys.functionFirst=(Byte)InterlockedCompareExchange(&ctx->mode,0,0);
        if (status & 0xc0) clearKeys(&ctx->keys); /* parity or timeout */
        else receive(&ctx->keys,b,now);
        if (!publish(&ctx->keys,sendReport,ctx)) break;
    }
    /* Serialize the final rearm against D0 exit. Stop waits outside the lock. */
    unsigned delay=pollDelay(&ctx->keys,now);
    KIRQL old;
    KeAcquireSpinLock(&ctx->armLock,&old);
    if (ctx->polling) WdfTimerStart(timer,WDF_REL_TIMEOUT_IN_MS(delay));
    KeReleaseSpinLock(&ctx->armLock,old);
}

VOID
SarienEvtDeviceCleanup(_In_ WDFOBJECT object)
{
    PDEVICE_CONTEXT context = SarienGetContext(object);
    stopController(context);
    if (context->VhfHandle != NULL) {
        VhfDelete(context->VhfHandle, TRUE);
        context->VhfHandle = NULL;
    }
}

NTSTATUS
SarienEvtDeviceAdd(_In_ WDFDRIVER driver, _Inout_ PWDFDEVICE_INIT deviceInit)
{
    WDF_OBJECT_ATTRIBUTES attributes;
    WDF_PNPPOWER_EVENT_CALLBACKS powerCallbacks;
    WDF_TIMER_CONFIG timerConfig;
    WDF_OBJECT_ATTRIBUTES timerAttributes;
    VHF_CONFIG vhfConfig;
    WDFDEVICE device;
    PDEVICE_CONTEXT context;
    NTSTATUS status;

    WDFKEY parameters;
    ULONG first=0;
    DECLARE_CONST_UNICODE_STRING(setting,L"FunctionFirst");

    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&powerCallbacks);
    powerCallbacks.EvtDeviceD0Entry = SarienEvtDeviceD0Entry;
    powerCallbacks.EvtDeviceD0Exit = SarienEvtDeviceD0Exit;
    WdfDeviceInitSetPnpPowerEventCallbacks(deviceInit, &powerCallbacks);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attributes, DEVICE_CONTEXT);
    attributes.ExecutionLevel = WdfExecutionLevelPassive;
    attributes.EvtCleanupCallback = SarienEvtDeviceCleanup;
    status = WdfDeviceCreate(&deviceInit, &attributes, &device);
    if (!NT_SUCCESS(status)) return status;

    context = SarienGetContext(device);
    RtlZeroMemory(context, sizeof(*context));
    KeInitializeSpinLock(&context->armLock);
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(driver,KEY_QUERY_VALUE,
                   WDF_NO_OBJECT_ATTRIBUTES,&parameters))) {
        if (NT_SUCCESS(WdfRegistryQueryULong(parameters,&setting,&first)) && first==1)
            context->mode=1;
        WdfRegistryClose(parameters);
    }

    VHF_CONFIG_INIT(&vhfConfig, WdfDeviceWdmGetDeviceObject(device),
        sizeof(g_ReportDescriptor), g_ReportDescriptor);
    vhfConfig.VendorID = 0x18D1;  /* Google */
    vhfConfig.ProductID = 0x5023; /* Project-local identifier */
    vhfConfig.VersionNumber = 0x0002;
    vhfConfig.VhfClientContext = context;
    vhfConfig.EvtVhfAsyncOperationGetFeature = getMode;
    vhfConfig.EvtVhfAsyncOperationSetFeature = setMode;
    status = VhfCreate(&vhfConfig, &context->VhfHandle);
    if (!NT_SUCCESS(status)) return status;

    WDF_TIMER_CONFIG_INIT(&timerConfig, SarienEvtPollTimer);
    timerConfig.UseHighResolutionTimer = WdfTrue;
    timerConfig.AutomaticSerialization = FALSE;
    WDF_OBJECT_ATTRIBUTES_INIT(&timerAttributes);
    timerAttributes.ExecutionLevel = WdfExecutionLevelDispatch;
    timerAttributes.ParentObject = device;
    status = WdfTimerCreate(&timerConfig, &timerAttributes, &context->PollTimer);
    if (!NT_SUCCESS(status)) return status;

    status = VhfStart(context->VhfHandle);
    if (!NT_SUCCESS(status)) return status;

    return STATUS_SUCCESS;
}

NTSTATUS
DriverEntry(_In_ PDRIVER_OBJECT driverObject, _In_ PUNICODE_STRING registryPath)
{
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config, SarienEvtDeviceAdd);
    return WdfDriverCreate(driverObject, registryPath,
        WDF_NO_OBJECT_ATTRIBUTES, &config, WDF_NO_HANDLE);
}
