import ctypes as c, time, struct, sys
from ctypes import wintypes as w
k=c.WinDLL("kernel32",use_last_error=True)
k.CreateFileW.restype=w.HANDLE
k.CreateFileW.argtypes=[w.LPCWSTR,w.DWORD,w.DWORD,c.c_void_p,w.DWORD,w.DWORD,w.HANDLE]
h=k.CreateFileW(r"\\.\SarienCpu",0x80000000,0,None,3,0,None)
if h==w.HANDLE(-1).value:raise c.WinError(c.get_last_error())


buf=c.create_string_buffer(36*8)
size=w.DWORD()
try:
    for _ in range(50):
        if k.DeviceIoControl(w.HANDLE(h),0x226000,None,0,buf,len(buf),c.byref(size),None):
            break
        if c.get_last_error()!=21: raise c.WinError(c.get_last_error())
        time.sleep(.1)
    if size.value!=len(buf):sys.exit("No power policy result")
    values=struct.unpack("<36Q",buf.raw)
    result=values[:17]
    print("Temperature C, flags, MHz",values[17],hex(values[18]),values[27:35])
    generation,code,limit,enabled=result[:4]
    print("generation, status, limit, HWP",result[:4])
    print("AC/DC, max %, boost, MHz limit, saver",result[4:9])
    print("requests",[hex(v) for v in result[9:]])
    if code or enabled!=1 or not 1<=limit<=39 or any(((v>>8)&255)!=limit for v in result[9:]):
        sys.exit("Unexpected HWP configuration")
    if "--ac" in sys.argv and (limit<22 or result[4]!=0):
        sys.exit("AC profile not applied")
finally:
    k.CloseHandle(w.HANDLE(h))
