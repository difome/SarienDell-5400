from pathlib import Path
if not __debug__: raise SystemExit("Do not disable safety checks")
import ctypes as c, time, struct, subprocess, sys, json
from ctypes import wintypes as w
k=c.WinDLL("kernel32",use_last_error=True)
k.CreateFileW.restype=w.HANDLE
k.CreateFileW.argtypes=[w.LPCWSTR,w.DWORD,w.DWORD,c.c_void_p,w.DWORD,w.DWORD,w.HANDLE]
h=k.CreateFileW(r"\\.\SarienCpu",0x80000000,0,None,3,0,None)
if h==w.HANDLE(-1).value:raise c.WinError(c.get_last_error())

buf=c.create_string_buffer(36*8)
size=w.DWORD()
def read():
    if not k.DeviceIoControl(w.HANDLE(h),0x226000,None,0,buf,len(buf),c.byref(size),None):
        raise c.WinError(c.get_last_error())
    assert size.value==len(buf)
    row=struct.unpack("<36Q",buf.raw)
    assert row[1]==0 and row[3]==1 and row[4]==0 and row[17]<80 and not row[18]&3,row
    assert all(((v>>8)&255)==row[2] for v in row[9:17])
    return row
workers=[]
start=time.monotonic()
try:
    time.sleep(.7)
    if read():
        t=time.monotonic()+1
        for i in range(8):
            code=f"""import time,ctypes
k=ctypes.windll.kernel32
assert k.SetThreadAffinityMask(ctypes.c_void_p(-2),{1<<i})
for begin,end,mask in [(0,4,1),(7,11,5),(14,17,3),(18,20,1),(20,29,255)]:
    if mask & {1<<i}:
        time.sleep(max(0,{t}+begin-time.monotonic()))
        while time.monotonic()<{t}+end: sum(range(2000))
"""
            workers.append(subprocess.Popen([sys.executable,'-c',code],creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS))
        rows=[]
        with open(sys.argv[1],"x") as f:
            while time.monotonic()-t<31:
                r=read()
                if not rows or rows[-1][1]!=r[0]:
                    out=[round(time.monotonic()-t,4),*r]
                    rows.append(out)
                    print(json.dumps(out),file=f)
                time.sleep(.01)
finally:
    k.CloseHandle(w.HANDLE(h))
    for p in workers:
        if p.poll() is None:p.terminate()
        p.wait()
print("elapsed",round(time.monotonic()-start,2),"workers",[p.returncode for p in workers])


assert all(p.returncode==0 for p in workers)
for a,b,cores in [(0,4,[0]),(7,11,[0,2]),(14,17,[0,1]),(18,20,[0]),(20,29,list(range(8)))]:
    phase=[r[1:] for r in rows if a+.2<r[0]<b-.05]
    assert len(phase)>5
    clocks=[r[i+27] for r in phase for i in cores]
    print(a,b,len(phase),'limit',max(r[2] for r in phase),'mean',sum(clocks)//len(clocks),'peak',max(clocks),'max C',max(r[17] for r in phase))
    if a==20:assert all(r[2]<=30 for r in phase)
