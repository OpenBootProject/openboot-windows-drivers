<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
<!-- SPDX-FileCopyrightText: 2026 Sasha Kot -->
# Test programs for Windows

Probe, bench and test programs for Windows ARM64 and x64. Each program is built by the `build.cmd` (on the
Windows build machine) or `build.sh` in its own directory; where a directory has a `README.md`, read that first.

| Group | Programs |
|---|---|
| D3D11 scene suites | `d3d11scenes` (see its README), `d2dtext`, `msblend`, `copysizes` |
| D3D12 | `d3d12tri` (`build.cmd`, `build-scenes.cmd`, `scenes.sh`) |
| Present and display path | `presentsmoke`, `dwmprobe`, `kmtflip`, `ptrpass`, `hoverpass`, `twodev`, `shorder`, `atlasshared`, `dispcfg` (display paths, extend, move a window) |
| Render-target, depth and texture probes | `rtvprobe`, `zfprobe`, `zprobe`, `tex3dmip` |
| Compute probes | `cbraceprobe`, `cssortprobe` |
| Video | `vidprobe`, `vdec12` |
| CPU memory model | `tso` (see its README) |
