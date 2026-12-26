# Python intake, spinners and oil cooling on the Wyvern S.4

The old circular wing-root caps sat about 81 cm aft and 33 cm outboard of the photographed openings. The old nose had a shallow disk behind four rods. Both errors affected every camera and shadow. The new installation is indexed geometry in the same aircraft buffer. It has no additional per-frame update, draw, descriptor, texture or screen-space pass.

## Evidence and limits

* [Pilot's Notes A.P.4272C-P.N., second edition, part I §7(ii)](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf#page=3) places an oil cooler in each wing leading edge. The two-position electric shutters respond between 40 and 60 °C. Both shutters are modelled in the warm open position. No oil temperature or actuator dynamics are simulated.
* [The same manual, §§13 and 15](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf#page=5) places the air-start coupling forward of the port cooler and describes the introduction of two generators after WL882. The early VZ749 configuration omits the additional generator scoop marked in [this deck photograph of 270](https://i.postimg.cc/CMW05D7k/2--RARE--Original--Royal--Navy--Photo--Westland--Wyvern.jpg). The port gearbox plugs and the relative cowl and spinner widths are visible here. The exact connector inside each opening cannot be identified.
* [Mike Badrocke, Air International, January 1997, cutaway and key](https://aviadejavu.ru/Images6/AN/AN97-1/34-1.jpg) shows the backplate, detachable housing and annulus in items 5–9, liner and screen in 12–16, cooler mouth and outlet mechanism in 19–21, and the windscreen, filler and fresh-air scoop in 53–57. [Issue context](https://aviadejavu.ru/Site/Arts/Art62350.htm) and [three views](https://aviadejavu.ru/Images6/AN/AN97-1/33-2.jpg) help separate the external skin from the components exposed by the drawing.
* [NACA RM E50K24, pp. 2–3 and figure 1](https://ntrs.nasa.gov/citations/19930086451) describes the screened annulus, eleven converging passages and a 180° turn into the reverse-flow compressor. A nominal 60 in behind the rear propeller provides a screen station for this model. That dimension describes an engine test installation. The installed S.4's internal dimensions remain uncertain. The visible front lip is independently placed by the aircraft loft.

The external lip rolls back into a duct around a sloped gearbox housing. Its 64 angular samples match the end of the fuselage in position, normal and paint chart. Different moving groups carry the two rows of eight fasteners and the annular returns. Each return overlaps the inscribed circle of the opposing stationary spindle at every rotor angle. The vent and hinged access cover follow the fixed fairing.

At each wing root an asymmetric D section is swept along the elliptical body. The upper half flares into the wing. A continuous chart wraps the wing paint to the local leading edge. The dark liner narrows through the rolled rim, then expands towards seven folded supports and a recessed heat exchanger. Separate outlet panels, turned lips and links sit on the underside. Dimensions, fastener counts and the number of visible supports are estimates. The mesh stops at the dark screen or core. Fine wire cloth, internal piping, hot-air transport and perforations through the underlying support skin are omitted. At inspection range the small ports show polygonal edges and the deep outlet reads very dark.

## Matched photographic checks

[The airframe survey](../fuselagefit/README.md) registered the original mesh to the scans. `registration.txt` freezes those cameras before the change. The fields after the name are width, height, centre in pixels, scale in px/m, inverse range, then the right, down and toward-camera vectors. `evaluate.py` projects the centroid of the frontmost liner ring from the actual mesh. The baseline uses the old 24-point rim with its repeated endpoint removed. Results use native pixel centres from the upper left.

| Photograph | Side | Mark | Projection | Error in px |
|---|---|---|---|---:|
| [WN334 side](https://aviadejavu.ru/Images6/MY/MY77-7/52-1.jpg) | Port | 340, 284 | 340.10, 282.59 | 1.41 |
| [VZ753](https://aviadejavu.ru/Images6/MI/MI98-2/50-1.jpg) | Port | 230, 359 | 231.18, 359.57 | 1.31 |
| [VZ796](https://aviadejavu.ru/Images6/MI/MI98-2/33-1.jpg) | Starboard | 723, 376 | 720.30, 372.97 | 4.06 |
| [WN334 underside](https://aviadejavu.ru/Images6/MY/MY96-11/11-2.jpg) | Port | 174, 286 | 176.26, 282.06 | 4.54 |
| Same plate | Starboard | 177, 335 | 180.66, 333.69 | 3.88 |
| [VZ757](https://aviadejavu.ru/Images6/MY/MY96-11/10-1.jpg) | Starboard | 698, 294 | 699.52, 297.27 | 3.60 |

The six oil intake marks move from **52.23 to 3.39 px RMS**. The three lateral equipment inlets measured across photographs give 1.19 px RMS, three lower inlet observations give 1.80 px and two starboard gearbox vent observations give 1.89 px. The side views informed the placement. These are calibration residuals. Several openings are partly hidden, the WN334 exposures are correlated and the estimated mark uncertainty is several pixels. Whole-airframe registration RMS runs 2.58–6.07 px. No colour, lighting, markings or rotor phase were fitted to the photographs. The game reads none of the reference data.

## Physical and numerical checks

* In a build containing 113,298 vertices and 165,829 nondegenerate triangles, the whole-airframe winding test found no inconsistent normals. All 64 lip welds coincide within 1 μm and the minimum normal dot is 0.99999994. The spinner test also casts 93 rays through the radial returns.
* Of 635 frontal rays through the intake, 115 see the screen 0.868 m behind the lip. The rest hit the turning walls. All paths terminate. In each oil cooler 24 probes reach a wall, web or core. Two hit folded webs. The deepest reaches 0.394 m behind the rim. The opening centres are (±0.6656, 2.4580, −0.5149) m.
* Integrating the signed edges of 512 transverse triangle cuts gives a minimum duct area of 0.2164 m² near y = 3.914 m and 46.7 mm radial clearance. [NASA Glenn's ideal choked-flow relation](https://www.grc.nasa.gov/www/k-12/airplane/mflchk.html) at 101325 Pa, 288.15 K and γ = 1.4 gives 52.20 kg/s. The NACA report quotes 54.2 lb/s, or 24.59 kg/s compressor capacity. This is a geometric feasibility check. Pressure losses, screen blockage, inlet distortion and propeller slipstream would affect actual flow.
* An object-space horizon integral constrains ambient visibility in the deep annulus. At each of 24 azimuths the outer wall and gearbox bound the transverse slope of rays escaping towards the front. The cosine integral between the bounds is analytic. Enlarging the opening by the shaft eccentricity leaves room for the [full aircraft bake](../aircraftlight/README.md). The result is a scalar cap shared by a ring. [Jiménez et al.](https://www.activision.com/cdn/research/Practical_Real_Time_Strategies_for_Accurate_Indirect_Occlusion_NEW%20VERSION_COLOR.pdf) describe the angular integral idea. [Therrien et al.](https://arxiv.org/abs/2301.11376) explain the limitations of reducing disjoint visibility to horizons. Here only the coherent annular slot receives that treatment.
* `cooling-light` compares the 24-ray GPU bake with 2,048 cosine-weighted rays per sampled triangle centre through the double-precision CPU tree. It omits probes with no exterior ray, including buried support faces. Scalar quantization is monotone, so taking the minimum with a quantized cap recovers the capped scalar from the same uncapped bake, to rounding precision. It does not evaluate directional moments. In 80 inner-wall and screen probes the RMS visibility error fell from 0.0204 to 0.0092. The lip changed from 0.0152 to 0.0145. The cooler error was 0.0251. The largest remaining group error was 0.0956 on the small fittings and backplates, where visibility can change sharply within one triangle. A separate trial on an earlier mesh darkening the small fittings by hand increased visible hardware error from 0.0540 to 0.1809. The released fittings use full geometric visibility.

## Cost

The installation contains 4,114 vertices, 5,656 triangles and 265,344 bytes including 32-bit indices. Replacing the old parts adds **1,652 vertices, 2,384 submitted triangles and 107,904 bytes**. The nondegenerate count increases by 2,544 because the former fans contained 160 collapsed triangles. Extra persistent storage is in the existing mesh. Shadow and colour share that upload. The light bake also sees the extra triangles at startup.

Short longitudinal strips reuse the preceding meridian. [Meshoptimizer](https://meshoptimizer.org/) and [Kapoulkine's locality experiments](https://zeux.io/2024/04/09/meshlet-triangle-locality/) motivate testing locality alongside geometry counts. Reordering the same triangles from complete rows to one meridian at a time reduced distinct vertex references summed over consecutive 64-triangle batches from 5,552 to 4,636. A 32-entry FIFO simulation fell from 5,432 to 4,225 misses. These are locality proxies. Neither is a GPU counter.

The paired test used two independent renderer instances in one process on the RTX 4060 Laptop GPU. One retained the old intake, rods and scoops. The other had the new geometry before the last 132 vertices of fittings, D-section and index-order refinements. Each did 64 warmups and 257 timed frames. The order alternated AB then BA. The same camera, sun, time and rotor phase were used within a pair. GPU timestamps include the complete aircraft passes. Values are median / p95 / p99 in μs.

| View and stage | Previous | New | Median paired difference |
|---|---:|---:|---:|
| 1920 × 1080 chase shadow | 52.48 / 60.51 / 235.94 | 52.74 / 92.64 / 239.23 | +0.35 |
| Chase aircraft colour | 118.91 / 126.98 / 157.70 | 120.83 / 128.00 / 154.62 | +1.02 |
| 1090 × 710 port close-up shadow | 46.14 / 52.06 / 246.30 | 49.63 / 57.76 / 236.54 | +2.11 |
| Close-up aircraft colour | 146.43 / 151.55 / 184.32 | 152.58 / 160.77 / 191.49 | +7.17 |

On the Ryzen 7 7840HS the same revision's warmed append to retained vectors took 123.8 / 157.6 / 187.7 μs at startup. There is no per-frame CPU work in this component. Whole-renderer CPU recording at chase was 129.9 / 248.2 / 308.6 μs before and 128.5 / 249.5 / 311.2 μs after. Timing tails varied under shared host load. In particular the chase shadow p95 rose materially in this run. Later renderer revisions and clock differences prevent treating these timings as a release guarantee.

## Reproduce the final mesh checks

From the repository root, with the game's build prerequisites and Python 3, use the following. The development machine's shared resource wrapper is omitted here. The reference images remain external. The commands generate native Vulkan frames using terrain adapted from [© Kartverket under CC BY 4.0](../../assets/SOURCES.md).

```sh
b=build-cooling
c=.cache/cooling
mkdir -p "$c"
make -s -j2 -f Makefile -f research/cooling/lab.mk -f research/fuselagefit/lab.mk \
    BUILD="$b" "$b/cooling" "$b/cooling-light" "$b/cooling-shot" \
    "$b/wyvern" "$b/fuselagefit" "$b/fuselage-shot" "$b/wyvern-shot"
"$b/wyvern"
"$b/cooling" --time
"$b/fuselagefit" > "$c/model.bin"
python3 -B research/cooling/evaluate.py "$c/model.bin" --camera-dir "$c/matched"
tools/validate "$b/fuselage-shot" "$c/matched/VZ796.txt" "$c/VZ796.png"
tools/validate "$b/cooling-shot" "$c/inspect"
tools/validate "$b/cooling-light" bake "$c/visibility.bin"
"$b/cooling-light" check "$c/visibility.bin"
"$b/wyvern-shot" "$c/chase.png" chase 1 257
```

The timing command measures the current aircraft. The historical paired comparison used a private copy of the pre-change parts. Use the same executable for the visibility bake and its reference check.
