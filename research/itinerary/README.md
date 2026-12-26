# Airborne starts for the Wyvern

These routes exist only on the game's fictional islands. They are unsuitable for navigation. Each start gives the player a trimmed aircraft at 125 m/s, a visible landscape feature ahead and time to decide where to fly. The markers never feed controls.

## Where to start

Use `./fly --route 2 --mount fin` for a left turn through the low fjord. Press **Tab** to change starts, **R** to try again, **1** for the cockpit and **2** for the fin. Add `--single` to alternate between the two views of one island. The game numbers routes from one. The research preview numbers them from zero.

| Game | Route | Local solar date and hour | Sun azimuth / elevation | Cloud base / cover | What to watch for |
|---:|---|---|---|---|---|
| 1 | Oldedalen | Jun 21 12:30 | 193.1° / 51.4° | 2280 m / 0% | Start at the valley photograph's survey position. Descend between the two walls. |
| 2 | Geiranger bend | Jul 15 08:00 | 108.2° / 33.0° | 2150 m / 18% | Follow the left curve into the glint on the channel. |
| 3 | Storr coast | Aug 18 07:00 | 95.4° / 19.3° | 1440 m / 18% | Approach the Trotternish escarpment, then bank away over the coast. |
| 4 | Namib dawn | Sep 22 07:00 | 83.0° / 13.3° | 2600 m / 6% | Turn east toward the rising sun and watch the light cross the right wing. |
| 5 | Green River | Jun 21 08:00 | 87.9° / 37.3° | 2450 m / 15% | Cross the river, turning south between the low sandstone walls. |
| 6 | Morsardalur | Jun 21 17:00 | 267.4° / 27.5° | 2230 m / 14% | Follow a shallow right turn up the valley toward the glacier. |
| 7 | Oldevatnet | Jul 15 11:00 | 160.7° / 48.6° | 2350 m / 18% | Look down the lake in a low right turn. |
| 8 | Vatnedalsvatnet | Jun 21 15:00 | 241.0° / 41.0° | 2275 m / 40% | From the alpine photograph's position, bank 34° right above the lake toward snowfields. |
| 9 | Quiraing | Aug 18 08:00 | 108.8° / 27.1° | 1800 m / 25% | Fly south past the cliffs, turning west across the ridge. |
| 10 | Sossusvlei | Sep 22 17:00 | 277.0° / 13.3° | 2650 m / 8% | Follow a left arc past pale pans and sunlit dune crests. |
| 11 | White Rim | Jun 21 17:00 | 280.6° / 25.7° | 2650 m / 7% | Bank 31° around the mesa and watch the river appear beneath the right wing. |
| 12 | Icefall | Jun 21 07:00 | 92.6° / 27.5° | 1970 m / 27% | Descend along the ice and watch the outwash plain open ahead. |

The two photograph starts retain the fitted positions and initial horizontal direction. The aircraft flies a shallow approach. The selected mount, bank and airframe angle of attack set its actual view.

The Dunes island draws on the [Namib Sand Sea](https://whc.unesco.org/en/list/1430/). [NASA's Sossus Vlei overview](https://science.nasa.gov/earth/earth-observatory/tsauchab-river-and-sossus-vlei-lakebed-namibia-42396/) helps locate the pale dry pans among the dune ridges.

The Canyon island adapts southern Utah's [Island in the Sky](https://www.nps.gov/cany/planyourvisit/islandinthesky.htm). The [Grand View Point geological account](https://www.nps.gov/places/grand-view-point-carving-the-canyons.htm) describes the sandstone benches above the [Green and Colorado rivers](https://www.nps.gov/cany/planyourvisit/rivers.htm). Water heights and coastlines follow the game terrain.

The Tundra island uses southeastern Iceland around [Skaftafell](https://www.vatnajokulsthjodgardur.is/en/areas/skaftafell). Look for the contrast between [outlet glaciers](https://www.vatnajokulsthjodgardur.is/en/areas/skaftafell/m2-morsarjokull), the steep walls of [Morsárdalur](https://www.vatnajokulsthjodgardur.is/en/areas/skaftafell/destination-morsardalur) and the [Skeiðarársandur outwash plain](https://www.vatnajokulsthjodgardur.is/en/areas/skaftafell/skaftafellsheidi-s3).

### Three turns to try

The low passes follow one curve. The next bend is up to you. Try these with default cruise and keyboard assist on. Leave the exploration drive off. **F3** shows bank. Watch the shore and adjust as the turn develops.

| Start | Near the end of the first minute | In-game cue |
|---|---|---|
| Geiranger bend | About 72 s | As the next reach opens to the right, reverse the left bank. Aim for about 30° right. |
| Green River | About 60 s | Ease out of the right turn to follow the southbound channel. Aim for wings nearly level. |
| Oldevatnet | About 63 s | Roll left to keep the narrow lake ahead. Aim for about 17° left. |

These are steering examples for the game. With no input, some routes meet rising terrain shortly after the tested interval. **L** levels the aircraft without checking the terrain. See [controls](../devices/README.md) and [keyboard response](../handling/README.md).

## Integration

[The header](../../engine/itinerary.hpp) contains the launch table. Each entry supplies a name, region ID, a local offset in metres, three air-relative launch angles in radians, a sun direction, cloud base and cover, and four local waypoints. The aircraft position resolves against the loaded atlas and uses game sea level as its vertical reference. Skip entries for missing regions. An independent `loadSurvey` import can share the fjord climate while having completely different terrain, so it matches no route. On a jump, set the light before sampling the wind.

```cpp
const auto &r = fly::itinerary::routes[index];
if (auto p = r.position(field)) {
    scene.light.sun = wind.sun = r.sun();
    scene.weather.base = r.base;
    scene.weather.cover = r.cover;
    auto flow = wind.sample(field, *p, seconds);
    plane = fly::launch(*p, r.bearing, r.slope, r.bank, 125., flow);
}
```

All inputs to the position lookup are existing metadata. It examines at most sixteen region IDs, reads no height samples and allocates no storage. Once launched, remove the itinerary from the frame loop. The speed controller and the actual aerodynamic trim determine pitch and power. The three angles describe the velocity path through the air. In a crosswind the ground track differs from the bearing.

## Why some seemingly good camera angles were rejected

A survey camera can point down a steep hillside. A mount bolted to a moving airframe has a different constraint. At the original Storr study point (10960, −8920, 485), keeping the 335° camera bearing as the level flight bearing intersected the game terrain after about 14 seconds in a development build. At (−4400, 9230, 59), launching on the 113° fjord view heading intersected a cliff at about 30 seconds. Raising the aircraft until it cleared every ridge would have removed most of the close foreground motion.

[He, Liu and Ji, 2026](https://doi.org/10.3390/drones10050380) evaluate viewpoints and the transitions between them. Here the camera has fixed rig extrinsics. The design variable is the airplane's initial state. [Lim et al., 2024](https://arxiv.org/abs/2401.04831) characterize usable terrain paths through feasible circular sections. [Lim et al., 2025](https://arxiv.org/abs/2503.00706) and [Schopferer, 2026](https://arxiv.org/abs/2611.08004) show why wind changes the ground geometry of a sustained bank. Their terminal-state guarantees do not transfer to this game. The aim here is a tested short approach with a reserve at the end.

For the tight low-level passes, [search.cpp](search.cpp) thresholds the actual game survey at a candidate altitude minus a clearance allowance. It computes a clipped chessboard distance transform using a forward and reverse sweep. This square footprint bounds lateral displacement independently along both map axes. See [Rosenfeld and Pfaltz](https://doi.org/10.1016/0031-3203(68)90013-7) and [Meijster, Roerdink and Hesselink](https://pure.rug.nl/ws/portalfiles/portal/3059926/2002CompImagVisMeijster.pdf). The 16 MiB scratch grid exists only during offline selection.

At each search scale, integrate one candidate arc for each bearing and bank using the steady turn rate g tan(bank) / 125. Reuse its XY displacement for up to 169 candidate starts. Score the smallest half-width first and the average width second. Test both a calm trajectory and the arc displaced by 1.35 times the local mean launch wind. This inexpensive estimate only ranks candidates. It samples two wind cases at half-second spacing and omits roll drift, variable thrust, changing airflow and aircraft response.

The difference matters even at cruise. Integrating a 125 m/s air-relative arc analytically with constant turn rate ω and initial bearing h gives horizontal displacement 125 / ω × (cos h − cos(h + ωt), sin(h + ωt) − sin h). At Geiranger the 60-second prediction in calm air is (6221, −1922) m. The rounded full-model marker in default wind is displaced (6445, −1786) m, 262 m away. At Oldevatnet the discrepancy is 175 m. A clear path for a simplified arc gives little confidence about a narrow valley in actual gameplay.

## What the camera sees

The [survey of camera and trajectory optimization](https://www.mdpi.com/2078-2489/17/9/911) distinguishes aircraft-mounted optics from independently steerable cameras. [Landscape visibility analysis](https://www.mdpi.com/2076-3417/14/6/2436) describes why projected size and viewing angles matter when comparing terrain. For this simulator it helps to separate three questions. How much close terrain is visible? How quickly does it move across the view? How much is shaded by a ridge?

[The visibility tool](visibility.cpp) samples a 32 × 12 grid over the top two thirds of the 16∶9 fin view at 0, 10, …, 60 seconds. It intersects the single survey tile and sea to 15 km, incorporating the renderer's Earth curvature. Near means within 1 km. For a unit ray **r**, ground velocity **v** and hit distance d, the angular speed from translation is |**v** × **r**| / d. The 90th percentile includes zero for rays with no hit. A second ray rises from half a metre above each hit toward the sun to test terrain shading.

These are geometric diagnostics. Rotational motion, aircraft occlusion, atmospheric attenuation, cloud shadow, vegetation and adjacent tiles are omitted. Elevated lake surfaces count as terrain. Inspect actual rendered frames to decide which paths have a useful foreground, clear landmarks and room for the player to steer.

Geiranger bend and Oldevatnet place similar amounts of nearby terrain and water in frame. The fjord gives much faster apparent motion and stronger alternation between sun and shadow. Oldedalen gives the longest, slowest valley view. The last two columns describe the approximate cloud base angle and green transmission at 5 km from the aircraft's initial altitude.

| Route | Near | Unshaded | Motion p90 | Base at 5 km | Transmission |
|---|---:|---:|---:|---:|---:|
| Oldedalen | 3.6% | 85.2% | 2.79°/s | clear | 0.929 |
| Geiranger bend | 45.1% | 69.6% | 14.63°/s | 22.4° | 0.877 |
| Storr coast | 7.3% | 99.9% | 3.50°/s | 10.4° | 0.912 |
| Namib dawn | 26.2% | 88.5% | 6.94°/s | 24.2° | 0.902 |
| Green River | 28.3% | 82.9% | 6.46°/s | 24.0° | 0.891 |
| Morsardalur | 29.9% | 91.5% | 6.94°/s | 21.4° | 0.895 |
| Oldevatnet | 44.0% | 98.2% | 9.50°/s | 24.0° | 0.881 |
| Vatnedalsvatnet | 9.0% | 98.8% | 4.18°/s | 7.7° | 0.940 |
| Quiraing | 15.8% | 99.5% | 4.83°/s | 15.2° | 0.908 |
| Sossusvlei | 15.0% | 90.3% | 4.26°/s | 23.0° | 0.913 |
| White Rim | 22.9% | 79.1% | 6.45°/s | 23.6° | 0.909 |
| Icefall | 30.2% | 95.5% | 8.52°/s | 13.8° | 0.922 |

### Measuring terrain visibility

The [survey ray test](terrain-ray.hpp) uses a two-dimensional version of [Amanatides and Woo's traversal](https://www.cse.yorku.ca/~amana/research/grid.pdf). The four heights of a cell describe a [bilinear patch](https://www.pbr-book.org/4ed/Shapes/Bilinear_Patches). For a straight ray, both the local X and Y coordinates are linear functions of distance. The signed height above this patch is therefore quadratic. The quadratic curvature correction in [grid.glsl](../../shaders/grid.glsl) changes only the coefficients. Solve for the first contact in each crossed cell, expanding around its entry point. The highest corner bounds each patch, so most cells need no root calculation. The sea intersection limits traversal even beyond the survey edge.

[The ray test cases](checkray.cpp) include a crossing inside a single saddle where both ends of a ray segment are clear, grid corners, axis-aligned rays and entry from outside the tile. On a deterministic rough grid, 10,000 synthetic rays gave 8,012 hits with a maximum height residual of 5.72 × 10⁻¹¹ m. A separate 0.1 m march over the first 120 m missed three of those contacts. Every detected bracket contained a contact or had a nearer one.

For comparison, `--coarse` samples at 10 m and bisects the first bracket. `--fine` does the same at 2.5 m. Across the first ten starts, the 10 m march reported 84.6% unshaded hits on Green River, the 2.5 m march 83.1% and the cell test 82.9%. The 90th percentile angular speeds agreed to 0.01°/s. A single pinned run with five tile decodes and ten simulated approaches took 0.846 s, 1.618 s and 0.648 s respectively. The cell test is the default for this offline tool.

## Verification

[The offline test](../../tests/itinerary.cpp) uses the engine's own launch and 240 Hz integrator. Each tick samples wind at the predicted midpoint in space and time, including turbulence and thermal lift. The stick stays neutral. The nominal atlas has Skye, Olden, Canyon in the south and Tundra, Fjord, Dunes in the north. Fjord is centred at the origin. A separate metadata test checks all atlas translations and absent regions. To bound memory during the physics runs, decode one 4096² tile at a time and place it at either its atlas location or the origin.

For each group of sixteen ticks, retain the extrema of **every** simulated position, including the previous group's endpoint. Expand its XY bounding box by 50 m on each side. Enumerate all 10 m terrain cells touched by the box and take the largest of their corner heights and zero. Bilinear interpolation inside each cell is a convex combination of those four samples. The [detailed collision surface](../../engine/contact.detail.hpp) constrains its fine vertices to the same range. Subtract the maximum from the minimum aircraft-centre altitude during that group. The result is a conservative lower bound over the piecewise-linear tick path, including intervening points. The all-tick centre clearance uses bilinear terrain. The preview instruments use the game's detailed contact height including the lake mask.

Each launch has four approximate waypoints spaced at 15-second intervals in the nominal atlas wind at time zero. Straight segments between them cut inside the turns. Test those chords independently using overlapping swept boxes with a maximum segment length of 10 m. Actual flight requires a continuous turn. The test also covers 15 seconds of neutral flight beyond the final marker, giving a total of 75 simulated seconds per trial.

The 60 m minimum clearance requirement is a game design margin relative to the terrain grid or sea plane. It leaves space for the aircraft and ordinary scenery detail. The verifier does not bound individual trees, buildings, breaking waves, transient visual LOD changes, arbitrary pilot inputs or every possible wind. Time offsets in the extended test are 0, 5.75, 23, 91.4, 352.8, 1800 and 12998 seconds in both placements, plus a calm run. The two placements coincide for Fjord, which is tested once per epoch. The bounds apply to those samples, with the current default strength and turbulence.

The test checks the nominal marker error against 1 m and all sampled default-wind marker errors against 125 m, one second of cruise distance. Airspeed must stay between 110 and 140 m/s for the first minute. The aircraft centre must remain at least 150 m below cloud base. `--atlas` decodes the complete map and replays the seven wind epochs plus calm at the actual atlas positions. `--phases NUMBER` probes one route every 337.5 seconds over six game hours, with 64 launch times plus calm at the same atlas position on a single decoded tile. This sampling does not provide a probability of collision.

The 166 extended launches, 96 full-atlas launches and 780 phase trials passed. They deliberately overlap at time zero and in calm air. First-minute airspeed ranged from 121.5 to 129.0 m/s, simulated load from 0.81 to 1.42 g and absolute bank reached 34.1°. Peak nominal marker error was 0.7 m. No launch entered separated flow. All 34 smoke trials and the ray test also passed with Clang 18 and the undefined-behaviour and float-cast-overflow sanitizers.

The table reports metres. Centre and swept clearance are minima over the first minute. Reserve covers the next 15 seconds. Chord covers the straight segments between the start and the rounded markers. Drift is the largest three-dimensional displacement from a marker at its nominal time across the sampled default winds and placements.

| Route | Centre | Swept | Reserve | Chord | Drift |
|---|---:|---:|---:|---:|---:|
| Oldedalen | 479.5 | 412.1 | 519.4 | 412.1 | 99.2 |
| Geiranger bend | 88.7 | 88.7 | 88.9 | 89.0 | 58.8 |
| Storr coast | 159.7 | 147.1 | 490.3 | 174.0 | 92.9 |
| Namib dawn | 104.6 | 101.9 | 154.8 | 108.0 | 123.3 |
| Green River | 105.0 | 99.5 | 106.6 | 102.4 | 119.1 |
| Morsardalur | 139.4 | 138.4 | 113.0 | 139.8 | 105.9 |
| Oldevatnet | 101.7 | 90.6 | 87.6 | 93.4 | 103.7 |
| Vatnedalsvatnet | 133.0 | 124.5 | 133.5 | 119.6 | 91.2 |
| Quiraing | 108.4 | 101.5 | 146.1 | 115.2 | 82.2 |
| Sossusvlei | 121.0 | 97.0 | 97.9 | 99.9 | 68.2 |
| White Rim | 117.5 | 114.4 | 178.8 | 123.3 | 88.1 |
| Icefall | 109.5 | 106.1 | 95.9 | 109.6 | 85.6 |

[The integration check](compare.cpp) advances the actual game and the offline trial in parallel. On each jump it confirms the selected route, matched sun and clouds, pilot input and reset. It checks aircraft positions at every tick and compares all four physical camera mounts at 15-second intervals, including the pilot's glasses and head motion. At the end of each run, the test begins deploying the fictional exploration drive and checks that the next launch clears it. Single-island mode must cycle to the alternate and back. The two paths agreed exactly at 216,012 sampled aircraft positions and 576 camera checks, testing both the physics tick and a half-tick ahead. The test opens neither a window nor a sound device.

The `--turns` test feeds a single simulated key press through [the actual keyboard assist](../../engine/handling.hpp) with the [live roll response](../../engine/rates.hpp) enabled. For each turn it varies the onset by −1, 0 and +1 second and the duration by −25, 0 and +25 ms, with the seven default wind epochs in the atlas. This gives 63 cases per turn. It measures the same swept terrain clearance from one second before the nominal press. Power stays at default cruise. In the actual game the player makes all control inputs.

| Start | Test input | Tested through | Minimum swept clearance | Peak simulated load |
|---|---|---|---|---|
| Geiranger bend | Right for 157 ticks (654 ms) at 72 s | 95 s | 83.2 m | 1.32 g |
| Green River | Left for 300 ms at 60 s | 88 s | 82.5 m | 1.22 g |
| Oldevatnet | Left for 450 ms at 63 s | 88 s | 77.3 m | 1.18 g |

The timing tolerance is narrow. Starting the nominal Geiranger right roll at 70 s reduced the swept bound to about 11 m over the seven wind epochs. Turning early cuts across the point of land on the inside of the bend. These examples apply to the stated wind model and control curve. Calm air, other control settings and earlier inputs change the approach.

### Trees and buildings at Olden

The [scenery check](obstacles.cpp) loads the same [forest pages](../../engine/forest.cpp), [building placements](../../engine/villages.cpp) and [bridges](../../engine/lanes_bridge.cpp) as the game. A separate 32 MiB grid records the top of each occupied 10 m cell, rounded upward to the next height code. It starts as a copy of the ground, leaving the actual wind and height queries unchanged. Every swept box enumerates all four corners of each crossed cell. Writing an obstacle height at the southwest corner is sufficient to include it and can also make adjacent cells more conservative.

The [branch vertex decoder](../../shaders/branches.glsl) bounds local horizontal coordinates by 1.5 times the crown radius on each axis and vertical coordinates by 1.125 times tree height. A horizontal extent of 1.5 √2 times crown radius covers every yaw. Buildings use their enclosing culling spheres, bridges their full vertex bounds, each expanded by 10 cm on every axis. The development survey contained 552,391 trees, 120 roofs and three bridges.

Over 71 launches per route at Olden's atlas coordinates, including calm, the 64 phase samples and six additional epochs, the 75 s swept bound on Oldedalen stayed at 412.1 m. On Oldevatnet, the minimum changed from **87.6 m over ground to 70.6 m over scenery**. For scale, the furthest vertex of the static Wyvern mesh was 7.276 m from its origin. Allowing a 10 m aircraft radius leaves 60.6 m at the lower pass. This is a geometric check of those assets and sampled neutral flights. It excludes shader animation, wave crests, grass, other islands and the separate manual inputs above.

## Cost of changing locations

[The CPU benchmark](bench.cpp) walks the resident atlas in route order. Lookup alone and lookup with sun direction use 4,096 timed batches of 128 queries each. A full launch constructs a fresh flight including wind sampling and aerodynamic trim on the corresponding decoded tile. Each route has 2,048 individually timed launches with successive start ticks. All three tests discard 256 warm-up batches and keep a checksum. The measurements include timer and loop overhead.

[The renderer benchmark](transition.cpp) cycles through the same fin views three times, first with the Geiranger sky, then with the route-specific sun and finally with the complete weather settings. It resets the optics on every jump, keeps the atlas resident and uses Vulkan timestamps at 1280 × 720. Each case discards 12 frames and measures 120 jumps. CPU recording includes command buffer setup, the optics reset and renderer commands. It excludes waiting on fences, submission, loading, display and input. The GPU measurements include the entire rendered frame. The shadow and cloud lighting columns show two parts of that total. Their distributions include zero when the relevant work is skipped.

The launch table sends no new per-frame GPU data. Changing the sun invalidates [the terrain shadow](../../engine/shadow.cpp). A [full sweep](../../shaders/shadow.comp) writes one R32F value per source sample, 64 MiB on one island or 384 MiB on the six-region atlas. The R16 terrain textures already occupy 32 or 192 MiB. Changing nonzero cloud cover can regenerate [the cloud volume](../../engine/clouds.cpp), a 512 × 512 × 32 RGBA8 field of 32 MiB plus supporting textures. These are logical image sizes. Hardware traffic also depends on filtering, separate passes, compression and cache behaviour.

The 12 routes occupy 1,536 bytes plus their names. On one pinned Ryzen 7 7840HS thread, nearest-rank p50 / p95 / p99 lookup took 3.37 / 3.45 / 5.09 ns, or 20.98 / 21.21 / 33.34 ns with the sun calculation. Across all routes the launch medians ranged from 1.302 to 1.553 μs. The highest route p99 was 2.044 μs.

The following measurements are milliseconds per jump on the single Fjord tile, using an RTX 4060 Laptop GPU on Linux. Each cell gives p50 / p95 / p99. They describe a development build on a shared machine. These jumps deliberately force camera cuts and frequently invalidate cached lighting. Continuous flight and full-atlas cuts have different costs.

| Sky change | CPU recording | GPU frame | Terrain shadow | Cloud lighting |
|---|---:|---:|---:|---:|
| None | 0.122 / 0.212 / 0.593 | 1.560 / 3.804 / 6.206 | 0 / 0 / 0 | 0 / 0 / 0 |
| Sun | 0.154 / 0.206 / 0.407 | 2.532 / 3.741 / 5.237 | 0.535 / 0.875 / 1.725 | 0.821 / 0.980 / 1.944 |
| Sun and cloud settings | 0.182 / 0.253 / 0.308 | 3.824 / 5.100 / 6.198 | 0.541 / 0.558 / 1.537 | 2.097 / 2.585 / 3.293 |

The Iceland measurements used the staged final height file. Route selection there used geometric camera and illumination measurements while the regional material was pending.

## Reproduction

```sh
.cache/reserved make -s -j2 -f Makefile -f research/itinerary/lab.mk BUILD=build-itinerary \
    build-itinerary/itinerary build-itinerary/itinerary-search build-itinerary/itinerary-bench
env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary --extended
env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary --atlas
env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary --turns
for route in $(seq 1 12); do
    env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary --phases "$route"
done
env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary --waypoints
.cache/reserved taskset -c 14 build-itinerary/itinerary-bench
echo '-3650 9400 90 149 -17.5 76 80' | \
    env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary-search assets/fjord.efh
echo '4750 -2500 120 350 6 80 75' | \
    env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary-search assets/olden.efh
```

The two search commands take local X, Y, altitude, bearing and bank in degrees, desired clearance and seconds. Use the actual 240 Hz checker before accepting any result. Re-evaluate the markers if the flight model, wind model, height assets or atlas origin changes.

On the Ryzen 7 7840HS, a single pinned thread took 0.137 s for the fjord search and 0.140 s for the lake, including file load. These individual timings are order-of-magnitude checks. The best estimates of minimum half-width were 160 m and 140 m respectively. The more expensive dynamic verifier then tested a 50 m margin on each side.

Consecutive seeds at the same altitude minus clearance reuse the previous distance transform. Varying the fjord starting X through −3850, −3650, −3450, −3250 m in one invocation took 267 ms median over three runs. Rebuilding the grid after every seed took 465 ms. Every reported candidate was identical. This optimization affects offline route selection only.

```sh
.cache/reserved make -s -j2 -f Makefile -f research/itinerary/lab.mk BUILD=build-itinerary \
    build-itinerary/itinerary-preview build-itinerary/itinerary-transition \
    build-itinerary/itinerary-visibility build-itinerary/itinerary-ray-check \
    build-itinerary/itinerary-compare build-itinerary/itinerary-obstacles
env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary-compare
env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary-obstacles
env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary-ray-check
env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary-visibility
env FLY_JOB=cpu .cache/reserved build-itinerary/itinerary-visibility --fine
mkdir -p .cache/itinerary
.cache/reserved taskset -c 14 tools/validate build-itinerary/itinerary-preview \
    .cache/itinerary/flight 0 fin 960 0 15 45
.cache/reserved taskset -c 14 tools/validate build-itinerary/itinerary-preview \
    .cache/itinerary/crossing 1 fin 640 --history 0 15.004 30.008
.cache/reserved taskset -c 14 build-itinerary/itinerary-transition
.cache/reserved taskset -c 14 build-itinerary/itinerary-transition --atlas
```

The preview accepts a file prefix, zero-based route number, mount, width and ascending times. Choose `fin`, `port`, `starboard`, `cockpit` or `all`. It samples the flight model and renders the aircraft, terrain and atmosphere directly in Vulkan at the tile's atlas coordinates. Surrounding islands are omitted from this inspection pass. The preview uses the game's [stabilized mounts](rig.hpp), automatic exposure and simulated propeller phase. Whole-second frames can coincide in propeller phase at 1200 rpm.

For comparison, supply several route indices from one island separated by commas. Each requested view resets temporal history while retaining the resident terrain, pipelines and aircraft. This keeps lighting comparisons on one build with one terrain decode.

A freshly cut frame cannot show how [temporal antialiasing](https://www.leiy.cc/publications/TAA/TemporalAA.pdf) handles motion. The `--history` option adds a short [pre-roll](https://dev.epicgames.com/documentation/unreal-engine/setting-up-preroll) ending on the requested physics tick. It renders up to twelve earlier stabilized frames at 120 Hz, covering 100 ms of motion with the actual flight model and fewer frames near launch. The 25-tick ring retains the odd ticks between frames. A Geiranger frame at 15.004 s produced identical PNG bytes alone and in a sequence with overlapping windows. This tests a short history after a cut. Exposure in continuous play may adapt over a longer interval.

## Sources and limitations

Dates and times refer to approximate local apparent solar time, independent of the gust or cloud clock. Solar vectors use [NOAA's solar geometry equations](https://gml.noaa.gov/grad/solcalc/solareqns.PDF), with the survey centre latitude and the grid convergence correction for Norway. Atmospheric refraction, the change in latitude across each tile and the change in declination over the day are neglected. The cloud setting describes fractional ground cover, with the base in game metres. The renderer controls the low-altitude aerosol layer. Keep its default profile. Scene density controls terrain mesh detail.

Clouds drift toward about 68° at 7.2 m/s under the default wind. At 5 km horizontal distance the cloud base appears near 22° above the horizon at Geiranger and near 8° at Vatnedalsvatnet. The latter places the cloud layer close to the high skyline. Actual cloud shapes, coverage and gaps evolve with simulation time.

No separate fog is added on jumps. At the time of selection the [aerial perspective shader](../../shaders/mist.comp) included a coastal extinction term of 0.011 exp(−h / 0.38) per km at altitude h in km. Including [molecular and aerosol losses](../../engine/air.hpp), a horizontal 5 km path had estimated green transmission 0.877 at the low fjord start and 0.940 at the alpine start. This is a Beer–Lambert estimate for constant height. Weather is an artistic choice and does not recreate historical conditions.

Norwegian terrain adapted from [© Kartverket](https://www.kartverket.no/), DTM 10, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [source data and modifications](../../assets/SOURCES.md). Skye and Dunes use [NASA JPL NASADEM](https://doi.org/10.5067/MEaSUREs/NASADEM/NASADEM_HGT.001). Regional terrain contains modified Copernicus Sentinel data 2018 and 2026, U.S. Geological Survey elevation data and public sector information licensed under the Open Government Licence v3.0. See [regional credits, dates and modifications](../regions/README.md). These are stylized game islands. The data providers have not endorsed this project.
