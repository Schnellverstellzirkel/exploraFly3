# Condensation in a loaded turn

## Reference motion

I stepped through the following clips at their published frame rates. Times refer to playback. The camera, editing and aircraft speeds differ from the Wyvern, so these are qualitative shape and visibility checks.

* In [the Shaw F-16 footage](https://www.dvidshub.net/video/672940/vape-though), a 360 × 348 crop starting at (781,195) in the 1920 × 1080 source shows the clean banked aircraft at about 40.0 s. A broad lobe grows over the wing, bright on one side and grey on the other, clears around 40.55 s and returns. In (194,303)–(602,594) at 13.3–14.5 s, the two thin tip cores and the short broad lobe have distinct lifetimes.
* In [the Avalon Raptor cockpit recording](https://www.dvidshub.net/video/992307/f-22-raptor-aerial-demonstration-team-cockpit-footage-vapor-over-australia), (278,48)–(811,321) at 1280 × 720, the cloud expands across both tail and sky near 2.2 s, leaving the foreground rim clear. It recedes near 2.76 s. A strand remains visible near 3.55 s.
* [NASA §2.3.1 and Fig. 17](https://ntrs.nasa.gov/api/citations/19890002348/downloads/19890002348.pdf#page=10) describe natural condensation as a tracer in humid flight. [Gierens et al.](https://elib.dlr.de/58309/1/i1520-0469-66-2-217.pdf#page=3) relate pressure and cooling to wing loading. Only that pressure argument transfers here. The present droplets are liquid and short lived.

## Model and rendering

The [earlier study](../wyvernlight/README.md) removed the worst stripes but kept the effect in the paint shader. Here the aircraft supplies the shape and strength of the pressure field. Air moves through it.

1. Estimate the dew-point spread from height below the cloud base using the [FAA lifting rule](https://www.weather.gov/media/zhu/ZHU_Training_Page/Met_Tutorials/Weather_Theory.pdf#page=14), about 0.008 K/m. Cover adjusts the deficit. Three scales of moisture variation move with the cloud wind. The game has no local hygrometer.
2. Scale the pressure difference by the signed lift load, mass and area. Apply an elliptical span distribution over the actual section chords. The suction share, tip enhancement and brief transonic pressure term are estimates. Convert the pressure drop to lost spread using isentropic cooling and the local derivative of dew point. An exponentially decaying chord-scale pressure mode sets the depth of the saturated region. A negative load moves it below the wing.
3. Six overlapping volumes per side follow the twist, camber and boost sweep. Backtrace the air in the direction of ground velocity less wind. The local longitudinal scale is the reciprocal of the Bernoulli velocity ratio. This moves the same world-space eddy faster through a stronger pressure field without multiplying absolute time by instantaneous airspeed. The fine detail uses the existing 3D cloud field at a fixed metric scale. [Kim et al.](https://cgl.ethz.ch/Downloads/Publications/Papers/2008/Kim08/Kim08.pdf) motivate coupling advected detail to the larger flow. Here the velocity field is analytic.
4. Sample each tip trajectory every 8 ms. Up to 24 samples retain their own origin, tangent, drift and birth time through wind, roll and acceleration. Allow the core to expand, descend and evaporate within 192 ms. For a first view, seek or discontinuity, reconstruct the missing short arc from current velocity and normal acceleration. Initializing a hard pull after ordinary flying emits only fresh air.
5. [EVER](https://openaccess.thecvf.com/content/ICCV2025/papers/Mai_EVER_Exact_Volumetric_Ellipsoid_Rendering_for_Real-time_View_Synthesis_ICCV_2025_paper.pdf#page=2) and the [compact kernel comparison](https://arcanous98.github.io/assets/data/papers/Gaussian_tracing_meta_TOG.pdf#page=6) informed the bounded ray intervals. One indexed instanced draw rasterizes exit faces, including from inside. Clip against the near plane and the closest opaque depth. The quartic tip profile has a closed-form integral. Three Gauss–Legendre samples integrate the deformed pressure lobes approximately, widening or eroding their edges with the local air.
6. Following [Smolder's integration goals at SIGGRAPH 2026](https://advances.realtimerendering.com/s2026/index.html), render into scene radiance before the propeller and canopy passes, preserving opaque depth in alpha. Use the actual aircraft shadow, sky, live ground probe and cloud and terrain light. Scattering uses a broad forward phase and independent source-over layers. Overlap, the single light sample per ray interval and ordering relative to other transparent objects are approximations. The distant rear-view texture has no separate vapor pass.

## Measurements

I ran single-region game replays at 1920 × 1080, 30 Hz, default pilot, on a Radeon 780M with RADV. The fin clip starts 0.25 s into the recording, covering 51 frames. A pull beginning at 0.4 s reaches 3.65 g at 1.0 s. The table uses the [same fixed wing rectangle](../wyvernlight/README.md) from (440,843) to (665,986), excluding the far edges. For each adjacent frame pair I took the absolute change in 8-bit Rec.709 luma per pixel before resizing. The metric includes real motion and changing light. The 56196c0 fin replay verified. The older cockpit replay diverged at a checkpoint, so cockpit comparisons use 118a3ce onward.

| Build | Mean change | 95th percentile | Changes over 20 | Median GPU ms including capture |
|---|---:|---:|---:|---:|
| 56196c0 | 0.93 | 3.29 | 0.48% | 19.00 |
| 118a3ce | 9.00 | 31.28 | 14.56% | 21.02 |
| Surface test, 87e1daf | 1.43 | 7.14 | 0.36% | 20.79 |
| Air volumes | 2.03 | 11.35 | 1.99% | 21.69 |

At 1.28 s the ordinary route 8 cockpit and port views show a faint patch between pilot and wing. Looking up from orbit, the opaque underside hides it. In a separate stress recording I lowered the base from 2220 to 1750 m and raised cover from .44 to .65. At roughly 1.0–1.5 s, a larger uneven volume obscures the ridge beyond the wing and clears the cockpit rim. This deliberately humid case does not change any route preset. Compared with the smooth first volume, small pockets now cross and break up the outer contour.

| Vapor pass in active frames | Mean ms | Peak ms |
|---|---:|---:|
| Fin | .131 | .231 |
| Chase | .047 | .069 |
| Cockpit | .080 | .120 |
| F4 cockpit | .078 | .119 |
| Port, camera near the lobe | .351 | .948 |
| Humid chase | .136 | .231 |
| Humid F4 cockpit | .446 | .813 |

Except for the fin, these are 45-frame recordings starting at .5 s. A six-fetch detail test cost .764 ms on average in the humid cockpit and produced stronger fine fluctuations. The three-fetch version kept the edge breakup. Short whole-frame timings vary on the shared machine. High coverage remains the costliest case.

The dry Namib pull at 1.6 s, Oldedalen pull at 1.6 s and ordinary route 8 flight at .1 s issue no vapor draw. The 21-frame dry run also logged no vapor stage. The CPU still checks for activation. In a local loop at 10 ms simulation steps, this cost about 0.006 µs in straight flight, 0.041 µs in a dry pull and 6 µs with a full humid wake. After releasing pitch, no volumes remain visible by 4.0 s. The fictional boost produces a brief new pressure pulse around 4.3 s. By 4.6 s only the separate drive effects remain.

## Reproduction

The flight helper checks camera invariance, negative loads, dry air, onset, expiry, seeking and old parcels surviving a boost. The resize mode checks active draws in both frame slots across five sizes with changing glasses mode. Synchronization validation and Vulkan 1.2 SPIR-V validation passed. The ordinary resident rollback and resize test passed. A separate synthetic aircraft trial returned the original full 384 × 216 image exactly. Repeated raw direct and fallback frames at odd sizes differed at a few aircraft pixels in both wet and dry controls.

```sh
make -f Makefile -f research/wingmist/lab.mk build/fly build/wingmist-flight
out=.cache/wingmist
export FLY_PILOT=default
build/wingmist-flight "$out"
tools/validate build/wingmist-flight --resize
for s in wingmist.vert wingmist.frag wyvern.frag glazing.frag; do
    spirv-val --target-env vulkan1.2 "build/shaders/$s.spv"
done
wingmist_flight() {
    build/fly --single --route 8 --size 1920x1080 --fps 30 "$@"
}
wingmist_flight --replay "$out/pull.eft" --start .25 --seconds 1.7 --film "$out/fin.mkv"
for s in chase glance f4 port humid damp orbit; do
    wingmist_flight --replay "$out/$s.eft" --start 1.28 --capture "$out/$s.png"
    wingmist_flight --replay "$out/$s.eft" --start .5 --seconds 1.5 --film "$out/$s.mkv"
done
build/fly --single --route 4 --size 1920x1080 --replay "$out/clear.eft" \
    --start .65 --seconds .7 --fps 30 --film "$out/clear.mkv"
```
