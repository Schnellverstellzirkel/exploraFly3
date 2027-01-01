# Fjord reflections, windrows and shallow water

Horizontal stripes in the route 2 chase view predate the six changes
after `56196c0`. Isolating light terms showed the stripes in the wind
response, with little contribution from the water body or air. The surf
and caustics in `e497fe1` also produced closed foam contours seen from
500 m over open sea and a grid on the bottom of a sheltered bay.

## Observations

Native crops show short breaking crests in the [ship view](https://commons.wikimedia.org/wiki/File:View_from_ship_of_Geirangerfjord,_Norway.jpg),
long vertical reflections in [calm Geirangerfjord](https://commons.wikimedia.org/wiki/File:Geirangerfjord_10_2018_3354.jpg)
and distinct patches in the [high harbour view](https://commons.wikimedia.org/wiki/File:Geiranger_Fjord_Norwegen.jpg).
The [2012 video](https://commons.wikimedia.org/wiki/File:Geirangerfjorden.webmhd.webm)
crosses a ship wake and stiller water at 10–18 s. I measured from 16.89 s,
away from the ship. These unregistered references have different winds,
viewpoints and exposures.

In each 270 × 94 crop, contrast is the standard deviation of display Y
in 8-bit codes. Average each row, subtract Gaussian-smoothed profiles
at 1 and 8 pixels and take the RMS. Divide by contrast to estimate the
prominence of coherent horizontal bands. Average over frames.

| Source | Contrast | Row RMS | Ratio |
|---|---:|---:|---:|
| Ship | 20.43 | 3.16 | .155 |
| Calm October water | 7.37 | .40 | .054 |
| High view | 3.00 | .26 | .085 |
| Handheld pan, 14 frames at 29.97 Hz | 12.81 | 1.69 | .132 |
| Chase, 56196c0 | 5.27 | 2.03 | .384 |
| Chase, 118a3ce | 4.99 | 1.94 | .388 |
| Chase, revised | 4.24 | .68 | .160 |

The chase run covers 28 frames at 60 Hz. Alternate frames also give
.160. Fine detail perpendicular to the rows remains low at .42 codes RMS
against 1.60 for the pan. A reflected cloud brightened from 161 to 185
mean Y. Its 99th percentile absolute change between frames fell from
114.85 to 73.09. This includes legitimate image motion.

With heading 139°, pitch −6° and 9° vertical field of view on the same
moving camera, the lower zoom crop changed by 24.40, 22.91 and 15.47
codes at that percentile over 16 frames. Unrestricted normal offsets
gave 56.25. Mean absolute change remained 2.60 against 2.53 in `118a3ce`.
I also checked a 1.5° view at −4.8° pitch and a banked Olden pass.

## Physical model and limits

* Stretched gusts previously affected both speed and amplitude. Shorter
  eddies advect at different speeds and fade with the projected footprint.
  The nominal 31 m convergence spacing lies within the 15–50 m measured by
  [Chang et al.](https://pure.au.dk/ws/files/166948580/AerostatF14_v28_clean.pdf#page=4).
  Open convergence lines collect bubbles and damp short waves, informed by
  [2026 wind-tank measurements](https://bg.copernicus.org/articles/23/2101/2026/).
  Extending film damping to every wind lull increased chase row RMS to
  .94. The selected model confines it to the convergence lines.
* Following [Bruneton et al.](https://doi.org/10.1111/j.1467-8659.2009.01618.x)
  and the [2025 SIGGRAPH water filtering discussion](https://advances.realtimerendering.com/s2025/content/Advances%202025%20-%20Raytracing%20the%20world%20of%20Assassin%27s%20Creed%20Shadows.pdf#page=66),
  project unresolved slopes along and across the view. Their spread sets
  a one-, three- or five-tap filter centred above the horizon. Four mip
  levels limit angular support. The plane captures terrain and sky.
  Aircraft cast shadows on direct light and glints but have no reflected image.
* Against visible-area Fresnel quadrature at 121 view cosines, 40 slope
  scales and seven anisotropy ratios, RMS error fell from .03710 to
  .00146 and peak error from .27555 to .00979. The model assumes
  Gaussian slopes, single scattering and zero cross-covariance.
* Significant wave height limits breaking. The breaker index varies from
  .49 to .67 with slope, an [approximation to changing sea conditions](https://www.sciencedirect.com/science/article/pii/S0029801826005767).
  Foam uses the same marine fraction as optical dilution. At a forest bank
  the share above Y 175 fell from 31.66% to .50%. The [Beaufort 3 photograph](https://www.weather.gov/media/safety/ObservingHandbook1_2010_508_compliant.pdf#page=41)
  shows scattered breaking near the simulated 4.8 m/s wind. Offshore, pixels exceeding
  the local 8-pixel Gaussian mean by 20 codes fell from 3.79% to .006%.
  This measures contrast. Some offshore streaks still look too regular.
* To estimate [short-wave focusing](https://os.copernicus.org/articles/8/455/2012/),
  project the bottom toward the sun through the refracted ray. In two FFT
  bands, estimate −∇²h by h times mean slope power divided by mean height
  power. Compression scales with depth before saturation. Ray crossings
  are omitted. The bay passed the same brightness threshold on 1.12%
  of pixels, down from 16.61%.

## Cost and verification

Radeon 780M GPU timestamps in ms at 1920 × 1080, 12 warm-up frames and
72 moving frames per pose without readback. The land pass includes
water. The revised pass skips sky evaluation under a complete mirror.

| View | Land p50/p95, 118a3ce | Land p50/p95, revised | Total GPU p50, old → revised |
|---|---:|---:|---:|
| Chase | 3.54 / 3.75 | 3.20 / 3.39 | 11.14 → 10.87 |
| Zoom | 3.57 / 3.70 | 3.06 / 3.18 | 7.62 → 7.15 |
| Open sea at 12 m | 4.10 / 4.24 | 3.29 / 3.46 | 5.80 → 4.98 |

These are single runs on shared hardware with the water changes isolated.
The 32 × 32 mirror test had assumed a constant sky despite directional
scattering added in `f1f3f46`. Comparing against a second dispatch without
the wall passed on both versions. Shifting the depth lookup by one texel
failed at (9, 0), just outside the wall. The lossless game export matched
the measurement run within one display code in the recorded water crop.

```sh
make -j2 build/fly build/waterpatch
tools/validate build/waterpatch
build/fly --single --route 2 --mount chase --start 5 --size 1920x1080 \
  --film .cache/geir.mkv --fps 60 --seconds .467 --mute
python3 research/lakewater/waterline.py chase .cache/geir.mkv
python3 research/lakewater/roughness.py
```

[Waterline](waterline.py) uses NumPy, OpenCV and SciPy. The linked
originals correspond to `ship`, `still`, `high` and `pan`. Supplemental
views use time 5 s, density 168 and zero roll.

| Map | Eye in metres | Heading, pitch, vertical FOV | Sun heading, elevation |
|---|---|---|---|
| Fjord bank | −5399.54, 9549.21, 7.05 | −50.40°, −18.4°, 55° | 79.60°, 33° |
| Fjord bay | 9235.24, 7284.64, 19.87 | 32.94°, −18.4°, 55° | 162.94°, 33° |
| Olden offshore | 22300, 18000, 12 or 500 | 93°, −44°, 54° | Olden reference |

[Grazing water and reflected sky](grazing.md) extends these measurements
to off-screen clouds, low passes, shaded columns and changing zoom.
