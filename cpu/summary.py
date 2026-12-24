import sys,struct
from pathlib import Path
data=Path(sys.argv[1]).read_bytes()
code,equal,n,err=struct.unpack_from('<4Q',data)
hwp=Path(sys.argv[1]).name.startswith("hwp")
if hwp:
 print("status, verified, frames, cpu",code,equal,n,err)
 print("final HWP_ENABLE, HWP_REQUEST",[(x,hex(y)) for x,y in struct.iter_unpack("<QQ",data[160:288])])
else:
 print('status, restored, frames, cpu',code,equal,n,err,'match',data[32:160]==data[160:288])
frames=[struct.unpack_from('<93Q',data,288+i*744) for i in range(n)]
def temps(f):return max(100-((f[i*10+k]>>16)&127) for i in range(8) for k in (3,4))
def group(a,b):
 dm=[b[i+1]-a[i+1] for i in range(0,80,10)]
 da=[b[i+2]-a[i+2] for i in range(0,80,10)]
 busy=[round(100*m/(180*(b[i*10]-a[i*10])),1) for i,m in enumerate(dm)]
 return busy,[round(1800*x/y) if y else 0 for x,y in zip(da,dm)]
load=[]
for j,(a,b) in enumerate(zip(frames,frames[1:])):
 busy,mhz=group(a,b)
 if min(busy)>90:load.append(j)
 if j%max(1,n//10)==0 or j>=n-4:print(j,round((b[0]-frames[0][0])/1e7,2),min(busy),max(busy),min(mhz),max(mhz),temps(b),max(a[85:]),hex(b[5]))
if frames:
 print('last',frames[-1][80:85],[(hex(frames[-1][10*i+3]),hex(frames[-1][10*i+5])) for i in range(8)])
 print('max temp',max(map(temps,frames)))
if load:
 a,b=frames[load[0]],frames[load[-1]+1]
 print('loaded frames',len(load),'span',(b[0]-a[0])/1e7,group(a,b),'avg W',(b[9]-a[9])*1e7/(16384*(b[0]-a[0])))
capacity=(len(data)-288)//768
if capacity in (340,1400) and len(data)==288+capacity*768:
 peaks=[(d/1e4,100-((p>>16)&127),(s>>8)&255) for d,p,s in struct.iter_unpack('<3Q',data[288+capacity*744:]) if d]
 if peaks:print('bursts',len(peaks),'max ms,C,ratio',list(map(max,zip(*peaks))),'last',peaks[-3:])
for start,end in [(2,3.9),(4.2,10),(11,15.9)]:
 rows=[f for f in frames if start<=(f[0]-frames[0][0])/1e7<=end]
 if len(rows)>1:
  print(start,end,group(rows[0],rows[-1]),*(['requests',sorted({hex(r[6]) for r in rows})] if hwp else ['pulse count',sum(max(r[85:])>16 for r in rows)]))
