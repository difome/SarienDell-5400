# SarienPanel

Dell Latitude 5400 Chromebook (Sarien), CMN14E6, Google_Sarien.12200.222.0. Tested on Windows 10 x64 build 19044 with Intel UHD 620 driver 31.0.101.2140. **Windows Test Mode required.**

Extract the full ZIP and open the `brightness` folder. Run `Install.cmd` there. Use `./install.ps1 -CheckOnly` to inspect without installing. Keep Test Mode enabled.

[Download the complete setup ZIP](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.3.0/SarienDell-5400-Setup-x64.zip). The Windows slider controls the Intel backlight at 20, 40, 60, 80 and 100%. SarienI8042 22.0.0.2 handles F5 and F6 directly. Use [SarienKeys](../keys/) only for the legacy keyboard.

Setup runs `configure.ps1` automatically. It sets the monitor override to 2 and restarts the monitor and the running Display Enhancement Service. Check with `./check.ps1`. Reboot untested.

To roll back, run `./configure.ps1 -Undo` only if this setup added the override. Find SarienPanel with `pnputil /enum-drivers`, then remove only its published INF with `pnputil /delete-driver oemN.inf /uninstall`.

Build with `./build.ps1` in PowerShell 7 with Python 3.11+, uv and VS 2022 C++ x64 tools. Tests run automatically. Unsigned output goes to `build/brightness/unsigned`.

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#brightness)

## Windows 10 screenshot

Open **Settings > System > Display** and move the brightness slider. The CMN14E6 panel supports 20%, 40%, 60%, 80% and 100%.

![Built-in display brightness slider in Windows Settings](../docs/screenshots/display.jpg)
