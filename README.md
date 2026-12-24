# Dell Latitude 5400 Chromebook (Sarien)

![Windows 10](https://img.shields.io/badge/Windows-10-0078D4) ![Architecture x64](https://img.shields.io/badge/Architecture-x64-475569) ![Test Mode required](https://img.shields.io/badge/Test_Mode-required-B45309) [![Release 1.4.4](https://img.shields.io/badge/Release-1.4.4-15803D)](https://github.com/difome/SarienDell-5400/releases/tag/setup-v1.4.4)

> [!IMPORTANT]
> **The custom Sarien drivers only work with Windows Test Mode enabled.** Keep it on after installation. The Intel packages use their own vendor signatures.

## Compatibility

> [!WARNING]
> **Chromebook only.** The standard Dell Latitude 5400 uses different hardware and firmware. Do not install this package on it.

The [Chromium device list](https://new.chromium.org/chromium-os/developer-library/reference/development/developer-information-for-chrome-os-devices/) calls this model **Dell Latitude 5400 Chromebook Enterprise**. A personal Chromebook can match even if its label just says Chromebook. Setup checks the hardware and BIOS. It does not require enterprise enrollment.

Press **Win + R**, enter `msinfo32` and check **System Summary**. Look for **Dell Inc.** as System Manufacturer, **Sarien** as System Model and **Google_Sarien.12200.222.0** in BIOS Version/Date. Testing used Windows 10 x64 build **19044**. The keyboard, CPU and lid installers do not require a specific build. The shared driver and Intel installers still require build 19041 or later. Other builds have not been tested here. Full setup targets the **i5-8265U** with 4 cores and 8 threads, without a hypervisor.

## [Download Windows 10 x64 setup](https://github.com/difome/SarienDell-5400/releases/download/setup-v1.4.4/SarienDell-5400-Setup-x64.zip)

### Changes in 1.4.4

**SarienPack 0.3.0.10** checks the power source, battery presence and charging state every three seconds. On steady AC power with an idle battery it refreshes voltage and remaining capacity every 15 seconds. Charging, discharging or a change in power source triggers the full polling path. See the [battery guide](battery/README.md) for measurements and limitations.

**Keyboard, CPU and lid setup** no longer requires an exact match to Windows build 19044. The hardware, firmware, 64-bit and Test Mode checks remain in place.

### CPU policy introduced in 1.4.3

**SarienCpu 0.1.0.9** responds sooner to short bursts of work on AC power. As the CPU cools, the driver can raise the performance limit in stages instead of staying at 2.2 GHz until the processor reaches 69 °C. The 80 °C fallback and battery policy remain in place. See the [CPU guide](cpu/README.md) for thresholds and test results.

Full setup upgrades SarienCpu 0.1.0.2, 0.1.0.3 and 0.1.0.6. To update just the CPU driver, extract the whole ZIP and run `cpu/Install.cmd`. Windows may briefly disconnect the touchpad during installation. Save your work and keep a USB mouse available.

### Touchpad and battery recovery included since 1.4.1

Two drivers can recover from specific startup failures using the Sarien embedded controller (EC). SarienPack selects battery 1 when firmware reports a single battery with all-zero telemetry. SarienElan disables PS/2 mouse emulation if I²C probing and wake both fail with device data errors. These operations write fixed values through ACPI. They restored readings and input on one laptop. Cold boot and extended battery-only operation still need validation.

### First installation on clean Windows

1. Connect AC power, save your work and have a spare USB keyboard and mouse available. Test Mode allows Windows to load test-signed kernel drivers. Use trusted packages only. If BitLocker is enabled, have the recovery key available before changing boot settings.
2. Search for **Command Prompt**, choose **Run as administrator** and run the following command.

   ```cmd
   bcdedit.exe /set {current} testsigning on
   ```

3. **Restart Windows.** In an administrator Command Prompt, run `bcdedit.exe /enum {current}` and check that `testsigning` is enabled. The installer checks the current boot session.
4. Extract the entire setup ZIP, double-click **Install.cmd** and approve elevation. Setup selects matching hardware and downloads Intel packages from Microsoft. No Store app or manual CAB extraction needed.
5. Restart if requested, sign in and run setup again if a component was pending. Test the keyboard, scrolling, brightness, battery and lid before relying on the laptop.

**Full setup includes [SarienCpu](cpu/) and [SarienLid](lid/).** Speed Shift starts automatically and stays enabled until a hardware reset. Closing the lid keeps Windows awake on AC and battery. After sign-in the display turns off on close and back on when opened. External displays can also go dark. Shut down before putting the laptop in a bag. The screen idle timeout remains your choice.

For individual components, run the Install.cmd in their folder instead.

To leave Test Mode, first replace or remove the test-signed drivers and verify that you have working input. Then run `bcdedit.exe /set {current} testsigning off` as administrator and restart. [Microsoft’s Test Mode guide](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/the-testsigning-boot-configuration-option)

**Prepare Intel downloads** Run `Prepare-Offline.cmd` on a connected Windows x64 PC. Transfer the whole extracted folder and run `Install.cmd` on Sarien.

**Updates** Setup checks installed versions. It refreshes display tasks and reapplies lid settings. Keyboard upgrades require a USB keyboard and explicit replacement. After verifying the replacement it exports older unused Sarien packages to `%ProgramFiles%\SarienBackup-*` and asks Windows to remove them without force. Keep the backup for rollback. Intel, Windows and unrelated packages are outside this cleanup.

**Development** All custom Sarien drivers and installers were developed with AI assistance from OpenAI Codex, using Linux drivers, Windows documentation and hands-on testing. [Sources, design decisions and history](SOURCES.md) · [55 upstream Linux references](LINUX-SOURCES.tsv)

## Tested on Windows 10 build 19044, BIOS Google_Sarien.12200.222.0

| Driver | Version | Verified on this laptop |
| --- | --- | --- |
| [Adaptive CPU policy](cpu/) | 0.1.0.9 | Edge Speedometer 3.1 on AC, scores of 10.6 and 10.0 with a peak of 79 °C |
| [Keyboard](keyboard/) | 22.0.0.3 | Typing, key release and both F5 modes |
| [Precision Touchpad](touchpad/) | 0.1.0.7 | Precision mode, interrupts and decoded input |
| [Battery](battery/) | 0.3.0.10 | Charge, voltage, AC disconnect and reconnect, charging and idle states |
| [Lid switch](lid/) | 0.1.0.2 | Screen off and back on after sign-in on AC |
| [Display brightness](brightness/) | 0.1.0.4 | Windows slider from 20 to 100% |
| [Intel UHD 620](intel/) | 31.0.101.2140 | Active display driver |
| [Intel Graphics Command Center](intel/) | 1.100.5688.0 | Dynamic Refresh Rate Switching off prevents power-change flicker |
| [Wi-Fi / Bluetooth](intel/) | 23.150.0.4 / 23.90.0.8 | Installed versions detected |
| [Ethernet / Virtual Buttons](intel/) | 12.19.1.37 / 1.1.1.22 | Installed versions detected |

**Keyboard** Run `keyboard\Functions.cmd` for F1–F12 first or `keyboard\Actions.cmd` for brightness and volume first. Fn selects the other layer. Fresh installs include the keyboard base. Existing 21.59.40.755 installations keep their base and [SarienKeys](keys/) 0.1.0.0. See [keyboard upgrade instructions](keyboard/) for switching modes on those systems.

Each driver folder has its own installer. Preview with `./install.ps1 -CheckOnly`. Experimental drivers can cause crashes. A clean installation and cold boot of this combined release remain untested. Setup leaves boot settings alone, removes temporary signing trust and never reboots. Expired signatures or custom builds require NuGet access. See project folders for build and rollback instructions.

## Windows 10 screenshots

### Precision Touchpad

**Settings → Devices → Touchpad** identifies a precision touchpad and shows the cursor speed slider, sensitivity and tap options.

![Windows 10 Touchpad settings with the precision touchpad detected and cursor speed control visible](docs/screenshots/touchpad.jpg)

### Built-in display

**Settings → System → Display** shows the built-in brightness slider. On the tested CMN14E6 panel, SarienPanel supports 20%, 40%, 60%, 80% and 100%.

![Windows 10 Display settings with the built-in brightness slider and recommended 1366 by 768 resolution](docs/screenshots/display.jpg)

### Power and brightness

Windows Mobility Center shows the brightness slider and 99% battery with AC connected. The battery was idle at capture time.

![Windows Mobility Center with display brightness and 99 percent available, plugged in](docs/screenshots/power.jpg)

## If setup fails

Open Command Prompt in the extracted folder and run this read-only check. Look for the first warning above the final summary.

```cmd
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\install.ps1 -CheckOnly
```

| Symptom | What to check |
| --- | --- |
| Access denied or Test Mode required | Run Command Prompt as administrator. Restart after enabling Test Mode and check the current boot entry again. |
| Protected by Secure Boot policy | Stop. Secure Boot can block test signing. Review the Microsoft guide above and your firmware and BitLocker requirements before making changes. |
| Unsupported model, firmware or missing device | Compare `msinfo32` with Compatibility above. In Device Manager, check **Properties → Details → Hardware Ids**. Do not force a different model's INF. |
| Integrity or signature error | Extract a fresh release ZIP into a new folder. Check the system date and network access for signing tools. Never mix SYS, CAT and INF files from different releases. |
| Intel download failed | Run `Prepare-Offline.cmd` on a connected PC and copy the whole folder, including `intel\cache`. |
| Driver staged but inactive | Check **Device Manager → Properties → General** for the error code and **Driver** for the active version. Check [SetupAPI.dev.log](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/setupapi-device-installation-log-entries) in `%SystemRoot%\INF`. Restart if Windows requests it. |
| Only touchpad sensitivity appears | Check that SarienElan is active, then reopen **Settings → Devices → Touchpad**. Setup preserves an existing working touchpad driver. |
| Brightness slider missing or unresponsive | Verify the Intel graphics driver and CMN14E6 panel. Run `brightness\Install.cmd`, then reopen **Settings → System → Display**. Check the [panel guide](brightness/) before changing any overrides. |
| Keyboard setup reports another i8042 owner | Keep the working keyboard driver. Do not create a second root device or disable the Windows keyboard stack. See the [keyboard guide](keyboard/). |
