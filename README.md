# OpenBoot Windows drivers

Windows on ARM drivers for Apple silicon Macs started through [OpenBoot](https://github.com/OpenBootProject/OpenBoot).
The graphics driver is still developed in the OpenBoot repository.

| Driver | Device | Hardware id | Directory |
|---|---|---|---|
| `obansn` | internal NVMe disk | `ACPI\OBNV0002` | `win/storage/obans` |
| `obhid` | built-in keyboard and trackpad | `ACPI\OBHD0001` | `win/input/obhid` |
| `obwlan` | Apple N1 Wi-Fi | `PCI\VEN_106B&DEV_1902` | `win/network/obwlan-n1` |
| `obbt` | Apple N1 Bluetooth | `PCI\VEN_106B&DEV_1903` | `win/network/obbt-n1` |
| `obusbc` | USB-C controllers | `ACPI\OBUC0001`, `ACPI\OBUC0002` | `win/usb/obusbc` |
| `obtb` | Thunderbolt host interface | `ACPI\OBTB0001` | `win/usb/obtb` |
| `obatc` | USB-C / Thunderbolt PHY | `ACPI\OBAC0001` | `win/usb/obatc` |
| `obhpm` | USB-C port controller (skeleton, no firmware device yet) | `ACPI\OBHP0001` | `win/usb/obhpm` |

The `ACPI` devices exist only when OpenBoot starts the machine.

## Get the sources

```
git clone https://github.com/OpenBootProject/openboot-windows-drivers.git
cd openboot-windows-drivers
git submodule update --init --depth 1
```

`deps/openboot` is OpenBoot at the exact commit these drivers are built with. It supplies the code that the firmware and the
drivers share (`shared/`, `include/`, the Thunderbolt connection manager) and the host test runner. OpenBoot does not depend on
this repository. Do not update submodules recursively: OpenBoot's own submodule, EDK II, is not needed here.

## Build

On Windows with Visual Studio or its Build Tools and the ARM64 C++ compiler:

```
powershell -ExecutionPolicy Bypass -File tools\build.ps1            every driver
powershell -ExecutionPolicy Bypass -File tools\build.ps1 obtb obatc
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -List
```

The first run downloads the driver kit packages named in `tools/kit.json` and checks their hashes. `-Kit ewdk` uses an
Enterprise WDK environment instead. From Linux, `tools/remote-build.sh <ssh host> [driver...]` runs the same build on a Windows
machine and fetches the result.

`out/<driver>/package` holds the files to install, `out/<driver>` the symbols. `out/manifest.json` records the versions, hashes,
source commits, kit and compiler. The packages are **unsigned**: Windows does not load them until they are signed.

What a driver consists of is in the `driver.json` next to its INF: version, sources, defines and libraries. Raise `version`
there when a driver changes; the build writes it into the INF.

## Test

The tests run on Linux with Clang, Python 3 and the Python package `cryptography`:

```
tests/run.sh
```

They cover the hardware-independent part of each driver. They do not replace a run on a Mac.

## Update OpenBoot

```
git -C deps/openboot fetch origin <commit>
git -C deps/openboot checkout <commit>
git add deps/openboot
```

Shared structures are an interface between OpenBoot and installed drivers. A change of a layout or a hypercall number has to work
with the driver and the boot object versions already installed, or change the interface version.

## License

GPL-2.0-or-later, see `COPYING`.
