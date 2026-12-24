# SarienPack

Test-signed build **0.3.0.10** reduces firmware reads on steady AC power. Startup after reboot still needs validation. The source uses `../firmware/acpi.h`. When the initial reading has an all-zero telemetry bank and the firmware confirms only battery 1 is present, the driver can issue one serialized ACPI `EC0.W(BSEL, 1)` per initialization. This writes the EC battery selector. BATM does not span the subsequent reads. The driver validates a fresh sample before reporting it to Windows.

### Polling and recovery

Every three seconds the driver checks AC power, battery presence and battery status. When a validated battery is idle on AC, voltage, current, remaining capacity and serial are refreshed every 15 seconds. Static metadata can be reused for up to 30 seconds. A status change, removal or failed quick check triggers a full read in the same polling cycle. Suspension clears the cache. A failed full read uses the existing 10-second retry delay.

### Measurements on one laptop

The synthetic idle test used 98 field reads per minute, down from 210. Windows reported 99% charge and detected a brief switch to battery power, reconnection, charging and a return to idle.

Across two Windows Performance Recorder traces totaling about 97 seconds per version on steady AC, ACPI DPCs lasting at least 0.5 ms fell from 99 to 48. Total ACPI DPC time fell from 410 to 248 ms. The longest individual DPC increased from 1.26 to 1.68 ms. Background activity varied and these traces did not measure displayed frame times.

### Installation

Battery driver for Dell Latitude 5400 Chromebook (Sarien), BIOS `Google_Sarien.12200.222.0` only. Reads battery data through ACPI when Windows does not expose BAT0.

Extract the full ZIP and open the `battery` folder. Run `Install.cmd` there. Use `./install.ps1 -CheckOnly` to inspect without installing. Keep Test Mode enabled.

[Download the complete setup ZIP](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.4.4/SarienDell-5400-Setup-x64.zip). Tested on Windows 10 x64 build 19044. **Windows Test Mode required.** Test-signed package. Extended battery-only operation and cold boot still need testing. Disable Intel Dynamic Refresh Rate Switching if the display blanks when switching power sources.

Run `./build.ps1` here with PowerShell 7, Python 3.11+, uv and VS 2022 C++ x64 tools. Tests run automatically. Unsigned output goes to `build/battery/unsigned` at the repository root.

In the source tree, use `./check.ps1` to inspect Windows power status. To roll back, uninstall SarienPack from Device Manager and remove its driver package.

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#battery)

## Windows 10 screenshot

Windows Mobility Center shows 99% with AC power connected. The battery was idle when this screenshot was taken.

![Battery level and AC status in Windows Mobility Center](../docs/screenshots/power.jpg)
