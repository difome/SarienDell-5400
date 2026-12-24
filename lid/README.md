# SarienLid 0.1.0.2

Dell Latitude 5400 Chromebook Enterprise (Sarien), Google_Sarien.12200.222.0, tested on Windows 10 x64 build 19044. Windows Test Mode required for the test-signed driver. Included in [full setup](../README.md). For this component alone, extract the whole ZIP and run `lid\Install.cmd` from the Windows desktop. Preview with `./install.ps1 -CheckOnly` inside the lid folder.

Setup applies lid close (stay awake) and open (display on) to the active plan on AC and battery. It leaves idle timeouts alone. The task is linked to the signed-in desktop user. Shut down before transport.

The stock ACPI lid exposed no transitions in the initial test. The KMDF root device reads only the lid bit via EC0.R(P1LC), about twice a second. It confirms closure with a second reading after 100 ms and reports opening on the next sample. It never writes to the EC. The original ACPI devices stay in place.

Windows receives system button reports. On changes, the System log also receives informational events from SarienLid (1 closed, 2 opened). The SarienLid-Display task runs Display.exe once in the signed-in user's session. It checks the current lid state before requesting display power. The command can affect external displays. No helper remains running. Sleep policy and the Windows screen timeout are independent of this driver.

## Build

Run `./lid/build-driver.ps1` from the source repository root with PowerShell 7, Python 3.11+, uv and MSVC 2022 x64 tools. It runs synthetic tests and builds the unsigned driver, Display.exe and LidSystem.dll in `build/lid/unsigned`. The installer uses the pinned release files.

## Verification and removal

Check the System log for the two IDs, the screen itself, and absence of suspend. Tested on AC after login. Battery operation, cold boot, lock screen and external displays need separate checks.

To roll back, unregister only SarienLid-Display, then remove only the root device with hardware ID Root\SarienLid and its verified SarienLid packages. Leave physical ACPI devices and other root devices alone. Remove only the SarienLid source under Services\EventLog\System and the two files Display.exe and LidSystem.dll under Program Files\SarienLid. Restore power preferences separately if needed.
