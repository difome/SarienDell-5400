# SarienKeys

Dell Latitude 5400 Chromebook (Sarien), Windows 10 x64 build 19044. **Windows Test Mode required.**

Extract the full ZIP and open the `keys` folder. Run `Install.cmd` there. Use `./install.ps1 -CheckOnly` to inspect without installing. Keep Test Mode enabled.

[Download the complete setup ZIP](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.4.3/SarienDell-5400-Setup-x64.zip). Requires working [panel brightness](../brightness/) and the SarienI8042 consumer collection `18D1:5022 Col02`. Use only if F5 currently sends Brightness Up and F6 sends Full Screen. The filter maps them to Brightness Down and Brightness Up respectively.

Build with `./build.ps1` in PowerShell 7 with Python 3.11+, uv and VS 2022 C++ x64 tools. Tests run automatically. Unsigned output goes to `build/keys/unsigned`.

Test-signed. Both keys verified live. Reboot untested. To roll back, identify the published INF for SarienKeys with `pnputil /enum-drivers` and remove only that extension with `pnputil /delete-driver oemN.inf /uninstall`.

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#legacy-keys)

## Windows 10 screenshot

On the legacy keyboard, open **Settings > System > Display** and set brightness to 60%. Press F5 to lower it to 40%, then F6 to return to 60%. [SarienI8042 22.0.0.3](../keyboard/) handles these keys directly.

![Windows brightness slider for checking the legacy keyboard filter](../docs/screenshots/display.jpg)
