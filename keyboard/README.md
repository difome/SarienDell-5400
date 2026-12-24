# SarienI8042

Version 22.0.0.3 polls every 1 ms while typing or holding keys and every 3 ms after 300 ms of inactivity.

Dell Latitude 5400 Chromebook (Sarien), tested on Windows 10 x64 build 19044, Google_Sarien.12200.222.0. Keep Test Mode enabled.

Extract the full ZIP, open `keyboard` and run **Install.cmd** there. On a fresh system setup stages the signed package and creates one root device only when no conflicting i8042 owner is detected. Keep a spare keyboard available. For a planned upgrade from 21.59.40.755, 22.0.0.1 or 22.0.0.2 connect a USB keyboard and use `./install.ps1 -ReplaceExisting` in Windows PowerShell 5.1. Preview with `./install.ps1 -CheckOnly`.

| Run once | F5 / F6 | Fn + F5 / F6 |
| --- | --- | --- |
| **Actions.cmd** (default) | Brightness down / up | F5 / F6 |
| **Functions.cmd** | F5 / F6 | Brightness down / up |

The circle key stays Win. The scripts set a two-byte HID feature, verify the result and save FunctionFirst under the SarienI8042 service Parameters key. No resident tool. Check with `./mode.ps1`. The legacy SarienKeys filter targets PID 5022 only. This driver uses PID 5023.

Typing, release after a hold and F5 mode changes were tested on one laptop. The remaining top-row positions, a clean root install and persistence across reboot need testing. The driver polls translated Set 1 on ports 60h/64h. Version 22.0.0.3 requests a 1 ms interval while a key is down, a report needs retrying or the last input was less than 300 ms ago. Idle polls use 3 ms and skip report construction. The first key after idle may wait up to 2 ms longer for the next poll, plus Windows scheduling jitter. A missing release expires per key after 1.5 seconds without its own repeat (30 seconds for modifiers). Long holds without repeats may stop early. Continuous erroneous repeats can still look like a real hold.

**Rollback** Use Device Manager > System devices > Sarien emulated i8042 keyboard source > Driver > Roll Back Driver if available. Otherwise use the exported package in `%ProgramFiles%\SarienBackup-*` with the matching hardware ID via Update Driver > Browse > Let me pick > Have Disk. For a fresh install remove only that root device and its matching package. Never remove the Windows keyboard class or i8042prt. Keep USB input available.

**Build** Run `./build.ps1` here with PowerShell 7, VS 2022 C++ x64, Python 3.11+ and uv. Synthetic tests and PE checks run before copying unsigned files to build/keyboard/unsigned. The controller transport, HID descriptor and key table adapt the [previous Sarien project](https://github.com/difome/dell-5400-chromebook-drivers-windows/tree/d4a7d5ec48ceb12248bef2d060d9c0f388c4d38d/drivers/keyboard/sarien-i8042-vhf).

[AI assistance, sources and development history](https://github.com/difome/SarienDell-5400/blob/main/SOURCES.md#keyboard)

## Windows 10 screenshot

With [SarienPanel](../brightness/) working, open **Settings > System > Display** and set brightness to 60%. In Actions mode, F5 should lower it to 40% and F6 should restore 60%. In Functions mode, hold Fn for the same test.

![Windows brightness slider for checking F5 and F6](../docs/screenshots/display.jpg)
