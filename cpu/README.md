# SarienCpu

**0.1.0.6** uses 25, 50 or 100 ms sampling on AC. Concentrated load, active boost or thermal pressure selects 25 ms. Power changes still signal the worker. Battery sampling stays at 200 ms.

Adaptive Intel Speed Shift driver for the Dell Latitude 5400 Chromebook (Sarien), i5-8265U, BIOS Google_Sarien.12200.222.0 and Windows 10 x64 build 19044. Tested on one laptop without a hypervisor.

## Install

1. Read the [Test Mode instructions](../README.md) and keep Test Mode enabled.
2. Extract the entire setup ZIP. Save your work and connect AC power. Have a USB mouse ready because Windows can briefly restart the touchpad controller.
3. Open `cpu` and run `Install.cmd`. Approve elevation. Restart if Windows requests it.

Included in full setup. Standalone installation uses the same hardware checks. Use `./install.ps1 -CheckOnly` in the CPU folder to check compatibility without installing. The package is test-signed. Setup verifies file hashes and removes temporary certificate trust. After certificate expiry, local signing requires network access.

**HWP remains enabled until a hardware reset.** The driver requests automatic startup. It does not change firmware, package power limits or thermal protection. A full shutdown and power-on may be needed to return to the firmware defaults.

## Adaptive policy 0.1.0.6

The driver measures load across eight logical processors and groups them by physical core. On unrestricted AC power, the upper request is level 39 for one busy core and 38 for two. With three or four busy cores, the driver uses the following limits. Intel Speed Shift chooses the actual frequency.

| Multi-core conditions | Upper request |
| --- | --- |
| Cool start at 70 °C or below | 30 (about 3.0 GHz) |
| 71–73 °C | Keep 30 if already at 30, otherwise 25 |
| 74–77 °C | 25 (about 2.5 GHz) |
| 78 °C or above, or selected power limits | 22 (about 2.2 GHz) |
| 80 °C or above, invalid thermal data or critical flags | 16 (about 1.6 GHz) |

After a thermal fallback, the driver waits for several readings at or below 69 °C before allowing boost again. Battery policy is unchanged.

Three 10-second zlib runs on AC averaged 2.49 GHz across eight threads after the first half-second of each run. Peak temperature reached 78 °C. A separate 10-second check after reinstalling this package averaged 2.57 GHz and peaked at 77 °C. These short tests on one laptop do not establish sustained performance. Cold boot and battery operation remain unverified for this version.

Upgrades from 0.1.0.2 and 0.1.0.3 save the old package under `%ProgramFiles%\SarienCpuBackup-*`. Keep that folder for rollback.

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
