# ExploraFly3

A free-flight game built on a custom C++20 and Vulkan engine. Fly the Westland Wyvern S.4 from the cockpit or five exterior mounts over Norwegian fjords, the Isle of Skye, the Namib dunes, Utah canyons and Icelandic glaciers.

[Download v0.3.0 for Linux x86-64](https://github.com/Schnellverstellzirkel/exploraFly3/releases/tag/v0.3.0) · [Flight controls and release notes](RELEASE.md)

![Wyvern in flight](work/frames/21-vz749.png)

## First flight

Run `./fly` from this checkout to start in chase view. Press **C** or gamepad **A** to switch between cockpit and chase. Keys **1–6** still select cockpit, fin, port, starboard, chase and orbit directly. Press **F1** for controls, **Tab** to change air start, **R** to reset and **Esc** to exit.

Hold **Shift** for Mach 3 exploration boost. Use **Page Up / Page Down** for throttle. In all six views, right-click to toggle free look and scroll to zoom. Right-click again to recenter at the same zoom. Middle-click resets the lens too. Crashes restart you near the impact. **F8** hides or restores the small controls guide. **F5** saves an unobstructed view. Use `--no-hints` to start with a clean display or `--hints` to include controls in an offline capture.

**F4** toggles a wide-angle, compressed 1080p glasses feed (native on smaller screens). It keeps your field of view and zoom. The mouse sets a look target. The pilot turns, leans in for a panel check and braces under acceleration. Releasing free look turns the head back to centre. The bottom-right indicator and **F1** show the current state. Start in footage mode with `./fly --glasses --mount cockpit`.

## Build from source

On Ubuntu 24.04 x86-64 install a C++20 compiler, Make, glslang-tools, Vulkan, SDL2, libpng and Zstandard development packages. With a Vulkan driver installed, run the launcher from a writable checkout.

```sh
./fly
./fly --help
./fly --route 2 --mount cockpit --single
./fly --capture flight.png --size 1920x1080 --mount orbit
```

The source launcher can fetch missing Vulkan and SDL2 headers and the shader compiler using Ubuntu package metadata into `.deps`. Use `make -j2 build/fly` for a direct build with system dependencies, `make check` for the CPU and GPU test suites, and `tools/package` after a clean game build for a Linux archive. Video export requires FFmpeg.

## Engine studies

- [Coordinates and error bounds](research/coordinates/README.md)
- [Rendering experiments](research/engine/README.md)
- [Camera calibration and terrain](research/matching/README.md)
- [Exposure and color](research/optics/README.md)
- [Flight controls](research/devices/README.md)

Some experiments are separate from the playable build. Performance data apply to the individual workloads described in the studies. The comparisons use privately supplied photographs which are excluded from this repository.

Terrain adapted from © Kartverket and ÍslandsDEM v1.0 by © Náttúrufræðistofnun under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Contains modified Copernicus Sentinel data 2018 and 2026. Other sources include Statens vegvesen, NASA JPL and USGS. Contains public sector information licensed under the Open Government Licence v3.0. See [data, changes and licences](assets/SOURCES.md).
