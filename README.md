# Dell Latitude 5400 Chromebook Enterprise (Sarien)

## [Download Windows 10 x64 setup](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.1.0/SarienDell-5400-Setup-x64.zip)

**Extract all → run Install.cmd → approve the administrator prompt.** Save your work first. Keep Windows Test Mode enabled. Setup checks the hardware, downloads Intel packages from Microsoft and installs matching drivers. No Store app, WinGet or manual CAB extraction needed.

**No internet on the laptop?** Run `Prepare-Offline.cmd` on a connected Windows 10/11 x64 PC. Copy the whole extracted folder to the laptop and run `Install.cmd`.

Tested hardware on Windows 10 x64 build 19044, BIOS `Google_Sarien.12200.222.0`. Experimental kernel drivers can cause crashes. Setup never changes boot settings or restarts Windows. Fresh installation is untested.

| Included | Version |
| --- | --- |
| [Precision Touchpad](touchpad/) | 0.1.0.4 |
| [Battery](battery/) | 0.3.0.4 |
| [Display brightness](brightness/) | 0.1.0.4 |
| [F5 / F6 brightness keys](keys/) | 0.1.0.0 |
| [Intel UHD 620, Wi-Fi, Bluetooth, Ethernet, Virtual Buttons](intel/) | 31.0.101.2140, 23.150.0.4, 23.90.0.8, 12.19.1.37, 1.1.1.22 |
| [Intel Graphics Command Center](intel/README.md) | 1.100.5688.0 |

F5/F6 require the existing SarienI8042 21.59.40.755 keyboard base and working brightness. For flicker on power changes, disable Dynamic Refresh Rate Switching in Intel Graphics Command Center > System > Power.

Each driver folder also has its own installer. Preview with `./install.ps1 -CheckOnly`. Drivers remain installed after restart. Windows updates may replace them. Setup removes temporary trust and signing keys. Expired signatures or custom builds require Microsoft signing tools from NuGet. See project folders for build and rollback instructions.
