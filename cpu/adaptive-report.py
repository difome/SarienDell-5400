import sys,struct,statistics
from pathlib import Path
for file in sys.argv[1:]:
 d=Path(file).read_bytes()
 code,ok,n,err=struct.unpack_from('<4Q',d)
 print(file,code,ok,n,err)
 if not n:continue
 rows=[struct.unpack_from('<93Q',d,288+j*744) for j in range(n)]
 start=float(Path(file+'.time').read_text()) if Path(file+'.time').exists() else rows[0][0]/1e7+1.9
 if abs(start-rows[0][0]/1e7)>8:start=rows[0][0]/1e7+1.9
 def temp(f):return max(100-((f[i+k]>>16)&127) for i in range(0,80,10) for k in (3,4))
 print('Tmax',max(map(temp,rows)),'offset',round(start-rows[0][0]/1e7,2),'end',round(rows[-1][0]/1e7-start,2))
 for begin,end,mask in [(0,3,1),(6,9,5),(12,14,3),(16,21,255)]:
    frames=[f for f in rows if begin+.05<f[0]/1e7-start<end]
    if len(frames)<2:continue
    a,b=frames[0],frames[-1]
    cores=[10*i for i in range(8) if mask&(1<<i)]
    mean=[round((b[k+2]-a[k+2])*1800/(b[k+1]-a[k+1])) for k in cores]
    samples=[round((y[k+2]-x[k+2])*1800/max(1,y[k+1]-x[k+1])) for x,y in zip(frames,frames[1:]) for k in cores]
    print('mask',mask,'mean',mean,'peak',max(samples),'temp',max(map(temp,frames)),'requests',sorted({(f[6]>>8)&255 for f in frames}),'busy',[round((b[k+1]-a[k+1])*100/180/(b[k]-a[k])) for k in cores])
