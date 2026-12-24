# SarienPanel

Dell Latitude 5400 Chromebook (Sarien), CMN14E6, Google_Sarien.12200.222.0. Tested on Windows 10 x64 build 19044 with Intel UHD 620 driver 31.0.101.2140. **Windows Test Mode required.**

Extract the full ZIP and open the `brightness` folder. Run `Install.cmd` there. Use `./install.ps1 -CheckOnly` to inspect without installing. Keep Test Mode enabled.

[Download the complete setup ZIP](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.4.2/SarienDell-5400-Setup-x64.zip). The Windows slider controls the Intel backlight at 20, 40, 60, 80 and 100%. SarienI8042 22.0.0.3 handles F5 and F6 directly. Use [SarienKeys](../keys/) only for the legacy keyboard.

Setup registers SarienPanel-Startup and initializes brightness once. The previous persistent override could leave the slider moving without changing the backlight after reboot. Run `./check.ps1` and verify the physical light.

Wait about 20 seconds, then check the actual backlight with the slider. The task runs as SYSTEM 12 seconds after startup on AC or battery. It waits for Intel, briefly applies the override, restarts only the monitor, clears the override and restarts the Display Enhancement Service if running. A brief flicker is possible. The task exits. Manual task execution passed on the test laptop. A full reboot still needs verification.

To remove the task, run `.\setup-startup.ps1 -Undo` when idle. Remove the task before uninstalling the driver.

To roll back, run `./configure.ps1 -Undo` only if this setup added the override. Find SarienPanel with `pnputil /enum-drivers`, then remove only its published INF with `pnputil /delete-driver oemN.inf /uninstall`.

Build with `./build.ps1` in PowerShell 7 with Python 3.11+, uv and VS 2022 C++ x64 tools. Tests run automatically. Unsigned output goes to `build/brightness/unsigned`.

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#brightness)

## Windows 10 screenshot

Open **Settings > System > Display** and move the brightness slider. The CMN14E6 panel supports 20%, 40%, 60%, 80% and 100%.

![Built-in display brightness slider in Windows Settings](../docs/screenshots/display.jpg)
