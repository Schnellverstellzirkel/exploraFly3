# ExploraFly3 v0.4.0 for Linux

**You can take over the Kerrville landing.** Choose **Kerrville Airfield** or run `./fly --airfield`, then press **T** at any point in the 31-second approach. You inherit the Traveler’s motion, power and view. Fly the final turn, land, or open the throttle and go around. Hard impacts return you to the air near the field.

## Kerrville Airfield

- Use **W/S** to pitch down/up, **A/D** to roll and **Q/E** for the pedals. **Shift/Ctrl** or **Page Up/Page Down** change the throttle. Release to hold power. Press **F** for flaps. **Space** closes the throttle and brakes on the ground.
- Right-click toggles free look. Scroll to zoom, middle-click to reset. **F4** switches between the glasses camera and clean optics. **P** pauses either mode.
- During the recorded approach, **Space** also pauses. Left/right seek a second and comma/period step a frame. **1–5** return to preset stations and **R** restarts the approach. **M** returns to map selection.
- The runway, taxiways, vegetation, cockpit, propeller, windshield and moving shadows are rendered in the game. The approach follows a measured path. The downloadable game contains no reference video. Engine, wind and tyre sounds respond to the flight.

```sh
./fly --airfield --capture runway.png --size 1920x1080 --start 13
./fly --airfield --film approach.mp4 --size 1920x1080 --fps 30 --seconds 31
```

Film exports follow the approach and loop after 31 seconds. The airfield starts in glasses mode. Add `--no-glasses` for the clean lens or `--mute` for silence.

## Wyvern free flight

Choose **Free flight** or run `./fly --fjords`. Try the fjords in chase view, then switch to the cockpit and hold **N** to check the moving map. Release it to return to the same view. Press **C** to switch between cockpit and chase.

- Norwegian cliffs gain surveyed relief, folded rock faces, mineral grain and vegetation rooted on the new surface. The two Norwegian regions have more detailed branch silhouettes, shorelines and ground cover.
- The pilot turns and leans with the camera. **F4** adds wide-angle optics, exposure, movement and the look of compressed 1080p footage. **F8** hides the controls guide.
- Wing condensation follows lift and moisture. Water responds to the wind and shelter. Crashes return you near the impact.
- There are 12 air starts in six regions. Try `./fly --route 6` for Morsardalur or `./fly --route 12` for Icefall.

## Run on Linux x86-64

Extract the archive into a writable folder and run `./fly`. This build targets Ubuntu 24.04 x86-64 with a Vulkan-capable GPU and current graphics driver. It needs the SDL2, libpng16, libzstd, libstdc++ and Vulkan runtime libraries. FFmpeg is optional for video export.

```sh
tar -xzf ExploraFly3-0.4.0-linux-x86_64.tar.gz
cd ExploraFly3-0.4.0-linux-x86_64
./fly
```

Press **F1** for controls, **1** for the cockpit, **2** for the fin, **Tab** for the next air start, **R** to reset and **Esc** to exit. If memory is tight, try `./fly --single --size 1280x720`.

## Wyvern controls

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

The Wyvern scenery adapts real surveys into fictional islands. Kerrville is a playable reconstruction with differences in light, geometry and timing from the pilot footage. Trees and buildings have no solid collision. Individual forests cover the Norwegian regions. Road grades are estimated, with some rough transitions remaining around steep cuts and bridges. Distant hills can still look smooth, and lake reflections can change as you approach the water. Zoom magnifies the limits of the terrain and mirror resolution. Cockpit exposure and materials are still in development. Flight behaviour and geometry are approximate. This game is for entertainment only. Performance varies with the driver, scene and display.

Terrain adapted from © Kartverket and ÍslandsDEM v1.0 by © Náttúrufræðistofnun under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Contains modified Copernicus Sentinel data 2018, 2022 and 2026. Other sources include Statens vegvesen, NASA JPL and USGS. Contains public sector information licensed under the Open Government Licence v3.0. See [data sources and licences](https://github.com/Schnellverstellzirkel/exploraFly3/blob/v0.4.0/assets/SOURCES.md).
