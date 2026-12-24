# Sarien device audit

Windows 10 x64 build 19044 reported 15 devices with Code 28. The disabled virtual USB monitor is excluded. No device in this list was changed.

## Windows Update Catalog candidates

Catalog metadata lists these IDs and AMD64 packages for Windows 10. Compatibility with this firmware, INF installation sections and signatures still need local verification before installation.

| Hardware ID | Device | Catalog version |
| --- | --- | --- |
| `PCI\VEN_10EC&DEV_525A&SUBSYS_525A10EC` | Realtek RTS525A PCIe card reader | [10.0.26100.21375](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=c06ec74b-54af-4a05-bd4a-e296b9827f26) |
| `PCI\VEN_8086&DEV_9DC7` | Intel Serial IO UART 2 | [30.100.2132.2](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=7dc7ecc2-451a-4ffe-a947-3f1432d26e71) |
| `PCI\VEN_8086&DEV_9DA3` | Intel SMBus | [10.1.15.6](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=c6f65eb9-15f2-40ec-aab4-0cdb041a3e3e) |
| `PCI\VEN_8086&DEV_9DA4` | Intel SPI controller | [10.1.15.7](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=7abd3b10-259d-454d-9420-76e7b6a5955a) |
| `PCI\VEN_8086&DEV_1911` | Intel Gaussian Mixture Model | [10.1.7.3](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=b5eeca79-96dc-40a2-885c-4f1b51b7f899) |
| `PCI\VEN_8086&DEV_9DF9` | Intel PCH thermal subsystem | [10.1.15.7](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=0b229497-3743-4440-947e-c1d9195b0907) |
| `PCI\VEN_8086&DEV_1903` | Intel processor thermal participant | [8.7.10802.26924](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=dc1e2ff5-d502-4646-a483-1b53588f951c) |
| `ACPI\INT3400` | Intel Dynamic Tuning Manager | [8.7.10802.26924](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=8c9a4efe-54e2-4efd-a9ab-360fd580f88f) |

Start with the card reader and test card detection, read, write and clean removal. A chipset INF may only name a device. Check UART and SPI ownership before changing bindings. Treat the thermal components as a coordinated set, with baseline and post-install CPU tests. Do not install thermal policy packages solely to clear warning icons.

## Chromebook-specific devices

| ID | Firmware and Linux evidence | Next step |
| --- | --- | --- |
| GOOG000E | Wilco UCSI, compatible PNP0CA0, Linux ucsi_acpi | Inspect USB-C connector resources and Windows UCSI support before designing a bridge. |
| GOOG000C | Wilco EC command interface, Linux wilco_ec | Map existing ACPI ownership. No direct EC writes. |
| GOOG0005 | I2C TPM, Linux tpm_tis_i2c_cr50 | Security hardware. Do not force a generic TPM binding or change TPM state. |
| BOOT0000 | CTBL, Linux coreboot_table | Firmware table access, no demonstrated missing end-user feature. |
| GGL0001 | CRHW, Linux chromeos_acpi | ChromeOS firmware properties. |
| GOOG000F | VPD firmware data | No active Linux platform driver in the snapshot. |
| GOOG9999 | RMOP, Linux chromeos_pstore | Persistent firmware crash logs. |

Sources on the development PC include the live PnP hardware and compatible IDs, Linux/buses.tsv, Linux/pci.txt and AI-Sarien/ACPI/DSDT.dsl. The links above point to individual Microsoft records.
