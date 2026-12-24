"""Read mode, switches and negotiation flags from ELAN configuration."""
import ctypes as c
from ctypes import wintypes as w
g=(c.c_ubyte*16)()
c.windll.hid.HidD_GetHidGuid(c.byref(g))
cfg=c.windll.cfgmgr32
count=w.ULONG()
assert cfg.CM_Get_Device_Interface_List_SizeW(c.byref(count),g,None,0)==0
paths=c.create_unicode_buffer(count.value)
assert cfg.CM_Get_Device_Interface_ListW(g,None,paths,count,0)==0
k=c.WinDLL('kernel32',use_last_error=True)
k.CreateFileW.restype=w.HANDLE
found=False
for path in paths[:].split('\0'):
    if 'hid_device_system_vhf&col02#6&' not in path.lower(): continue
    h=w.HANDLE(k.CreateFileW(path,0,3,None,3,0,None))
    if h.value==w.HANDLE(-1).value: raise c.WinError(c.get_last_error())
    try:
        attr=(c.c_ushort*6)(12)
        if not c.windll.hid.HidD_GetAttributes(h,attr) or attr[2:4]!=[0x04f3,0xd6]: continue
        found=True
        for feature in (4,5,7):
            b=(c.c_ubyte*2)(feature,0)
            if not c.windll.hid.HidD_GetFeature(h,b,2): raise c.WinError()
            print('Feature',feature,'=',b[1])
            if feature==7:
                print('Negotiation',b[1]&63,'IRQ bit',bool(b[1]&64),
                      'decoded frame bit',bool(b[1]&128),'(bits supported since 0.1.0.5)')
    finally:
        k.CloseHandle(h)
if not found:
    raise SystemExit('ELAN configuration HID unavailable')
