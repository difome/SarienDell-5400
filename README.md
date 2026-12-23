# Dell Latitude 5400 Chromebook Enterprise (Sarien)

[Download setup for Windows 10 x64](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.0.0/SarienDell-5400-Setup-x64.zip) · Tested hardware on build 19044, BIOS `Google_Sarien.12200.222.0`.

1. Extract the whole ZIP. On a fresh system, install [Intel drivers](intel/) first with `intel\Install.cmd`.
2. **Keep Windows Test Mode enabled.** Save work, run the top-level `Install.cmd` and approve elevation. Each project also has its own installer. Preview with `./install.ps1 -CheckOnly`.
3. For F5/F6, the existing SarienI8042 21.59.40.755 keyboard driver and working panel brightness are required. The keyboard base is separate.

| Component | Release or direct Microsoft download |
| --- | --- |
| [Precision Touchpad](touchpad/) | [v0.1.0.4](https://github.com/difome/SarienDell-5400/releases/tag/v0.1.0.4) |
| [Battery](battery/) | [v0.3.0.4](https://github.com/difome/SarienDell-5400/releases/tag/battery-v0.3.0.4) |
| [Display brightness](brightness/) | [v0.1.0.4](https://github.com/difome/SarienDell-5400/releases/tag/panel-v0.1.0.4) |
| [F5 / F6 brightness keys](keys/) | [v0.1.0.0](https://github.com/difome/SarienDell-5400/releases/tag/keys-v0.1.0.0) |
| Intel I219-V | [12.19.1.37 CAB](https://catalog.s.download.windowsupdate.com/d/msdownload/update/driver/drvs/2021/08/96e05ec5-1a8e-4186-a306-d0257a60a4cc_7fb045c6014981d3d67c6293ff786b3b54dd4632.cab) |
| Intel Wireless-AC 9560 | [23.150.0.4 CAB](https://catalog.s.download.windowsupdate.com/c/msdownload/update/driver/drvs/2025/06/8fd0ed4f-1b01-4f74-a105-62763ea00437_22d9377c5505f97e2f4670b034ec62c0cc9cabf5.cab) |
| Intel Bluetooth | [23.90.0.8 CAB](https://catalog.s.download.windowsupdate.com/d/msdownload/update/driver/drvs/2024/10/7ef84e66-2a3e-46a2-ae8d-04ce90dc7f1a_c296c4fd97607b052181051754c5c9305a999811.cab) |
| Intel Virtual Buttons | [1.1.1.22 CAB](https://catalog.s.download.windowsupdate.com/c/msdownload/update/driver/drvs/2017/05/be62816e-7061-4bfb-b735-ba014273da6e_1fb959bfb9e420070e39a09833a9860d7568a788.cab) |
| Intel UHD 620 | [31.0.101.2140 CAB](https://catalog.s.download.windowsupdate.com/c/msdownload/update/driver/drvs/2026/07/3a096ae9-ade4-4d8d-bce9-c29a1bac226f_b72f7fdf609f301b1a1a78f27bb29e704dac450a.cab) |
| Intel Graphics Command Center | [1.100.5688.0](intel/README.md) via `intel\CommandCenter.cmd` |

**No Store app?** Prepare the [offline cache](intel/README.md) on another PC with WinGet. For screen flicker when plugging in power, turn off Dynamic Refresh Rate Switching in Intel Graphics Command Center > System > Power.

Sarien drivers stay installed across restarts. Setup reuses verified test signatures or signs locally with Microsoft tools from NuGet when needed. Temporary keys and trust are removed. Setup never changes boot settings or reboots. Windows updates may replace drivers.

Experimental kernel drivers can cause crashes. The drivers were tested individually. Fresh setup and offline app deployment are untested. See each project for build and rollback steps. After building from source, use that project's `./install.ps1 -FromBuild`. Run `python tools/bundle.py` to package the checked-in releases.
