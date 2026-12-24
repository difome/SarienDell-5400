"""Export recorded MSR intervals. Does not access hardware."""
import csv
from pathlib import Path
import struct
from functools import reduce
from operator import or_

base=Path(__file__).resolve().parents[1]/"build/cpu"
with (base/"all-core.csv").open("w",newline="",encoding="utf-8") as out:
    w=csv.writer(out)
    w.writerow(["run","elapsed_ms","request","interval_ms","busy_pct","avg_MHz","min_thread_MHz","max_thread_MHz","max_core_C","pkg_C","pkg_W","active_limit_bits","thermal_status","transition"])
    for path in sorted(base.glob("sweep*.bin")):
        data=path.read_bytes()
        code,ok,n,err=struct.unpack_from("<4Q",data)
        if not n:continue
        assert ok and code in (0,5)
        rows=[struct.unpack_from("<93Q",data,288+744*i) for i in range(n)]
        for a,b in zip(rows,rows[1:]):
            dt=b[0]-a[0]
            dm=[b[i]-a[i] for i in range(1,80,10)]
            da=[b[i]-a[i] for i in range(2,80,10)]
            busy=100*sum(dm)/(180*sum(b[i]-a[i] for i in range(0,80,10)))
            mhz=[1800*x/y for x,y in zip(da,dm) if y>0]
            temp=lambda x: max(100-((v>>16)&127) for v in x)
            w.writerow([path.stem,round((b[0]-rows[0][0])/1e4,2),(b[6]>>8)&255,round(dt/1e4,2),
                round(busy,2),round(1800*sum(da)/max(1,sum(dm))),round(min(mhz,default=0)),round(max(mhz,default=0)),
                temp(b[3:80:10]),temp(b[4:80:10]),round(((b[9]-a[9])&0xffffffff)*1e7/16384/dt,2),
                hex(reduce(or_,b[5:80:10])&0xffff),hex(reduce(or_,b[3:80:10]+b[4:80:10])&0x15),int(a[6]!=b[6])])
