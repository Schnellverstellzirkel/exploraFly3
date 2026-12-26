# ExploraFly3 v0.2.0

**Hold Shift to explore at Mach 3.** The Wyvern sweeps its outer wings back as it accelerates. Release Shift to slow down or use the airbrake to cut boost. This is a fictional exploration mode. Normal flight also responds a little more quickly to large control inputs.

- Crashes now restart the flight near the impact, usually 300–350 m above it. The game checks the terrain ahead and can choose a different heading or climb higher in a tight valley. Press **R** for the original air start.
- The cockpit opens at its widest view. Right-click once to look around and again to face forward at the same zoom. The wheel changes horizontal field of view from 124° to 1°. Middle-click restores the default view.
- Explore ten air starts across five regions, including Green River and White Rim. Oldedalen has individual trees in the surveyed forest, updated ground materials, shoreline coverage and new village detail.
- The Wyvern has more detailed instruments, a dedicated close-range shadow map, and quieter wind and engine audio. **F3** shows Mach during boost.
- Older EFT3 flight recordings remain readable. Use this build or later to replay recordings made with the new controls.

## Run on Linux x86-64

Extract the archive into a writable folder and run `./fly`. This build targets Ubuntu 24.04 x86-64 with a Vulkan-capable GPU and current graphics driver. It needs the SDL2, libpng16, libzstd, libstdc++ and Vulkan runtime libraries. FFmpeg is optional for video export.

```sh
tar -xzf ExploraFly3-0.2.0-linux-x86_64.tar.gz
cd ExploraFly3-0.2.0-linux-x86_64
./fly
```

Press **F1** for controls, **1** for the cockpit, **2** for the fin, **Tab** for the next air start, **R** to reset and **Esc** to exit. If memory is tight, try `./fly --single --size 1280x720`.

## Flight controls

| Action | Key or mouse |
| --- | --- |
| Pitch down / up | W / S or Up / Down arrow |
| Roll left / right | A / D |
| Yaw left / right | Q / E |
| Exploration boost | Hold either Shift |
| Increase / decrease throttle | Page Up / Page Down |
| Airbrake / hold level | Space / hold L |
| Cruise or glide / keyboard assist | G / H |
| Cockpit, fin, port, starboard, chase, orbit | 1–6, C to cycle |
| Cockpit free look / exterior look | Right-click to toggle / right drag |
| Reset view / zoom | Middle click / wheel |
| Pause / advance a tick | P / period |
| Timing / instruments | F2 / F3 |
| Save screenshot / record / play | F5 / F6 / F7 |
| Fullscreen / vertical sync | F11 / V |

Keys use physical QWERTY positions. On French AZERTY the three flight pairs are Z/S, Q/D and A/E. Focus loss pauses flight. Screenshots and recordings go in `work/runs`. Run `./fly --help` for locations and export options.

## Known limitations

The scenery adapts real surveys into fictional islands. Individual tree coverage is local to part of Oldedalen. Distant hills can still look smooth, and lake reflections can change as you approach the water. Zoom magnifies the limits of the terrain and mirror resolution. Cockpit exposure and materials are still in development. Flight behaviour and geometry are approximate. Performance varies with the driver, scene and display.

Terrain adapted from © Kartverket under CC BY 4.0. Contains modified Copernicus Sentinel data 2018 and 2026. Other sources include Statens vegvesen, NASA JPL and USGS. Contains public sector information licensed under the Open Government Licence v3.0. See [data sources and licences](assets/SOURCES.md).
