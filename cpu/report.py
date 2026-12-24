from pathlib import Path
import struct
data=(Path(__file__).resolve().parents[1]/"build/cpu/report.bin").read_bytes()
assert len(data)==2576
status,matched=struct.unpack_from("<QQ",data)
print("status",status,"restored",matched,"equal",data[16:144]==data[144:272])
for i,phase in enumerate(["before","eist","turbo","after"]):
 rows=[r for r in struct.iter_unpack("<8Q",data[272+576*i:272+576*(i+1)]) if r[0]]
 if not rows:continue
 d=rows[-1][0]-rows[0][0]
 print(phase,len(rows),round(1800*(rows[-1][1]-rows[0][1])/d) if d else None,"MHz", [x[2] for x in rows], "peak C", max(100-((x[7]>>16)&127) for x in rows), {hex(x[4]) for x in rows},hex(rows[-1][5]),hex(rows[-1][6]))
if not matched or data[16:144]!=data[144:272]:print("CHECK",struct.unpack_from("<32Q",data,16))
