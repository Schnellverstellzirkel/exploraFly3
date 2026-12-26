# ExploraFly3 v0.1.1

Fly the Westland Wyvern S.4 from a cockpit, fin, wing or external camera. Start airborne over Oldedalen, follow the Geiranger bend, pass the Storr on Skye, or head out over the Namib dunes. The first release includes eight air starts, six cameras, wind and engine audio, controller support, replay, screenshots and video export.

This update lowers the aircraft in the two exterior follow views. Press W or Up to push the nose down, and S or Down to pull it up.

## Run on Linux x86-64

Extract the archive into a writable folder and run `./fly`. This build targets Ubuntu 24.04 x86-64 with a Vulkan-capable GPU and current graphics driver. It needs the SDL2, libpng16, libzstd, libstdc++ and Vulkan runtime libraries. FFmpeg is optional for video export.

```sh
tar -xzf ExploraFly3-0.1.1-linux-x86_64.tar.gz
cd ExploraFly3-0.1.1-linux-x86_64
./fly
```

Press **F1** for controls, **1** for the cockpit, **2** for the fin, **Tab** for the next air start, **R** to reset and **Esc** to exit. If memory is tight, try `./fly --single --size 1280x720`.

## Flight controls

| Action | Key or mouse |
| --- | --- |
| Pitch down / up | W / S or Up / Down arrow |
| Roll left / right | A / D |
| Yaw left / right | Q / E |
| Increase / decrease throttle | Shift / Ctrl |
| Airbrake / hold level | Space / hold L |
| Cruise or glide / keyboard assist | G / H |
| Cockpit, fin, port, starboard, chase, orbit | 1–6, C to cycle |
| Look / centre / zoom | Right drag / middle click / wheel |
| Pause / advance a tick | P / period |
| Timing / instruments | F2 / F3 |
| Save screenshot / record / play | F5 / F6 / F7 |
| Fullscreen / vertical sync | F11 / V |

Keys use physical QWERTY positions. On French AZERTY the three flight pairs are Z/S, Q/D and A/E. Focus loss pauses flight. Screenshots and recordings go in `work/runs`. Run `./fly --help` for locations and export options.

## Known limitations

This is the first playable build. Terrain colour, snow, distant vegetation, cockpit exposure, reflections and small aircraft details are still in development. The scenery adapts real surveys into fictional islands. Terrain contact returns you to an air start. Flight behaviour and geometry are approximate. Performance varies with the driver, scene and display.

Terrain adapted from © Kartverket under CC BY 4.0. Contains modified Copernicus Sentinel data 2018 and 2026. Other sources include Statens vegvesen, NASA JPL and USGS. Contains public sector information licensed under the Open Government Licence v3.0. See [data sources and licences](assets/SOURCES.md).
