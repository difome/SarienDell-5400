# SarienCpu

**0.1.0.9** uses 25, 50 or 100 ms sampling on AC. Concentrated load, active boost or thermal pressure selects 25 ms. Power changes still signal the worker. Battery sampling stays at 200 ms.

Adaptive Intel Speed Shift driver for the Dell Latitude 5400 Chromebook (Sarien), i5-8265U, BIOS Google_Sarien.12200.222.0 and Windows x64. Tested on Windows 10 x64 build 19044 on one laptop without a hypervisor.

## Install

1. Read the [Test Mode instructions](../README.md) and keep Test Mode enabled.
2. Extract the entire setup ZIP. Save your work and connect AC power. Have a USB mouse ready because Windows can briefly restart the touchpad controller.
3. Open `cpu` and run `Install.cmd`. Approve elevation. Restart if Windows requests it.

Included in full setup. Standalone installation uses the same hardware checks. Use `./install.ps1 -CheckOnly` in the CPU folder to check compatibility without installing. The package is test-signed. Setup verifies file hashes and removes temporary certificate trust. After certificate expiry, local signing requires network access.

**HWP remains enabled until a hardware reset.** The driver requests automatic startup. It does not change firmware, package power limits or thermal protection. A full shutdown and power-on may be needed to return to the firmware defaults.

## Adaptive policy 0.1.0.9

The driver measures load across eight logical processors and groups them by physical core. On unrestricted AC power, the upper request is level 39 for one busy core and 38 for two. With three or four busy cores, the driver uses the following limits. Intel Speed Shift chooses the actual frequency.

| Multi-core conditions | Upper request |
| --- | --- |
| Up to 70 °C | 30 (about 3.0 GHz) |
| 71–72 °C | 28 |
| 73–74 °C | 26 |
| 75–76 °C | 25 |
| 77 °C | 23 |
| 78–79 °C or selected power limits | 22 |
| 80 °C or above, invalid thermal data or critical flags | 16 |

The table assumes sustained multi-core load outside cooldown. For short bursts on one or two cores below 68 °C, the driver can request level 30 on the first qualifying sample.

### Recovery after heating up

After an ordinary temperature limit, cooler readings count toward recovery even when the temperature fluctuates around 72 °C. Under load the driver can request level 24 partway through recovery.

After a critical event, full boost still requires readings at or below 69 °C. A limited return to level 24 is possible after 64 consecutive readings at or below 76 °C with no flags, provided the current temperature is at most 74 °C. The driver still caps the request at level 16 at 80 °C.

### Checks on one laptop

Two [Speedometer 3.1](https://browserbench.org/Speedometer3.1/) runs in Microsoft Edge on AC scored 10.6 and 10.0. Both peaked at 79 °C. During the first minute, the driver requested level 22 in about 7% and 12% of samples. Background load varied between runs. These measurements do not establish a percentage gain over setup 1.4.2. Cold boot and battery operation remain unverified for this version.

Upgrades from 0.1.0.2, 0.1.0.3 and 0.1.0.6 save the old package under `%ProgramFiles%\SarienCpuBackup-*`. Keep that folder for rollback.

## Build and test

From the [source repository](https://github.com/difome/SarienDell-5400/tree/main/cpu), run `./cpu/build.ps1` at the repository root with PowerShell 7, MSVC 2022 x64 tools, Python 3.11+ and uv. The build runs offline tests, compiles the driver and checks the unsigned `build/cpu/SarienCpu.sys`. It does not install the result.

For the three-run compression test, use `python cpu/bench.py results.jsonl` on AC with a new output filename. The optional source test `python cpu/validate.py results.jsonl` exercises one thread, two cores, two sibling threads and all eight logical processors on AC power with the adaptive driver installed. Use an elevated prompt. The test records driver telemetry and stops on a reading at or above 80 C.

## Verify and roll back

Keep Test Mode enabled. After restarting, check `sc.exe query SarienCpu` for RUNNING and `sc.exe qc SarienCpu` for AUTO_START. Run `python cpu/check.py --ac` in an elevated terminal on AC power to inspect the last policy readback on all eight logical processors.

On this English Windows installation, double-click `Stress.cmd` with the charger connected. It samples Windows counters during light load, five seconds of single-thread load and twenty seconds of eight-thread load. Press Ctrl+C to stop. The frequency estimate uses the Windows counter reference of 1800 MHz. This test does not measure temperatures or establish long-term stability.

To disable automatic startup, use `sc.exe config SarienCpu start= demand` in an administrator terminal, then `sc.exe stop SarienCpu`. Stopping the driver requests level 16. To uninstall, confirm the published name for SarienCpu.inf using `pnputil /enum-drivers`, then remove only that package via `pnputil /delete-driver oemN.inf /uninstall`. Do not assume a published number stays the same. A full hardware reset is required to clear HWP.

## Hardware-managed performance

The [Linux 6.12.113 driver](https://github.com/gregkh/linux/blob/v6.12.113/drivers/cpufreq/intel_pstate.c) selects HWP on processors with HWP EPP unless explicitly disabled. See intel_pstate_init, intel_pstate_hwp_enable and intel_pstate_hwp_set. The reference Git blob is f1910f9109f012531f4254832521e361256cc7b3. The saved kernel configuration has CONFIG_X86_INTEL_PSTATE=y. No Linux runtime frequency trace was available.

This independent Windows implementation uses [Intel HWP](https://docs.kernel.org/6.12/admin-guide/pm/intel_pstate.html) with an autonomous desired level, hardware minimum and an adaptive upper bound. It does not port the Linux scheduler. [Windows power setting callbacks](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-poregisterpowersettingcallback) supply the power source and policy. Developed with OpenAI Codex.
