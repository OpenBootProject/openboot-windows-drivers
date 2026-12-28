# obansn: Storport miniport for the internal NVMe disk

Boot-start driver for `ACPI\OBNV0002`: Windows owns the Apple ANS controller and OpenBoot supplies the info page that names the
part of the disk it may write.

- `deps/openboot/shared/obans` is the core: SCSI to NVMe, PRP lists, tags, the write guard and the RTKit start. The firmware
  driver `OpenBootAnsDxe` compiles the same files. No WDK header is used there.
- `storport/obans_storport.c` is the only file that includes `storport.h`. `obans_kernel.h` is force-included and gives the core
  its types and barriers.
- `tools/rdbench*` is a read-only throughput test program. The driver build does not include it.

The default build can write, and sends a write only when the info page has the write flag and the range lies inside its window.
`tools\build.ps1 obansn -Variant readonly` compiles without any write command.

The sources, the object files and the symbols are named `obans`; the installed file and service are `obansn`.
