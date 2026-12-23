# SarienCpu

**0.1.0.3** uses 25, 50 or 100 ms sampling on AC. Concentrated load, active boost or thermal pressure selects 25 ms. Power changes still signal the worker. Battery sampling stays at 200 ms.

Adaptive Intel Speed Shift driver for the Dell Latitude 5400 Chromebook (Sarien), i5-8265U, BIOS Google_Sarien.12200.222.0 and Windows 10 x64 build 19044. Tested on one laptop without a hypervisor.

## Install

1. Read the [Test Mode instructions](../README.md) and keep Test Mode enabled.
2. Extract the entire setup ZIP. Save your work and connect AC power.
3. Open `cpu` and run `Install.cmd`. Approve elevation. Restart if Windows requests it.

Included in full setup. Standalone installation uses the same hardware checks. Use `./install.ps1 -CheckOnly` in the CPU folder to check compatibility without installing. The package is test-signed. Setup verifies file hashes and removes temporary certificate trust. After certificate expiry, local signing requires network access.

**HWP remains enabled until a hardware reset.** The driver requests automatic startup. It does not change firmware, package power limits or thermal protection. A full shutdown and power-on may be needed to return to the firmware defaults.

## Adaptive policy 0.1.0.3

The kernel worker reads APERF, MPERF and thermal status on the eight logical processors. It groups sibling pairs using the verified Sarien topology. With AC power and boost enabled the upper bound is 39 for one busy physical core, 38 for two and 22 for heavier loads. The driver reduces requests as the package heats up. Intel hardware selects the actual frequency. This custom policy differs from Linux intel_pstate and from the Windows inbox driver.

| AC load | Peak GHz | Max temperature |
| --- | ---: | ---: |
| One thread | 3.75 | 77 C |
| Two physical cores | 3.40 | 71 C |
| All eight threads | 2.20 | 69 C |

Short tests on one laptop. The requested ceilings are not guaranteed clocks. No thermal or PL1 status was sampled. Windows requested a restart to finish installation. The new image and running service were verified before reboot. Cold boot and DC are untested.

## Build and test

From the [source repository](https://github.com/difome/SarienDell-5400/tree/main/cpu), run `./cpu/build.ps1` at the repository root with PowerShell 7, MSVC 2022 x64 tools, Python 3.11+ and uv. The build runs offline tests, compiles the driver and checks the unsigned `build/cpu/SarienCpu.sys`. It does not install the result.

The optional source test `python cpu/validate.py results.jsonl` exercises one thread, two cores, two sibling threads and all eight logical processors on AC power with the adaptive driver installed. Use an elevated prompt. The test records driver telemetry and stops on a reading at or above 80 C.

## Verify and roll back

Keep Test Mode enabled. After restarting, check `sc.exe query SarienCpu` for RUNNING and `sc.exe qc SarienCpu` for AUTO_START. Run `python cpu/check.py --ac` in an elevated terminal on AC power to inspect the last policy readback on all eight logical processors.

On this English Windows installation, double-click `Stress.cmd` with the charger connected. It samples Windows counters during light load, five seconds of single-thread load and twenty seconds of eight-thread load. Press Ctrl+C to stop. The frequency estimate uses the Windows counter reference of 1800 MHz. This test does not measure temperatures or establish long-term stability.

To disable automatic startup, use `sc.exe config SarienCpu start= demand` in an administrator terminal, then `sc.exe stop SarienCpu`. Stopping the driver requests level 16. To uninstall, confirm the published name for SarienCpu.inf using `pnputil /enum-drivers`, then remove only that package via `pnputil /delete-driver oemN.inf /uninstall`. Do not assume a published number stays the same. A full hardware reset is required to clear HWP.

## Hardware-managed performance

The [Linux 6.12.113 driver](https://github.com/gregkh/linux/blob/v6.12.113/drivers/cpufreq/intel_pstate.c) selects HWP on processors with HWP EPP unless explicitly disabled. See intel_pstate_init, intel_pstate_hwp_enable and intel_pstate_hwp_set. The reference Git blob is f1910f9109f012531f4254832521e361256cc7b3. The saved kernel configuration has CONFIG_X86_INTEL_PSTATE=y. No Linux runtime frequency trace was available.

This independent Windows implementation uses [Intel HWP](https://docs.kernel.org/6.12/admin-guide/pm/intel_pstate.html) with an autonomous desired level, hardware minimum and an adaptive upper bound. It does not port the Linux scheduler. [Windows power setting callbacks](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-poregisterpowersettingcallback) supply the power source and policy. Developed with OpenAI Codex.
