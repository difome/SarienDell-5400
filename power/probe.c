/* Short-lived, read-only Windows power diagnostics. No EC access. */
#define _WIN32_WINNT 0x0a00
#define WIN32_LEAN_AND_MEAN
#define INITGUID
#include <windows.h>
#include <powrprof.h>
#include <cfgmgr32.h>
#include <stdio.h>
#include <string.h>

static GUID battery_interface = {0x72631e54,0x78a4,0x11d0,
    {0xbc,0xf7,0,0xaa,0,0xb7,0xb3,0x2a}};

static void snapshot(void)
{
    SYSTEM_POWER_STATUS ps;
    SYSTEM_BATTERY_STATE bs = {0};
    ULONG size=0;
    CONFIGRET cr=CM_Get_Device_Interface_List_SizeW(&size,&battery_interface,
        NULL,CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
    if (cr==CR_SUCCESS) printf("Battery interface: %s\n",size>1?"present":"none");
    else printf("Interface query failed: %lu\n",cr);
    if (GetSystemPowerStatus(&ps)) {
        printf("AC=%s batteryFlags=0x%02x charge=",
               ps.ACLineStatus==1?"online":ps.ACLineStatus==0?"offline":"unknown",
               ps.BatteryFlag);
        if (ps.BatteryLifePercent<=100) printf("%u%%\n",ps.BatteryLifePercent);
        else puts("unknown");
    } else printf("GetSystemPowerStatus failed: %lu\n",GetLastError());
    LONG st=CallNtPowerInformation(SystemBatteryState,NULL,0,&bs,sizeof bs);
    if (st!=0) printf("SystemBatteryState failed: 0x%08lx\n",(ULONG)st);
    else {
        printf("Power manager: AC=%u BatteryPresent=%u",bs.AcOnLine,bs.BatteryPresent);
        if (bs.BatteryPresent)
            printf(" Charging=%u Discharging=%u",bs.Charging,bs.Discharging);
        puts("");
    }
}

static LRESULT CALLBACK observe(HWND hwnd,UINT msg,WPARAM w,LPARAM l)
{
    if (msg==WM_POWERBROADCAST && w==PBT_POWERSETTINGCHANGE && l) {
        const POWERBROADCAST_SETTING *p=(const POWERBROADCAST_SETTING *)l;
        if (p->DataLength==sizeof(DWORD)) {
            DWORD v;
            memcpy(&v,p->Data,sizeof v);
            if (IsEqualGUID(&p->PowerSetting,&GUID_ACDC_POWER_SOURCE))
                printf("AC/DC notification: %s\n",v==0?"AC":v==1?"battery":v==2?"short-term":"unknown");
            if (IsEqualGUID(&p->PowerSetting,&GUID_BATTERY_PERCENTAGE_REMAINING)) {
                if (v<=100) printf("Charge notification: %lu%%\n",v);
                else puts("Charge notification: unknown");
            }
        }
        return TRUE;
    }
    if (msg==WM_TIMER) {PostQuitMessage(0);return 0;}
    return DefWindowProcW(hwnd,msg,w,l);
}

int main(void)
{
    WNDCLASSW wc={0};
    wc.hInstance=GetModuleHandleW(NULL);
    wc.lpfnWndProc=observe;
    wc.lpszClassName=L"SarienPowerProbe";
    if (!RegisterClassW(&wc)) return 1;
    HWND h=CreateWindowExW(0,wc.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,NULL,wc.hInstance,NULL);
    if (!h) return 2;
    snapshot();
    HPOWERNOTIFY ac=RegisterPowerSettingNotification(h,&GUID_ACDC_POWER_SOURCE,DEVICE_NOTIFY_WINDOW_HANDLE);
    HPOWERNOTIFY pct=RegisterPowerSettingNotification(h,&GUID_BATTERY_PERCENTAGE_REMAINING,DEVICE_NOTIFY_WINDOW_HANDLE);
    int rc=0;
    if (!ac || !pct || !SetTimer(h,1,4000,NULL)) {
        printf("Subscription/timer failed: %lu\n",GetLastError());
        rc=3;
    } else {
        MSG m;
        int result;
        puts("Observing for 4 seconds. Initial notifications are not transitions.");
        while ((result=GetMessageW(&m,NULL,0,0))>0) DispatchMessageW(&m);
        if (result<0) rc=4;
        KillTimer(h,1);
    }
    if (pct) UnregisterPowerSettingNotification(pct);
    if (ac) UnregisterPowerSettingNotification(ac);
    DestroyWindow(h);
    return rc;
}
