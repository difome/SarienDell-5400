# SarienElan

Precision Touchpad for Dell Latitude 5400 Chromebook (Sarien, ELAN0000).

Test-signed build **0.1.0.7** restored Precision mode and decoded input on the test laptop. Startup after reboot still needs validation. The source uses `../firmware/acpi.h`. If both the single-byte I²C probe and wake command fail with device data errors and no wake bytes transferred, it can issue one ACPI `EC0.W(PS2M, 0)` per device instance. This disables EC mouse emulation as in the firmware's `_REG` method. The normal ELAN reset and identity checks still apply.

Extract the full ZIP and open the `touchpad` folder. Run `Install.cmd` there. Use `./install.ps1 -CheckOnly` to inspect without installing. Keep Test Mode enabled.

[Download the complete setup ZIP](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.4.3/SarienDell-5400-Setup-x64.zip). Tested on Windows 10 x64 build 19044. **Windows Test Mode required.**

Run `./build.ps1` here with PowerShell 7, Python 3.11+, uv and VS 2022 C++ x64 tools. Tests run automatically. Unsigned output goes to `build/touchpad/unsigned` at the repository root.

To roll back, uninstall SarienElan and its package in Device Manager using an external mouse.

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#touchpad)

## Windows 10 screenshot

Open **Settings > Devices > Touchpad**. Windows should identify a precision touchpad and show the cursor speed slider.

![Precision touchpad settings and cursor speed slider](../docs/screenshots/touchpad.jpg)
