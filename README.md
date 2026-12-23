# Dell Latitude 5400 Chromebook (Sarien)

![Windows 10](https://img.shields.io/badge/Windows-10-0078D4) ![Architecture x64](https://img.shields.io/badge/Architecture-x64-475569) ![Test Mode required](https://img.shields.io/badge/Test_Mode-required-B45309) [![Release 1.2.1](https://img.shields.io/badge/Release-1.2.1-15803D)](https://github.com/difome/SarienDell-5400/releases/tag/setup-v1.2.1)

## Compatibility

> [!WARNING]
> **Chromebook only.** The standard Dell Latitude 5400 uses different hardware and firmware. Do not install this package on it.

The [Chromium device list](https://new.chromium.org/chromium-os/developer-library/reference/development/developer-information-for-chrome-os-devices/) calls this model **Dell Latitude 5400 Chromebook Enterprise**. A personal Chromebook can match even if its label just says Chromebook. Setup checks the hardware and BIOS. It does not require enterprise enrollment.

Press **Win + R**, enter `msinfo32` and check **System Summary**. Look for **Dell Inc.** as System Manufacturer, **Sarien** as System Model and **Google_Sarien.12200.222.0** in BIOS Version/Date. The keyboard installer also requires Windows 10 x64 build **19044**.

## [Download Windows 10 x64 setup](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.2.1/SarienDell-5400-Setup-x64.zip)

**Extract all → run Install.cmd → approve elevation.** Save work, keep Windows Test Mode enabled and have a spare keyboard available. Setup selects matching hardware and downloads Intel packages from Microsoft. No Store app or manual CAB extraction needed.

**Offline** Run `Prepare-Offline.cmd` on a connected Windows x64 PC. Transfer the whole extracted folder and run `Install.cmd` on Sarien.

**Updates** Setup skips matching running drivers. After verifying the replacement it exports older unused Sarien packages to `%ProgramFiles%\SarienBackup-*` and asks Windows to remove them without force. Keep the backup for rollback. Intel, Windows and unrelated packages are outside this cleanup.

**Development** All custom Sarien drivers and installers were developed with AI assistance from OpenAI Codex, using Linux drivers, Windows documentation and hands-on testing. [Sources, design decisions and history](SOURCES.md) · [55 upstream Linux references](LINUX-SOURCES.tsv)

## Tested on Windows 10 build 19044, BIOS Google_Sarien.12200.222.0

| Driver | Version | Verified on this laptop |
| --- | --- | --- |
| [Keyboard](keyboard/) | 22.0.0.2 | Typing, key release and both F5 modes |
| [Precision Touchpad](touchpad/) | 0.1.0.4 | Pointer speed, scrolling and both buttons |
| [Battery](battery/) | 0.3.0.4 | Charge level and AC/DC transitions |
| [Display brightness](brightness/) | 0.1.0.4 | Windows slider from 20 to 100% |
| [Intel UHD 620](intel/) | 31.0.101.2140 | Active display driver |
| [Intel Graphics Command Center](intel/) | 1.100.5688.0 | Dynamic Refresh Rate Switching off prevents power-change flicker |
| [Wi-Fi / Bluetooth](intel/) | 23.150.0.4 / 23.90.0.8 | Installed versions detected |
| [Ethernet / Virtual Buttons](intel/) | 12.19.1.37 / 1.1.1.22 | Installed versions detected |

**Keyboard** Run `keyboard\Functions.cmd` for F1–F12 first or `keyboard\Actions.cmd` for brightness and volume first. Fn selects the other layer. Fresh installs include the keyboard base. Existing 21.59.40.755 installations keep their base and [SarienKeys](keys/) 0.1.0.0. See [keyboard upgrade instructions](keyboard/) for switching modes on those systems.

Each driver folder has its own installer. Preview with `./install.ps1 -CheckOnly`. Experimental drivers can cause crashes. Clean installation and keyboard reboot persistence are untested. Setup leaves boot settings alone, removes temporary signing trust and never reboots. Expired signatures or custom builds require NuGet access. See project folders for build and rollback instructions.
