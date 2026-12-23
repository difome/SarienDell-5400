# Intel software for Sarien

Windows 10 x64 build 19044. No Store app needed for drivers. Run `Install.cmd` before SarienPanel on a fresh installation. Save work first. Display and network connections may reset.

- `./install.ps1 -CheckOnly` lists matches. Add `-Component gpu`, `wifi`, `bt`, `ethernet` or `buttons` to select one.
- `./install.ps1 -DownloadOnly` saves the five [Microsoft Update Catalog packages](packages.json) to `cache` for transfer. Copy the entire intel folder. Setup checks CAB and INF hashes and keeps equal or newer Intel drivers. Windows selects the active driver. Use Device Manager to roll back if necessary.

## Intel Graphics Command Center 1.100.5688.0

Run `CommandCenter.cmd` as the target user. It uses [WinGet download](https://learn.microsoft.com/windows/package-manager/winget/download) with the Microsoft Store source and prompts for applicable terms. Only the exact [Microsoft catalog](https://displaycatalog.mp.microsoft.com/v7.0/products/9PLFNLNT3G5G?market=US&languages=en-us) bundle hash is accepted.

Without WinGet or Store on the laptop, run `./CommandCenter.ps1 -DownloadOnly` in Windows PowerShell 5.1 on another x64 PC with recent WinGet and msstore access. Transfer the intel folder including `cache/igcc`, then run `CommandCenter.cmd`. Requires AppX deployment support. Organization policies, missing licenses or a changed catalog can prevent installation. Offline deployment is untested.

For flicker when connecting power, open System > Power and turn off Dynamic Refresh Rate Switching. This fixed the 60/48 Hz switch on the test laptop.
