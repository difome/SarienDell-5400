"""Static PE checks only. Never load the driver."""
from pathlib import Path
import sys, hashlib
root=Path(__file__).resolve().parents[1]/'build'
sys.path.insert(0,str(root/'inspect'))
import pefile

data=(root/'battery'/(sys.argv[1]+'.sys')).read_bytes()
p=pefile.PE(data=data)
opt=p.OPTIONAL_HEADER
assert p.FILE_HEADER.Machine==0x8664 and opt.Magic==0x20b and opt.Subsystem==1
assert opt.CheckSum and opt.CheckSum==p.generate_checksum()
assert opt.AddressOfEntryPoint and p.get_section_by_rva(opt.AddressOfEntryPoint).IMAGE_SCN_MEM_EXECUTE
assert all(not (s.IMAGE_SCN_MEM_WRITE and s.IMAGE_SCN_MEM_EXECUTE) for s in p.sections)
assert opt.DllCharacteristics & 0x140 == 0x140
assert hasattr(p,'DIRECTORY_ENTRY_BASERELOC')
dlls={lib.dll.lower() for lib in p.DIRECTORY_ENTRY_IMPORT}
expected={b'ntoskrnl.exe',b'wdfldr.sys'}
if sys.argv[1]=='SarienPack':
    expected.update({b'battc.sys',b'wmilib.sys'})
assert dlls==expected,dlls
assert not opt.DATA_DIRECTORY[4].Size
print('PASS AMD64 PE32+ Native, entry, relocations, NX, ASLR, W^X, checksum',opt.CheckSum)
print('Imports:',sorted(dlls),'unsigned')
print('SHA256',hashlib.sha256(data).hexdigest())
