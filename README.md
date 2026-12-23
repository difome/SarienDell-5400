# SarienElan

Windows Precision Touchpad driver for the [Dell Latitude 5400 Chromebook Enterprise](https://docs.mrchromebox.tech/docs/supported-devices) (Sarien, ELAN0000, 04F3:00D6).

Tested on Windows 10 x64 build 19044. Both buttons, two-finger scrolling and the Windows touchpad speed slider work.

**Prebuilt** — [v0.1.0.4 x64](release/0.1.0.4-x64) is test-signed for development. It has no production signature.

**Build** from PowerShell 7 with Python 3.11+, uv and Visual Studio 2022 C++ x64 tools.

```powershell
./build.ps1
```

Downloads the pinned SDK, WDK and test tools, runs the tests, then builds an unsigned SYS and INF in `build/unsigned`. Nothing is installed.
