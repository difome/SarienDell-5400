"""Fetch a single diagnostic snapshot. No raw ACPI commands from user mode."""
import ctypes as c
from ctypes import wintypes as w
k=c.WinDLL("kernel32",use_last_error=True)
k.CreateFileW.restype=w.HANDLE
h=w.HANDLE(k.CreateFileW(r"\\.\SarienBatteryCheck",0x80000000,3,None,3,0,None))
if h.value==w.HANDLE(-1).value:raise c.WinError(c.get_last_error())
try:
    out=(w.DWORD*56)()
    n=w.DWORD()
    if not k.DeviceIoControl(h,0x226048,None,0,out,c.sizeof(out),c.byref(n),None):
        raise c.WinError(c.get_last_error())
    assert n.value==224
    for name,status in zip("EC _STA ESTA _PSR ACEX _BST EBST _BIX EBIX".split(),out):
        print(name,hex(status) if status!=0xffffffff else "skipped")
    print("STA/ESTA/PSR/ACEX",out[10:14])
    print("BST",out[14:18])
    print("BIX",out[18:27])
    for i,key in enumerate("ACEX BTEX P3B2 BCST BCCL BCVL BCYL BSFL BSCL BSVL BCCY".split()):
        print(key, hex(out[28+i]),out[40+i])
finally:
    k.CloseHandle(h)
