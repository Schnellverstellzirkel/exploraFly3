# ExploraFly3 for Linux

Choose **Free flight** or **Kerrville Airfield** at launch. Press **M** to switch maps.
Use `./fly --fjords` to skip straight to the Wyvern or `./fly --airfield` for the
31-second Grumman Traveler approach to Runway 12. The approach follows a recorded path.
Press **Space** to pause, **comma / period** to step, **left / right** to seek
or **1–5** to jump to a new point. Right-click toggles free look. **F4** toggles the glasses.

```sh
./fly --airfield --capture runway.png --size 1920x1080 --start 13
./fly --airfield --film approach.mp4 --size 1920x1080 --fps 30 --seconds 31
```

The airfield defaults to glasses. Use `--no-glasses` for the clean lens.
The reconstructed glass surround, roof and hardware are 3D surfaces.
Airfield flights and films synthesize the engine, blade passages, wind and landing gear. Use `--mute` for silence. See the [camera study](research/traveler/README.md).

## Wyvern free flight

**Try the roads in Oldedalen, then press Tab for Geiranger and 5 for the new chase view.** The camera keeps the horizon nearly level through gentle turns and leans progressively in steeper banks. Right-click once to look around in any of the six views. Click again to recenter at the same zoom.

- Norwegian roads now shape the ground beneath them. The terrain, verges, vegetation and aircraft collision checks share the same graded surface. Bridge decks keep their clearance over water.
- Individual trees stream around the flight path in both Norwegian regions. Distant trees use silhouettes from the branch models, and nearby crowns cast shadows on the ground.
- Cockpit exposure gives more weight to the scenery when you look out and adapts to the instruments when you look down. The Wyvern has more surface and cabin detail.
- Wind and shelter change the water surface. The new waves break up repeated patterns on long approaches.
- Iceland brings the total to 12 air starts in six regions. Try `./fly --route 6` for Morsardalur or `./fly --route 12` for Icefall.
- This build fixes Vulkan synchronization errors in exposure metering and vegetation updates. It also improves collision checks during the fictional Mach 3 wing sweep. Hold **Shift** to boost.

## Run on Linux x86-64

Extract the archive into a writable folder and run `./fly`. This build targets Ubuntu 24.04 x86-64 with a Vulkan-capable GPU and current graphics driver. It needs the SDL2, libpng16, libzstd, libstdc++ and Vulkan runtime libraries. FFmpeg is optional for video export.

```sh
tar -xzf ExploraFly3-0.3.0-linux-x86_64.tar.gz
cd ExploraFly3-0.3.0-linux-x86_64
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
| Cockpit, fin, port, starboard, chase, orbit | 1–6, C switches cockpit and chase |
| Free look in all views | Right-click to toggle |
| Reset view / zoom | Middle click / wheel |
| Pause / advance a tick | P / period |
| Timing / instruments | F2 / F3 |
| Glasses / controls guide | F4 / F8 |
| Save screenshot / record / play | F5 / F6 / F7 |
| Fullscreen / vertical sync | F11 / V |

Keys use physical QWERTY positions. On French AZERTY the three flight pairs are Z/S, Q/D and A/E. Focus loss pauses flight. Screenshots and recordings go in `work/runs`. Run `./fly --help` for locations and export options.

## Known limitations

The scenery adapts real surveys into fictional islands. Individual forests cover the Norwegian regions. Road grades are estimated, with some rough transitions remaining around steep cuts and bridges. Distant hills can still look smooth, and lake reflections can change as you approach the water. Zoom magnifies the limits of the terrain and mirror resolution. Cockpit exposure and materials are still in development. Flight behaviour and geometry are approximate. Performance varies with the driver, scene and display.

Terrain adapted from © Kartverket and ÍslandsDEM v1.0 by © Náttúrufræðistofnun under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Contains modified Copernicus Sentinel data 2018 and 2026. Other sources include Statens vegvesen, NASA JPL and USGS. Contains public sector information licensed under the Open Government Licence v3.0. See [data sources and licences](assets/SOURCES.md).
