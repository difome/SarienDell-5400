# Intel software for Sarien

The main setup handles all Intel components. For drivers alone run `Install.cmd` here. For Intel Graphics Command Center alone run `CommandCenter.cmd` as the target user.

| Device | Driver |
| --- | --- |
| UHD 620 | 31.0.101.2140 |
| Wireless-AC 9560 | 23.150.0.4 |
| Bluetooth | 23.90.0.8 |
| I219-V | 12.19.1.37 |
| Virtual Buttons | 1.1.1.22 |

Setup downloads [Microsoft Update Catalog files](packages.json), checks CAB and INF hashes, and keeps equal or newer Intel drivers. Display and network connections may reset. Roll back in Device Manager. Preview with `./install.ps1 -CheckOnly`. Select a driver with `-Component gpu`, `wifi`, `bt`, `ethernet` or `buttons`.

## Intel Graphics Command Center 1.100.5688.0

The installer retrieves the [original app](https://apps.microsoft.com/detail/9PLFNLNT3G5G) and three x64 frameworks directly from Microsoft. [Microsoft Store license terms](https://aka.ms/microsoft-store-license) apply. The app and frameworks are cached locally for your use. Windows verifies the signatures and the installer checks pinned SHA-256 hashes. A different installed version is left alone.

No Store app or WinGet required. Windows AppX deployment and applicable licenses are required. On a connected PC run the top-level `Prepare-Offline.cmd` to prepare your own copy. Keep the whole folder including `intel/cache`. Catalog availability, policies or missing licenses may prevent deployment. Downloads and verification tested on Windows 10 build 19044. Fresh installation untested.

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#intel-and-setup)

## Windows 10 screenshot

The tested system used Intel UHD 620 driver 31.0.101.2140 with [SarienPanel](../brightness/). The screenshot shows the built-in brightness slider and the recommended 1366 x 768 resolution.

![Windows Display settings on the tested Intel UHD 620 system](../docs/screenshots/display.jpg)
