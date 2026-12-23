# SarienPack

Battery driver for Dell Latitude 5400 Chromebook (Sarien), BIOS `Google_Sarien.12200.222.0` only. Reads battery data through ACPI when Windows does not expose BAT0.

Extract the full ZIP and open the `battery` folder. Run `Install.cmd` there. Use `./install.ps1 -CheckOnly` to inspect without installing. Keep Test Mode enabled.

[Download the complete setup ZIP](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.3.0/SarienDell-5400-Setup-x64.zip). Tested on Windows 10 x64 build 19044. **Windows Test Mode required.** Test-signed package. Verified after reboot. Disable Intel Dynamic Refresh Rate Switching if the display blanks when switching power sources.

Run `./build.ps1` here with PowerShell 7, Python 3.11+, uv and VS 2022 C++ x64 tools. Tests run automatically. Unsigned output goes to `build/battery/unsigned` at the repository root.

In the source tree, use `./check.ps1` to inspect Windows power status. To roll back, uninstall SarienPack from Device Manager and remove its driver package.

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#battery)

## Windows 10 screenshot

Windows Mobility Center shows 99% with AC power connected. The battery was idle when this screenshot was taken.

![Battery level and AC status in Windows Mobility Center](../docs/screenshots/power.jpg)
