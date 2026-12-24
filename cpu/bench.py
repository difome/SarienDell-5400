"""Timed 8-thread zlib benchmark on AC. Read-only SarienCpu telemetry."""
import ctypes as c
from ctypes import wintypes as w
import concurrent.futures, time, struct, statistics, sys, json, zlib, random
from pathlib import Path

k=c.WinDLL("kernel32",use_last_error=True)
k.CreateFileW.restype=w.HANDLE
k.CreateFileW.argtypes=[w.LPCWSTR,w.DWORD,w.DWORD,c.c_void_p,w.DWORD,w.DWORD,w.HANDLE]
h=k.CreateFileW(r"\\.\SarienCpu",0x80000000,0,None,3,0,None)
if h==w.HANDLE(-1).value: raise c.WinError(c.get_last_error())
buf=c.create_string_buffer(36*8)
power=c.create_string_buffer(12)
size=w.DWORD()
def read():
    if not k.GetSystemPowerStatus(power) or power.raw[0]!=1: raise RuntimeError("AC disconnected")
    if not k.DeviceIoControl(w.HANDLE(h),0x226000,None,0,buf,len(buf),c.byref(size),None) or size.value!=len(buf):
        raise c.WinError(c.get_last_error())
    v=struct.unpack("<36Q",buf.raw)
    if v[1] or v[3]!=1 or v[4]!=0 or v[17]>=80 or v[18]&3 or any((x>>8)&255!=v[2] for x in v[9:17]):
        raise RuntimeError(v[:19])
    return v

data=random.Random(2026).randbytes(16384)*16
if zlib.decompress(zlib.compress(data,6))!=data:raise ValueError()
clock=time.perf_counter
abort=False
def worker(i,start,end):
    if not k.SetThreadAffinityMask(c.c_void_p(-2),1<<i): raise c.WinError(c.get_last_error())
    if not k.SetThreadPriority(c.c_void_p(-2),-1):raise c.WinError(c.get_last_error())
    count=0
    time.sleep(max(0,start-clock()))
    begin=time.thread_time()
    while not abort and clock()<end:
        zlib.compress(data,6)
        count+=clock()<=end
    return count,time.thread_time()-begin

def run():
    global abort
    with Path(sys.argv[1]).open('x') as out:
        for r in range(3):
            ready=clock()+30
            while read()[17]>63 and clock()<ready: time.sleep(.3)
            initial=read()[17]
            if initial>68:raise RuntimeError('Too warm to start')
            with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
                start=clock()+.35
                jobs=[pool.submit(worker,i,start,start+10) for i in range(8)]
                rows=[]
                try:
                    while clock()<start+10:
                        v=read()
                        t=clock()-start
                        if t>=0 and (not rows or v[0]!=rows[-1][1][0]):rows.append((t,v))
                        time.sleep(.01)
                finally:
                    abort=True
                counts,seconds=zip(*(job.result() for job in jobs))
                abort=False
            steady=[v for t,v in rows if t>=.5]
            print('counts',counts,'samples',len(steady),flush=True)
            if min(counts)<=0 or len(steady)<60:raise RuntimeError('insufficient data')
            result=dict(run=r+1,cpuSec=sum(seconds),MiBs=sum(counts)/40,initial=initial,peak=max(v[17] for t,v in rows),
                avgC=round(statistics.mean(v[17] for v in steady),1),
                MHz=round(statistics.mean(x for v in steady for x in v[27:35])),
                flags=sorted(set(v[18] for v in steady)),limits=sorted(set(v[2] for v in steady)))
            print(result,flush=True)
            print(json.dumps(dict(result=result,rows=rows)),file=out,flush=True)
            if r<2: time.sleep(6)
try:run()
finally:k.CloseHandle(w.HANDLE(h))
