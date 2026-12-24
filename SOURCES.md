# How the Sarien drivers were developed

The custom Sarien drivers, the test programs and the setup scripts were developed with AI assistance from OpenAI Codex. The laptop owner supplied the hardware, reported faults and tested physical behavior. The work combined Linux driver examples, Windows driver documentation, firmware tables and measurements on one Dell Latitude 5400 Chromebook Enterprise. Intel and Microsoft supply their own software.

## Evidence and limits

The original local materials included `SarienKit/elan.h`, `SarienKit/test.c`, `Windows/devices.tsv`, the `AI-Sarien/ACPI` DSDT and SSDT disassemblies, and `AI-Sarien/Linux` device bindings, kernel configuration and module build IDs. These private files describe one machine. The repository omits raw device inventories and firmware dumps. The [Linux reference index](LINUX-SOURCES.tsv) lists all 55 supplied upstream file URLs and Git blob IDs, verified against the local snapshot. It includes background material beyond the code paths used here.

The Linux references use [v6.12.113](https://github.com/gregkh/linux/tree/v6.12.113). The running Debian build can differ from upstream. The separate Debian 6.12.117 AC example was comparison material. Windows runs the KMDF drivers in this repository. Test vectors are synthetic unless explicitly identified as hardware observations.

## Touchpad

The SSDT identified ELAN0000 on I2C1 at address 0x2C. The initial SarienKit decoder and [Linux ELAN core](https://github.com/gregkh/linux/blob/v6.12.113/drivers/input/mouse/elan_i2c_core.c) informed slot tracking, coordinates and button handling. The [I2C transport](https://github.com/gregkh/linux/blob/v6.12.113/drivers/input/mouse/elan_i2c_i2c.c) explained reset, descriptors and absolute mode. Compare [initialization](touchpad/init.h), [decoder](touchpad/elan.h) and [KMDF transport](touchpad/kmdf/driver.c). Windows supplies PnP resources and [SPB transfers](https://learn.microsoft.com/en-us/windows-hardware/drivers/spb/atomic-bus-operations).

The first build failed with Code 39. After the driver loaded, basic movement and buttons worked before scrolling and the speed slider did. Microsoft's [sample descriptors](https://learn.microsoft.com/en-us/windows-hardware/design/component-guidelines/touchpad-sample-report-descriptors), [configuration collection](https://learn.microsoft.com/en-us/windows-hardware/design/component-guidelines/touchpad-configuration-collection) and [button usages](https://learn.microsoft.com/en-us/windows-hardware/design/component-guidelines/touchpad-buttons-report-level-usages) informed the [Precision Touchpad reports](touchpad/ptp.h). The owner verified both buttons, scrolling and cursor speed.

Version 0.1.0.7 recovered a nonresponding touchpad after the one-byte probe, wake and reset all failed on the previous build. The fallback mirrors the laptop firmware's EC0._REG call to disable PS/2 mouse emulation. See [Sarien ACPI transport](firmware/acpi.h) and the [Wilco registration method](https://github.com/coreboot/coreboot/blob/4.20/src/ec/google/wilco/acpi/ec.asl). The local DSDT supplied the exact command. Windows reported Precision mode and the driver received interrupts and decoded frames. Automatic recovery on a later boot remains unverified.

## Battery

Windows had an AC adapter but no native BAT0 device. The DSDT showed how the firmware selects the battery slot. [Linux battery](https://github.com/gregkh/linux/blob/v6.12.113/drivers/acpi/battery.c), [AC](https://github.com/gregkh/linux/blob/v6.12.113/drivers/acpi/ac.c) and [Wilco events](https://github.com/gregkh/linux/blob/v6.12.113/drivers/platform/chrome/wilco_ec/event.c) helped separate charge, AC presence and notifications. [Wilco charging policy](https://github.com/gregkh/linux/blob/v6.12.113/drivers/power/supply/wilco-charger.c) is outside the driver.

An earlier power experiment caused a boot loop and a separate Battery Class crash was reported. The [diagnostic probe](battery/diagnostic.c) can invoke firmware methods that select a battery. The shipped driver reads fixed [ACPI fields](battery/acpi.h) using the Windows [ACPI evaluation interface](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/acpiioct/ni-acpiioct-ioctl_acpi_eval_method). The [miniclass](battery/battery.c) polls and notifies [Battery Class](https://learn.microsoft.com/en-us/windows-hardware/drivers/battery/initializing-the-battery-class-device) on changes. Battery percentage and AC transitions were checked. Reported capacity matched the Linux readings.

Version 0.3.0.9 recovered from all-zero battery measurements by selecting the only present battery through EC0.W(BSEL, 1) during initialization. The firmware serializes the write. The driver then validates a new sample. See the [Wilco field descriptions](https://github.com/coreboot/coreboot/blob/4.20/src/ec/google/wilco/acpi/ec_ram.asl). Hardware testing of this version covered AC operation.

## Brightness

[Linux i915 backlight](https://github.com/gregkh/linux/blob/v6.12.113/drivers/gpu/drm/i915/display/intel_backlight.c) and [eDP AUX](https://github.com/gregkh/linux/blob/v6.12.113/drivers/gpu/drm/i915/display/intel_dp_aux_backlight.c) explained possible hardware paths. A Linux maximum of 120000 alone could not identify the active path. The [Windows probe](brightness/probe.c) showed Intel could read and set brightness while level enumeration failed. The owner confirmed 80, 60, 40, 20 and 100 percent on CMN14E6.

The [monitor filter](brightness/panel.c) supplies [tested levels](brightness/levels.h) and uses Intel's [DXGK brightness interface](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/dispmprt/ns-dispmprt-dxgk_brightness_interface). [Configuration](brightness/configure.ps1) sets the monitor override and refreshes the display service. Power-change flicker was a separate issue resolved by disabling Dynamic Refresh Rate Switching in Intel Graphics Command Center.

## Keyboard

The earlier [SarienI8042 source snapshot](https://github.com/difome/dell-5400-chromebook-drivers-windows/tree/d4a7d5ec48ceb12248bef2d060d9c0f388c4d38d/drivers/keyboard/sarien-i8042-vhf) supplied the controller transport, HID descriptor and scan table. Its exact correspondence to the old installed binary is unknown. Linux enumerated PS2K through [i8042](https://github.com/gregkh/linux/blob/v6.12.113/drivers/input/serio/i8042.c) and [atkbd](https://github.com/gregkh/linux/blob/v6.12.113/drivers/input/keyboard/atkbd.c). Windows exposed a root device on this setup. The [Windows driver](keyboard/keyboard.c) polls translated Set 1 and submits reports through [VHF](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/vhf/nf-vhf-vhfreadreportsubmit).

The owner reported endless repeats. The [state machine](keyboard/state.h) expires keys individually and retries unaccepted reports. [Tests](keyboard/test.c) cover lost releases, held keys and all two-byte combinations. On hardware, Fn + F5 inserted the date in Notepad. The two-Shift shortcut failed on 22.0.0.1. Version 22.0.0.2 uses a dedicated [HID mode switch](keyboard/mode.ps1). Both F5 modes were checked. Long-term reliability and the full top row still need validation.

## Legacy keys

The original keyboard exposed brightness up and full screen on the two physical brightness positions. [SarienKeys](keys/map.h) maps only those consumer usages for PID 5022. The new PID 5023 keyboard handles them internally. The [extension INF](keys/SarienKeys.inf) keeps the legacy filter separate.

## Intel and setup

The [Intel manifest](intel/packages.json) records the hardware IDs, Microsoft Update Catalog URLs, CAB and INF hashes. All five target INFs matched exports from the laptop. [Command Center setup](intel/CommandCenter.ps1) pins the [Microsoft catalog](https://apps.microsoft.com/detail/9PLFNLNT3G5G) bundle and three frameworks. WinGet requested interactive sign-in during testing. Windows Update downloads and package signatures were verified instead. [Store terms](https://aka.ms/microsoft-store-license) apply.

[Build inputs](tools/kits.py) pin [WDK](https://www.nuget.org/packages/Microsoft.Windows.WDK.x64/10.0.26100.6584) and [SDK](https://www.nuget.org/packages/Microsoft.Windows.SDK.CPP/10.0.26100.6584). See [test signing](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/the-testsigning-boot-configuration-option), [driver selection](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/overview-of-the-driver-selection-process), [extension INFs](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/using-an-extension-inf-file) and [PnPUtil](https://learn.microsoft.com/en-us/windows-hardware/drivers/devtest/pnputil-command-syntax). The [cleanup script](tools/cleanup.ps1) preserves backups before retiring obsolete Sarien packages. Windows can retain unused packages and load several complementary drivers in a [device stack](https://learn.microsoft.com/en-us/windows-hardware/drivers/gettingstarted/device-nodes-and-device-stacks).

## Adaptive CPU policy

[SarienCpu](cpu/) uses [Intel HWP](https://docs.kernel.org/6.12/admin-guide/pm/intel_pstate.html) and [Windows power notifications](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-poregisterpowersettingcallback). The Linux [intel_pstate.c](https://github.com/gregkh/linux/blob/v6.12.113/drivers/cpufreq/intel_pstate.c) reference informed the choice of hardware-managed performance. Sarien-specific thresholds were tested on AC power on one laptop.

## Lid switch

The stock ACPI lid produced no change notifications on the test Sarien. A read-only EC0 check confirmed the P1LC bit follows the physical switch. The [driver](lid/lid.c) and [state tests](lid/test.c) cover sensor reporting. The [display helper](lid/display.c) checks the current position on each System event because the Windows button report alone did not reliably turn the screen back on. The owner verified both directions on AC.

## Project history

[Touchpad source](https://github.com/difome/SarienDell-5400/commit/ece88b8816640c3b3352716a4ba3d21543f006a1) → [tested package](https://github.com/difome/SarienDell-5400/commit/79234c81f8190e775b7b5974a23f32a5e0d9ccbd) → [power probe](https://github.com/difome/SarienDell-5400/commit/a781c5ee769d4cd1f30a90af4fa738f1f2a1d65b) → [battery](https://github.com/difome/SarienDell-5400/commit/260a4091d75a8cd1e396da279eae4f60d931e1d8) → [brightness probe](https://github.com/difome/SarienDell-5400/commit/87b320ffaaed5cdb49b86329f5d7baf8ed3346e1) → [panel](https://github.com/difome/SarienDell-5400/commit/5586de343e48994a22f57f5ca14ea8d8f5ecd87f) → [legacy keys](https://github.com/difome/SarienDell-5400/commit/6dc65d83dd7afcce3ea97e7340408b220470c793) → [installers](https://github.com/difome/SarienDell-5400/commit/b7ff7cae603b711c260d84d5f78c2ed49b8d4018) → [offline preparation](https://github.com/difome/SarienDell-5400/commit/a950c7d8734018c6812d6ed43a15f384973fe6d0) → [keyboard](https://github.com/difome/SarienDell-5400/commit/b72a1d08cd15f6f03462d4f1e42b84a011d4857e).

[All commits](https://github.com/difome/SarienDell-5400/commits/main/) · [Releases](https://github.com/difome/SarienDell-5400/releases)

## Publishing setup releases

Keep only the latest setup tag on GitHub. Update the package manifest and version links, commit and push to main. Run `python tools/bundle.py`, extract the ZIP and run `install.ps1 -CheckOnly` on Sarien. Publish that tested archive with `python tools/publish.py setup-vX.Y.Z path/to/notes.md`. This command requires GitHub CLI access to the repository. It backs up prior setup tags under `rollback/`, checks the new release commit and downloaded SHA-256, then removes the older setup tags from origin. Publishing directly in the GitHub UI skips those checks and tag cleanup.
