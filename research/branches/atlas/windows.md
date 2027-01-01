# Light through a stand

The dim groups have different causes at different ranges. Instrumenting the
linear output of `ff51ef1` on atlas hits gave these shares of luminance.
The positions below are native 1920 × 1080 crops in [crown-flight](approach.cpp).

| View, x y w h | Median depth | Air | Sun | Sky |
|---|---:|---:|---:|---:|
| inlet, 540 320 340 185 | 505 m | 17.6% | 10.2% | 72.2% |
| fjord, 514 245 310 172 | 884 m | 16% | 67% | 17% |

In the first patch, the exterior light model clamped two thirds of the
trees' relative heights to one of two limits. At 3.74 km, in the Hoven
test below, the atmosphere still transmitted about .967/.941/.881 in RGB.
Most of that patch was already a continuous stand, with the last projected
crowns fading by binary discard. At 4.66 km the smooth stand dominated.
The absence of crown-scale contrast survived exposure normalization.
Both terrain and trees keep the same aerial transport and exposure.

## Sunlight, skylight and intervening crowns

[Hovi et al.](https://besjournals.onlinelibrary.wiley.com/doi/10.1111/2041-210X.14402)
identify gaps as a large source of uncertainty in visible transmission.
[Hu et al., 2026](https://www.mdpi.com/2072-4292/18/20/3566) distinguish
visibility and illumination through two canopy layers. The
[Norwegian UAV study](https://www.mdpi.com/2072-4292/14/6/1482) shows the
importance of sun and slope in measurements of individual spruce. Its
snow-covered observations motivate checking direction dependence, without
transferring winter albedo to summer.

* [Stem gain](../../../shaders/stem.glsl) uses the [species-specific
  recollision probabilities](succession.md#shape-and-light) and
  [clump spectra](../../botanics/README.md). For each channel, a pigment
  and age multiplier G gives `G / (1 − G p (R+T))`. The survey brightness
  residual includes gaps and scales the emerging light once. Maximum
  packed gain is 2.6131, within the 8/3 limit.
* [Crown light](../../../shaders/crown_light.glsl) treats each visible
  hit as having a clear path toward the camera. The projected atlas already
  includes self-shadow. Repeating the [external access test](../../botanics/README.md#filtered-crowns-and-external-shadow-access)
  on 85 finite Olden hectares gave 2,493 core stems. In each .2-wide cover
  bin take up to 18 plots with >80 stems in ascending order of roughness
  plus 12 times the absolute core/plot cover difference. Skip cores with
  fewer than five stems. Hold out odd-ranked plots counting from zero.
  At fractional heights .25/.50/.75/.95 test the same four solar cosines
  μ and six azimuths against the other stems' 32-view alpha masks.
  This uses historical calibration meshes, flat ground, centre ordering
  and the earlier shape mixture. The visibility targets are simulations.
* Least squares on the ring means fits `exp(−τ/max(.25,μ))`, with τ a
  quadratic in hit height, a correction for individual height relative to
  the inferred stand layer, and a cover factor C^.840585. Held-out RMS
  fell from .2727 to .2124 and bias from +.1235 to −.0032. The shader uses
  local survey cover in place of the calibration's hectare average.
  Its approximation to the upper hemisphere integral of `exp(−τ/μ)`
  has maximum absolute error .013 for τ between 0 and 2.
* Repeat with 16 azimuths. For every plot, pair of rings and relative
  heading, divide joint light and eye openings by eye openings. Weight
  by visible count. For measured marginal gap g and angular chord d,
  `H = .06461/(.06461+d²)`. Fill the blocked fraction by
  `H + (1−H) sqrt(g) max(0, .61304 (1−max(.25,V.z))−.02185)`.
  Held-out RMS was .1328 for g alone, .0782 for the old broad hot-spot
  kernel applied to g and .0499 here. These isolate the angular model.
  At runtime the shader estimates g and uses the resolved shadow map
  where available.
* An intercepted beam can still illuminate a crown diffusely. One scatter
  returns `(R+T)/2 − μ (R−T)/3` below the intervening foliage. For sky
  rays use μ = .5. [Branches and atlas](../../../shaders/crown_sky.glsl)
  sample the sky moments toward the visible side, using the projected
  hemisphere mean 2V/3. One diffuse return from the surroundings uses
  the cloud footprint's beam transmission and terrain reflectances.
  The lower/upper response ratio uses the clump phase integrals at
  normal·view = 2/3 with the average green coefficient across species.
  Close branches use the woodland reflectance. Local terrain and individual
  branches do not occlude that return.

## From individual trees to stand reflectance

Keep the synchronized near mesh fade. Beyond it, devices with
[dual-source coverage](coverage.md) blend each projected crown's occupancy
times range weight f. Below 1/8, retain 8f of samples with 1/8 weight to
limit faint foreground depth winners. Other devices keep binary fading.
The old binary transition alone produced 17.35 isolated dark pixels per
thousand in the Hoven crop. Fractional fade alone brought this below .01.

The [continuous stand](../../../shaders/stand_aperture.glsl) takes over
through .62–1 of the atlas range. It uses the same survey brightness as
the stems and the terrain's anisotropic sky and horizon light.
[Sparse convolution](https://graphics.cs.kuleuven.be/publications/LLDD09PNSGC/LLDD09PNSGC_paper.pdf)
motivated a bounded sum of compact parabolic caps in map coordinates.
The chosen spacings 5.33, 1.64 and .61 m represent crowns, branches and
smaller clumps. Neighbours share a broad 15.625 m displacement and part
of their exposure. Height controls sky access. The first spatial moment
along the projected light minus view direction also controls beam access.
Three orthogonal projections blend by fourth powers of view components,
preserving variance. Filter each scale separately from the projected
pixel footprint. For a screen-plane displacement e the hit moves by
`e − V (N·e)/(N·V)` on the local tangent plane. Average the squared
length over screen directions after projection into each plane.

Convert standardized sums to approximate ranks U by correcting the leading
positive skew of the caps and applying a normal CDF. For uniform U,
`U^((1−q)/q) / q` has mean 1. For the beam use the green stand response
relative to an exposed clump, bounded to [.11,1]. For sky, equating the
coefficient of variation s gives `q = 1 − s/sqrt(1+s²)`. Ring weights
.375/.25/.225/.15 at heights ≥ .5 gave q of .768/.755/.645/.593/.530
in the five training cover bins, approximated by .819 − .319C.
An independent 120,000-sample synthetic check at five light offsets,
six q values and full or coarse-only detail placed average multipliers
within 4% of unity. Spatial correlations and pigment can still shift the
mean. These are statistical features. Terrain provides the silhouette,
so no individual tree parallax survives beyond the atlas.

## Native comparison

The reference is [Oldedalen from Hoven](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg)
by Simo Räsänen (Ximonic), [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
Use the 6497 × 2983 JPEG. Its GPS position gives Olden-local
(6770.94, 18286.87, 997) m. Sixteen manual landmark pairs fitted heading
186.638°, pitch −3.124°, roll .423° and vertical field 11.502°.
Solar position from 31 May 2025 15:25 UTC with grid convergence gives
254.522° azimuth and 33.671° elevation. Match the four corners and centre
of each subview in a separate perspective camera with exposure 9.35.

The two subviews begin at (0,2250) and (970,1640) on the JPEG.
[windows.py](windows.py) compares crops without resampling. Y is display
luma in codes, weighted .2126/.7152/.0722. Span is P90−P10 of log2
luminance after inverse sRGB. A constant linear exposure factor cancels
in this statistic. G−R uses the same percentiles in codes. Residual is
the RMS change in log luminance after Gaussian filtering at σ 2.4 pixels.
Dark counts pixels >10 codes below all four direct neighbours per thousand.

| Native patch | Y ± σ | Span, stops | G−R | Residual | Dark |
|---|---:|---:|---:|---:|---:|
| Hoven 3.74 km, photograph | 40.0 ± 16.2 | 2.70 | 19 | .505 | .357 |
| ff51ef1 | 44.0 ± 4.2 | .50 | 2 | .173 | 17.351 |
| afc876a | 50.7 ± 16.1 | 2.25 | 5 | .407 | .159 |
| Valley 4.66 km, photograph | 82.7 ± 35.6 | 3.19 | 28 | .506 | 7.014 |
| ff51ef1 | 60.4 ± 16.9 | 1.17 | 10 | .243 | 2.509 |
| afc876a | 67.8 ± 20.3 | 2.02 | 14 | .405 | 2.834 |

The Hoven grove remains brighter and warmer than the photograph. The
valley crop includes exposed rock. The repeated clump shapes, limited
chromatic range and lack of individual gaps in distant silhouettes remain
visible. Season, cloud shadows, panorama editing and registration differ.
In the near inlet and fjord patches median exposure rose .07 and .23 stops.

## Motion and cost

Build the same laboratory with each revision and run from the project root.
Use the current laboratory sources for the older shader set too.

```sh
make -s -j2 -f Makefile -f research/branches/atlas/lab.mk build/crown-flight
export EF3_OUTCROP=8
for v in hoven valley
do
    tools/validate build/crown-flight "$v.rgba" "$v" 8 raw
    tools/validate build/crown-flight "$v-grid.rgba" "$v" 8 grid4
    python3 research/branches/atlas/windows.py "$v" grove.jpg "$v.rgba"
    python3 research/branches/atlas/coverage.py "$v" "$v-grid.rgba" "$v.rgba"
done
```

Against each revision's own 4 × 4 subpixel average at 24 Hz, the
[coverage test](coverage.md) gave these results. Motion is the deviation
of the flow-compensated change of error. HF is the reference contrast
after subtracting a σ 1.25 pixel Gaussian. All three are in display codes.

| Patch | Spatial error σ | Motion | HF | Motion/HF |
|---|---:|---:|---:|---:|
| Hoven | 2.57 → 1.38 | 3.25 → 1.71 | .97 → 4.70 | 3.34 → .37 |
| Valley | 1.84 → 2.29 | 2.30 → 2.84 | 4.34 → 6.08 | .53 → .47 |

Absolute errors rose on the more detailed valley slope. A separate
18-frame Hoven translation at 40.3 m/s used the first frame's axial
depth to reproject a 630 × 340 patch at (127,245). Warped luma deviation
fell 1.08 → .96, mean absolute error rose .62 → .71 and errors over
10 codes fell .0503% → .0007%. A 60-frame 1–6× zoom and 24 frames of
`dense` in glasses mode used exact optical scaling and baseline DIS flow
respectively. Warped deviation rose 4.19 → 4.36 and 2.98 → 3.09.
Dividing by native contrast at σ 1 pixel gave .570 → .569 and .520 → .520.

On route 1 with the cockpit camera, `--start 4 --single` at 1920 × 1080,
the right-hand patch (1598,520,316,205) gave mean Y of 79.69, 79.22,
86.91 and 87.44 on `56196c0`, `118a3ce`, `ff51ef1` and `afc876a`.
With `--glasses` the same numbers were 59.06, 58.56, 64.21 and 64.58.
Only the last pair isolates this work.

AMD Radeon 780M, RADV, Vulkan validation. A temporary benchmark switched
the forest and land shaders within one process. It cycled baseline,
prototype and final order over 18 matched camera triplets after nine
warm-up frames. GPU medians and paired median differences are in ms.
No new texture, binding or pass is required.

| View | GPU before → after | Δ forest | Δ land | Δ total |
|---|---:|---:|---:|---:|
| inlet 1920 × 1080 | 16.07 → 16.57 | +.408 | +.120 | +.526 |
| fjord 1920 × 1080 | 15.01 → 15.17 | +.202 | +.092 | +.212 |
| hoven 794 × 723 | 3.55 → 3.84 | +.078 | +.207 | +.301 |
| valley 977 × 729 | 4.02 → 4.21 | .000 | +.240 | +.247 |
