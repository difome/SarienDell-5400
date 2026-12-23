/* Launched once on a lid transition. Query the current position in case
 * task delivery lagged behind a quick reversal. Never wait for future changes. */
#define _WIN32_WINNT 0x0a00
#define WIN32_LEAN_AND_MEAN
#define INITGUID
#include <windows.h>
#include <string.h>
static int handled;
static LRESULT CALLBACK Receive(HWND h,UINT msg,WPARAM w,LPARAM l)
{
    if(msg==WM_TIMER){PostQuitMessage(3);return 0;}
    if(msg==WM_POWERBROADCAST && w==PBT_POWERSETTINGCHANGE && l && !handled){
        const POWERBROADCAST_SETTING *s=(const POWERBROADCAST_SETTING*)l;
        if(s->DataLength==sizeof(DWORD) && IsEqualGUID(&s->PowerSetting,&GUID_LIDSWITCH_STATE_CHANGE)){
            DWORD open;
            memcpy(&open,s->Data,sizeof open);
            if(open>1){PostQuitMessage(4);return TRUE;}
            handled=1;
            if(open)SetThreadExecutionState(ES_DISPLAY_REQUIRED);
            DefWindowProcW(h,WM_SYSCOMMAND,SC_MONITORPOWER,open?-1:2);
            PostQuitMessage(0);
            return TRUE;
        }
    }
    return DefWindowProcW(h,msg,w,l);
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR args,int show)
{
    (void)previous;(void)args;(void)show;
    WNDCLASSW wc={0};
    wc.hInstance=instance;
    wc.lpfnWndProc=Receive;
    wc.lpszClassName=L"SarienLidDisplay";
    if(!RegisterClassW(&wc))return 1;
    HWND h=CreateWindowExW(0,wc.lpszClassName,L"",0,0,0,0,0,NULL,NULL,instance,NULL);
    if(!h)return 2;
    if(!SetTimer(h,1,2500,NULL))return 3;
    HPOWERNOTIFY n=RegisterPowerSettingNotification(h,&GUID_LIDSWITCH_STATE_CHANGE,DEVICE_NOTIFY_WINDOW_HANDLE);
    if(!n)return 4;
    MSG msg={0};
    int rc;
    while((rc=GetMessageW(&msg,NULL,0,0))>0)DispatchMessageW(&msg);
    UnregisterPowerSettingNotification(n);
    DestroyWindow(h);
    return rc<0?5:(int)msg.wParam;
}
