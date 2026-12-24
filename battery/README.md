# SarienPack

Test-signed build **0.3.0.9** restored battery readings on AC. Startup after reboot still needs validation. The source uses `../firmware/acpi.h`. When the initial reading has an all-zero telemetry bank and the firmware confirms only battery 1 is present, the driver can issue one serialized ACPI `EC0.W(BSEL, 1)` per initialization. This writes the EC battery selector. BATM does not span the subsequent reads. The driver validates a fresh sample before reporting it to Windows.

**0.3.0.9** keeps live readings every 3 seconds. On stable AC with no charging or draining, it reuses capacity metadata, design voltage, cycle count and manufacture date for up to 30 seconds. A state, charge or serial change triggers a full refresh. Errors, removal and suspend discard the cache.

Battery driver for Dell Latitude 5400 Chromebook (Sarien), BIOS `Google_Sarien.12200.222.0` only. Reads battery data through ACPI when Windows does not expose BAT0.

Extract the full ZIP and open the `battery` folder. Run `Install.cmd` there. Use `./install.ps1 -CheckOnly` to inspect without installing. Keep Test Mode enabled.

[Download the complete setup ZIP](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.4.2/SarienDell-5400-Setup-x64.zip). Tested on Windows 10 x64 build 19044. **Windows Test Mode required.** Test-signed package. Checked on AC. Battery-only operation and reboot still need testing on this version. Disable Intel Dynamic Refresh Rate Switching if the display blanks when switching power sources.

Run `./build.ps1` here with PowerShell 7, Python 3.11+, uv and VS 2022 C++ x64 tools. Tests run automatically. Unsigned output goes to `build/battery/unsigned` at the repository root.

In the source tree, use `./check.ps1` to inspect Windows power status. To roll back, uninstall SarienPack from Device Manager and remove its driver package.

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#battery)

## Windows 10 screenshot

Windows Mobility Center shows 99% with AC power connected. The battery was idle when this screenshot was taken.

![Battery level and AC status in Windows Mobility Center](../docs/screenshots/power.jpg)
