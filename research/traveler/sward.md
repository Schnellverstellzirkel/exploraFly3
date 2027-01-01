# Structure of the mown field

The [later field study](shoots.md) covers the intermediate shoot scales,
ground visible through gaps in the straw and overhead survey checks.

In [the pilot's arrival](https://youtu.be/SvJ_o_QdmI0?t=118) the grass
below the left window at 126 s has broad, broken patches. A diagonal dark
line crosses the field on the right at 130–131 s. The [earlier field
model](field_light.md) had shorter, nearly round patches and a faint
line. Back-projecting the latter through the survey places it on the
bank of a drainage channel. The [2018 elevation
survey](https://data.usgs.gov/datacatalog/data/USGS%3Ab7e353d2-325f-4fc6-8d95-01254705638a)
shows about 1.5 m of relief there. The engine classifies banks by grade
across the entire maintained field. It has no reference frames or
prescribed paths for grass.

## Independent measurements

Run `python3 research/traveler/sward.py tile.tif` with the four-band
[August 2024 NAIP tile](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip/items/tx_m_2909908_nw_14_060_20240820).
On a 0.5 m grid aligned with runway 12, reject mineral surfaces, low sky
access, missing cells and their immediate neighbourhood. Subtract a
2 m Gaussian mean and clip at the first and 99th percentiles. The
838,929 retained samples overlap spatially.

| Channel | Correlation at 1 m along the strip | Across |
| --- | ---: | ---: |
| Visible brightness | 0.495 | 0.245 |
| Normalized difference vegetation index | 0.469 | 0.268 |

A Gaussian clump of width σ gives correlation `exp(−r²/(4σ²))` at lag
r. The visible pair implies effective widths of 0.60 m and 0.42 m.
The shader uses 0.59 m and 0.41 m, rotating the covariance between
nearby strips without moving the roots. Submetre measurements also
include optical blur and resampling. The secondary scale is estimated.
Where the game's 2 m visible and infrared signals diverge strongly from
their 8 m neighbourhood, local brightness SD was 7.47 codes compared
with 3.20 over uniform grass. This supports greater variation in leaf
area over broken cover. [Management and growth
stage](https://doi.org/10.1016/j.ecoinf.2025.103068) both complicate
retrieval. The survey constrains statistical structure. Individual
shoots on the day of flight remain unknown.

## Light and sampling

[Leaf density affects both visibility and
scattering](https://doi.org/10.1016/j.rse.2026.115572). Integrate first
scatter separately for standing blades and the flatter litter underneath.
For the upper layer a vertical blade presents mean area `2 sin θ / π`.
The two-sided phase depends on relative azimuth. The lower layer sees
the light transmitted through the upper one. The sky and the direct
beam use their respective visibility terms. Dry litter absorbs more blue
light, consistent with [measured senescing grass
spectra](https://www.dcceew.gov.au/sites/default/files/documents/ssr195.pdf#page=17).
Cut height, litter spectrum and the reduction in recollision from 5 to
17 percent grade are estimates.

The visible fraction of the upper stratum follows a truncated exponential
of optical depth τ. Its mean depth is `1/τ − 1/(exp(τ) − 1)` and variance
is `1/τ² − exp(τ)/(exp(τ) − 1)²`. Rational approximations avoid cancellation
near zero. Over 0–21 they give absolute errors below 0.008 and 0.004
respectively. Displace each stratum by its mean height and add the upper
height variance to the projected pixel covariance. Use the [integral of
each filtered Gaussian](https://doi.org/10.1111/cgf.70032) to preserve
density. The displaced solar path to the litter uses the overlap of a
Gaussian with its translation and first derivatives. This recovers
correlated shadow detail within a clump. Distant independent clumps
along that path contribute their mean. The four-root support and the
smooth footprint cutoff bound cost and lose some contrast.

## Checks at 1920 × 1080

Compared `02afbfe` with `c5ff60d` over the 31 s approach. Every fifth
frame and the next were sampled at 30 Hz. Average into 4 × 4 pixel cells
and retain 24 × 24 tiles with all 36 centres on the same material using
a separate instrumented render. Exclude captions and non-land cells
with the [comparison masks](compare.py). The frame differences use
absolute error in the change in BT.709 luma.

| 54,530 managed grass tiles | Earlier | Two layers | Pilot |
| --- | ---: | ---: | ---: |
| RGB absolute error | 6.76 | 6.50 | 0 |
| Frame difference error | 2.88 | 2.86 | 0 |
| RMS within-tile SD | 2.59 | 2.84 | 4.14 |
| Median within-tile SD | 1.80 | 1.92 | 2.39 |

On the separate eight check frames, all-grass tile RGB error fell from
6.81 to 6.70. Reprojecting 1.82 million eroded grass cell centres to the
next pose gave mean absolute changes of 1.44 and 1.40 codes versus
2.19 for the pilot. Under a 300-frame native film export from 7 to 17 s,
whole-frame RGB error fell from 8.978 to 8.872 and frame difference
error from 4.448 to 4.441. Local temporal error still rose by 0.03 codes
on the lower left and 0.05 on the right. The closest grass remains
smoother than the pilot and a small set of very dry patches has excess
contrast. Increasing the unmeasured litter variance raised paired
temporal error by 0.1 code, so it was rejected.

On a Radeon 780M with Mesa 25.2.8, run `build/traveler-timing 1920 230 96`
and repeat at frame 350 in alternating order. The airport pass averaged
1.28 to 1.38 ms and 1.16 to 1.24 ms respectively. The unchanged resolve
also varied by 0.13 and 0.08 ms. Resolving runway radiance before
vegetation kept eight waves per SIMD instead of six, saving about
0.30 ms compared with the first implementation. The order change alone
preserved all 150 sampled frame grids and nine full frames byte for byte.

## Resolved tips in low flight

A free camera 1.8 m above the field exposed another problem. Even the
finest existing detail was filtered by the depth of the entire canopy.
A visible blade tip projects a much smaller ellipse. Following [AMD's
grouping of rooted blades](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-procedural_grass_rendering/)
and [filtered sparse convolution](https://graphics.cs.kuleuven.be/publications/LLDD09PNSGC/),
sample four nearby roots with two differently oriented tips per root.
The assumed spacing is 22 mm. Each section has Gaussian standard
deviations of 1.6 mm across and 9 mm vertically. Its projected long
axis follows the difference between the viewing slope and the stem
lean. Combine this covariance with the projected pixel. Filtered area
weights replace a fraction of the unresolved projected area and phase.
The signs of the eye and sun projections choose the reflective or
transmissive side. The same sky and terrain shadows remain in force.
This models orientation and projected area within the field. There
are still no blade silhouettes beyond the terrain boundary.

For a separate 48-frame test, rotate from 33° by 0.032° per frame at
survey position (−54, −43), pitch −13°, vertical field 50°, 1600 × 900.
On the lower 800 × 340 patch starting at (400, 540), discard 12 warmup
frames and subtract a 1.5 px Gaussian mean. RMS detail rose from 0.40 to
1.10 luma codes. Isolate the added signal by subtracting the earlier
render. Reprojecting by the known rotation reduced its temporal squared
error by 65 percent. The 1.8 m camera still shows some speckling where
individual tips resolve. In a separate static view there, the airport
pass took 2.40 ms before and 2.60 ms after with validation enabled.

At 1920 × 1080 on the approach the closest sampled grass footprint was
53 mm. The tip calculation fades out by 37 mm. All 186 pairs of 4 × 4
cell grids and 19 native full frames matched byte for byte with this
extension enabled. At frame 350, alternating runs of 96 frames on the
780M measured 1.27 and 1.26 ms for the airport pass. The combined
shader at `de297ac` retained eight waves per SIMD.
