# OpenBoot Windows drivers

Windows on ARM drivers for Apple silicon Macs started through [OpenBoot](https://github.com/OpenBootProject/OpenBoot).

The graphics driver is here as source only. It **does not build from this tree yet**, see [below](#the-graphics-driver).

The drivers support two Macs: the MacBook Pro with M5 Pro (`Mac17,8`) and with M5 Max (`Mac17,10`). Other generations are not
supported yet, neither by these drivers nor by OpenBoot.

| Driver | Device | Supported chip | Hardware id | Has run on | Directory |
|---|---|---|---|---|---|
| `obansn` | internal NVMe disk | M5 Pro, M5 Max | `ACPI\OBNV0002` | Mac17,8, Mac17,10 | `drivers/storage` |
| `obhid` | built-in keyboard and trackpad | M5 Pro, M5 Max | `ACPI\OBHD0001` | Mac17,8, Mac17,10 | `drivers/input` |
| `obwlan` | Wi-Fi | Apple N1 | `PCI\VEN_106B&DEV_1902` | Mac17,8, Mac17,10 | `drivers/wifi` |
| `obbt` | Bluetooth | Apple N1 | `PCI\VEN_106B&DEV_1903` | Mac17,8, Mac17,10 (pairing not tested) | `drivers/bluetooth` |
| `obtb` | Thunderbolt host interface | M5 Pro, M5 Max | `ACPI\OBTB0001` | Mac17,8, Mac17,10 | `drivers/usb/thunderbolt` |
| `obatc` | USB-C / Thunderbolt PHY | M5 Pro, M5 Max | `ACPI\OBAC0001` | Mac17,8, Mac17,10 | `drivers/usb/phy` |
| `obusbc` | USB-C controllers (no firmware device yet) | none yet | `ACPI\OBUC0001`, `ACPI\OBUC0002` | none | `drivers/usb/controller` |
| `obhpm` | USB-C port controller (skeleton, no firmware device yet) | none yet | `ACPI\OBHP0001` | none | `drivers/usb/port-controller` |
| `agxkmd`, `agxumd` | graphics | M5 Pro (20-core GPU) | `ACPI\OBG0001` | Mac17,8, not built here | `drivers/gpu` |

The runs on Mac17,10 and the runs of `obansn` used packages built from the OpenBoot repository. On Mac17,8 the packages built here
have run for `obhid`, `obbt`, `obwlan`, `obtb` and `obatc`.
The `ACPI` devices exist only when OpenBoot starts the machine.

## Layout

- `drivers/<function>`: one driver for each function. `drivers/usb` holds four, because the USB-C hardware has four separate parts.
- `drivers/gpu/agxkmd` is the kernel half of the graphics driver, `drivers/gpu/agxumd` the Direct3D half.
- `drivers/<function>/chips/<chip>`: the code of that driver for one chip.
- `common/`: code that more than one driver uses.
- `packages/`: which drivers a Mac needs, one file for each set of Macs that share them.
- `tests/`: the host tests of each driver, `tests/apps` with [test programs for Windows](tests/apps/README.md) and
  `tests/winetests`, which runs Wine's Direct3D 11 tests.
- `tools/`: the build, and the shader compiler, encoders, capture decoders and benchmarks of the graphics driver.

Support for another chip goes into the existing driver: its code to `chips/<chip>`, its hardware id to the INF. A Broadcom Wi-Fi
chip would be `drivers/wifi/chips/broadcom`, still in `obwlan`.

`obwlan` and `obbt` know only the Apple N1 so far, and their Windows side is not separate from it yet: `kmdf/` also starts the
N1 and moves data through its rings. A second chip has to split those files first.

## The graphics driver

`drivers/gpu` is an older, experimental state of the graphics driver: Direct3D 11 only, written for the 20-core GPU of the M5 Pro.
Do not use it on a MacBook Pro with M5 Max. The newer driver is not published yet.

It does not build from this tree, for these reasons:

- Some headers hold data taken from Apple software: a kernel table, power and voltage tables, captured GPU state. They are not
  published, and `agxkmd` and the tests that include them stop at the missing file.
- The shader compiler that `agxumd` links needs an encoder and instruction tables with the same origin.
- `vmbuild.cmd`, which the old build script calls, is missing.

The full list and what each file is for are in [drivers/gpu/agxkmd/README.md](drivers/gpu/agxkmd/README.md); the state of the shader
compiler is in [tools/agx3c/README.md](tools/agx3c/README.md). Until these parts are replaced, `tools/build.ps1`, `tests/run.sh` and
the CI leave the graphics driver out. The part of its core that OpenBoot compiles too is `shared/agx` in OpenBoot.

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
powershell -ExecutionPolicy Bypass -File tools\build.ps1            every driver except graphics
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

They cover the hardware-independent part of each driver except graphics. They do not replace a run on a Mac.

## Update OpenBoot

```
git -C deps/openboot fetch origin <commit>
git -C deps/openboot checkout <commit>
git add deps/openboot
```

Shared structures are an interface between OpenBoot and installed drivers. A change of a layout or a hypercall number has to work
with the driver and the boot object versions already installed, or change the interface version.

## License

GPL-2.0-or-later, see `COPYING`. Some files of the graphics driver, its compiler and its tests come from other projects under their own
licences, listed in `NOTICE`.
