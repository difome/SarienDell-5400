# Dell Latitude 5400 Chromebook Enterprise (Sarien)

Windows 10 x64 drivers and diagnostics. Tested on build 19044.

## Precision Touchpad

[Download SarienElan v0.1.0.4](https://github.com/difome/SarienDell-5400/releases/download/v0.1.0.4/SarienElan-0.1.0.4-x64.zip). Requires **Windows Test Mode**.

Build with `./build.ps1` in PowerShell 7 using Python 3.11+, uv and Visual Studio 2022 C++ x64 tools. Unsigned output goes to `build/unsigned`.

## Power diagnostics

Run `./power/check.ps1` with PowerShell 7 and uv to check AC and battery status and observe Windows notifications for four seconds. No driver is installed.
