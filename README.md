# ExploraFly3

A free-flight game built on a custom C++20 and Vulkan engine. Fly the Westland Wyvern S.4 from the cockpit or five exterior mounts over Norwegian fjords, the Isle of Skye, the Namib dunes, Utah canyons and Icelandic glaciers.

[Download v0.4.0 for Linux x86-64](https://github.com/Schnellverstellzirkel/exploraFly3/releases/tag/v0.4.0) · [Flight controls and release notes](RELEASE.md)

![Wyvern in flight](work/frames/21-vz749.png)

## First flight

Run `./fly` from this checkout to select a map. **M** returns to the menu. Use `./fly --fjords` to start in chase view. Press **C** or gamepad **A** to switch between cockpit and chase. Keys **1–6** still select cockpit, fin, port, starboard, chase and orbit directly. Press **F1** for controls, **Tab** to change air start, **R** to reset and **Esc** to exit.

Hold **Shift** for Mach 3 exploration boost. Use **Page Up / Page Down** for throttle. In all six views, right-click to toggle free look and scroll to zoom. Right-click again to recenter at the same zoom. Middle-click resets the lens too. Crashes restart you near the impact. **F8** hides or restores the small controls guide. **F5** saves an unobstructed view. Use `--no-hints` to start with a clean display or `--hints` to include controls in an offline capture.

In the Wyvern cockpit, hold **N** to glance at the flight computer on the left console. Release it to restore your previous direction and zoom. The shaded map follows ground track, with north marked in red, distance rings every kilometre and a pink trail behind you. Read ground track in degrees, ground speed in km/h, altitude and height above ground in metres. The climb bar runs from −10 to +10 m/s. These are game instruments for exploring the fictional archipelago.

**F4** toggles a wide-angle, compressed 1080p glasses feed (native on smaller screens). It keeps your field of view and zoom. The mouse sets a look target. The pilot turns, leans in for a panel check and braces under acceleration. Releasing free look turns the head back to centre. The bottom-right indicator and **F1** show the current state. Start in footage mode with `./fly --fjords --glasses --mount cockpit`.

The pilot in the rear mirror wears clear smart glasses and follows the same head and shoulder motion as your viewpoint. The left corner of the frame carries the F4 camera. The [pilot model](research/pilot/portrait.md) can be overridden locally. Set `FLY_PILOT=default` to capture footage with the stock pilot.

## Kerrville approach

`./fly --airfield` opens at Runway 12 in a Grumman AA-5 Traveler. Watch the measured 31-second approach or press **T** at any moment to fly from the current position. This also works while paused or rolling along the runway.

| Control | During the approach | After taking control |
|---|---|---|
| **P** | Pause or resume | Pause or resume |
| **Space** | Pause or resume | Close the throttle and brake the wheels |
| **W/S**, **A/D**, **Q/E** | | Pitch down/up, roll left/right, left/right pedal |
| **Shift/Ctrl** or **Page Up/Down** | | Move the throttle. Release to hold its position |
| **F** | | Extend or retract the flaps |
| **←/→**, **,/.** | Seek a second or step a frame | |
| **1–5**, **R** | Jump to a station or restart | Return to the recorded approach |

Right-click toggles free look. The wheel changes zoom and middle-click resets the view. **F4** switches between the glasses view and clean optics. **[ / ]** changes time speed. Use the same physical key positions on AZERTY.

Hard impacts bring you back above the site. At the edge of the survey the aircraft returns facing inward. The [live flight model](research/traveler/airframe.md), [tyres](research/traveler/gear.md) and [pilot motion](research/traveler/seat.md) are simulations for play. Collision covers terrain and bridge decks. Trees and buildings have no solid collision yet.

```sh
./fly --airfield --capture runway.png --size 1920x1080 --start 13
./fly --airfield --film approach.mp4 --size 1920x1080 --fps 30 --seconds 31
```

The same controls for `--start`, `--ev`, `--no-glasses` and `--hints` apply to headless exports. The film loops at 31 seconds. The [four-cylinder engine, propeller and tyres](research/sound/piston.md) run in real time and in film exports. Use `--mute` for silence. See [measurements and capture validation](research/traveler/README.md).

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

Terrain adapted from © Kartverket and ÍslandsDEM v1.0 by © Náttúrufræðistofnun under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Contains modified Copernicus Sentinel data 2018, 2022 and 2026. Other sources include Statens vegvesen, NASA JPL and USGS. Contains public sector information licensed under the Open Government Licence v3.0. See [data, changes and licences](assets/SOURCES.md).
