# SarienElan

Precision Touchpad for Dell Latitude 5400 Chromebook (Sarien, ELAN0000).

Extract the ZIP and run `Install.cmd`. Use `./install.ps1 -CheckOnly` to inspect without installing. Keep Test Mode enabled.

[Download v0.1.0.4](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.2.1/SarienElan-0.1.0.4-x64.zip). Tested on Windows 10 x64 build 19044. **Windows Test Mode required.**

Run `./build.ps1` here with PowerShell 7, Python 3.11+, uv and VS 2022 C++ x64 tools. Tests run automatically. Unsigned output goes to `build/touchpad/unsigned` at the repository root.

To roll back, uninstall SarienElan and its package in Device Manager using an external mouse.

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#touchpad)

## Windows 10 screenshot

Open **Settings > Devices > Touchpad**. Windows should identify a precision touchpad and show the cursor speed slider.

![Precision touchpad settings and cursor speed slider](../docs/screenshots/touchpad.jpg)
