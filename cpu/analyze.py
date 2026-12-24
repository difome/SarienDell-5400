import struct,sys,statistics as st
from pathlib import Path
from functools import reduce
from operator import or_
def summarize(file):
    data=Path(file).read_bytes()
    code,verified,n,err=struct.unpack_from('<4Q',data)
    print(file,'code',code,'restore',verified,'count',n,'cpu',err)
    if not n:return
    frames=[struct.unpack_from('<93Q',data,288+j*744) for j in range(n)]
    def temp(f):return max(100-((f[i+k]>>16)&127) for i in range(0,80,10) for k in (3,4))
    def ratio(f):return (f[6]>>8)&255
    def perf(a,b):
        dt=[b[i]-a[i] for i in range(0,80,10)]
        dm=[b[i]-a[i] for i in range(1,80,10)]
        da=[b[i]-a[i] for i in range(2,80,10)]
        freq=[1800*x/max(1,y) for x,y in zip(da,dm)]
        return [round(x) for x in freq],round(100*sum(dm)/(180*sum(dt)),2),round(((b[9]-a[9])&0xffffffff)*1e7/16384/dt[0],2)
    print('max C',max(map(temp,frames)), 'last ratio',ratio(frames[-1]),'last flags',hex(frames[-1][5]))
    for level in sorted({ratio(f) for f in frames if ratio(f)>=22}):
        points=[(a,b) for a,b in zip(frames,frames[1:]) if ratio(a)==ratio(b)==level and min((b[i+1]-a[i+1])/(180*(b[i]-a[i])) for i in range(0,80,10))>.90]
        if not points:
            for a,b in zip(frames,frames[1:]):
                if ratio(b)==level:
                    print('transition only',level,'ms',(b[0]-a[0])/1e4,'peak',temp(b),'counters',perf(a,b),'last ratios',[(b[i]>>8)&255 for i in range(8,80,10)],'flags',hex(reduce(or_,b[5:80:10])&0xffff))
            continue
        a,b=points[0][0],points[-1][1]
        masks=[reduce(or_,f[5:80:10])&0xffff for _,f in points]
        print('request',level,'duration',round((b[0]-a[0])/1e7,2),'peak',max(temp(f) for _,f in points),'meanMHz/busy/W',perf(a,b))
        print('active bits', {i:sum(bool(m&(1<<i)) for m in masks) for i in range(16) if any(m&(1<<i) for m in masks)},'of',len(masks))
        for seconds in (5,15):
            row=next(f for f,_ in points if f[0]>=b[0]-seconds*10000000 or f is points[-1][0])
            print('last',seconds,perf(row,b))
        print('thermal status',hex(reduce(or_,(f[i]&0x15 for _,f in points for i in range(3,80,10)))))
for file in sys.argv[1:]:summarize(file)
