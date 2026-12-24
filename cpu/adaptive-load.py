from pathlib import Path
import ctypes as c, time, struct, subprocess, sys, json
from ctypes import wintypes as w
k=c.WinDLL("kernel32",use_last_error=True)
k.CreateFileW.restype=w.HANDLE
k.CreateFileW.argtypes=[w.LPCWSTR,w.DWORD,w.DWORD,c.c_void_p,w.DWORD,w.DWORD,w.HANDLE]
h=k.CreateFileW(r"\\.\SarienCpuSweep",0x80000000,0,None,3,0,None)
if h==w.HANDLE(-1).value:raise c.WinError(c.get_last_error())

buf=c.create_string_buffer(288+1100*744)
size=w.DWORD()
def ready():
    if k.DeviceIoControl(w.HANDLE(h),0x226000,None,0,buf,len(buf),c.byref(size),None):
        assert size.value==len(buf)
        return True
    if c.get_last_error()!=21: raise c.WinError(c.get_last_error())
    return False
workers=[]
start=time.monotonic()
try:
    time.sleep(.7)
    if not ready():
        t=time.monotonic()+1
        for i in range(8):
            code=f"""import time,ctypes
k=ctypes.windll.kernel32
assert k.SetThreadAffinityMask(ctypes.c_void_p(-2),{1<<i})
for begin,end,mask in [(0,3,1),(6,9,5),(12,14,3),(16,21,255)]:
    if mask & {1<<i}:
        time.sleep(max(0,{t}+begin-time.monotonic()))
        while time.monotonic()<{t}+end: sum(range(2000))
"""
            workers.append(subprocess.Popen([sys.executable,'-c',code],creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS))
        Path(sys.argv[1]+".time").write_text(str(t))
        while not ready():
            if time.monotonic()-start>107: raise TimeoutError()
            time.sleep(.1)
    Path(sys.argv[1]).write_bytes(buf.raw)
finally:
    k.CloseHandle(w.HANDLE(h))
    for p in workers:
        if p.poll() is None:p.terminate()
        p.wait()
print("elapsed",round(time.monotonic()-start,2),"workers",[p.returncode for p in workers])
