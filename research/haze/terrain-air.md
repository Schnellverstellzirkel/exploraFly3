# Terrain light in the air column

## What the camera can tell us

At Hoven, dark rock in a [31 May 2025 panorama by Simo Räsänen](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg)
([CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/))
can be darker than a perfectly black surface rendered through the same
distance of air. In the 720 × 620 crop at (880, 739), steep terrain at
4.4–5.34 km has p10 Y′ near 22. Among those pixels below 35, the median
RGB is 6/24/59. This is a display measurement. Embedded Camera Raw settings
include exposure +1.25, contrast +17, highlights −97, shadows +100,
blacks −36 and local gradients. [Adobe's tone controls](https://helpx.adobe.com/camera-raw/desktop/using/make-color-tonal-adjustments-camera.html)
change both ends of that range.

Including all slopes yields 22,502 terrain probes at 4 px spacing.
At those pixels the photo has p10 Y′ of 31.28 and bottom-decile median
RGB 5/22/57. The black receiver sets surface radiance to zero. The
median clear-air path radiance (linear RGB × 1000) changes from
2.360/4.734/10.480 to 2.051/4.319/9.819. At fixed manual
gain 9.35 this moves Y′
35.19 → 32.35 and RGB 22.0/36.8/58.6 → 19.2/34.0/55.3. Reducing
gain by half a stop as a diagnostic gets Y′ to 22.82 but leaves blue at
40.9. The JPEG cannot identify an aerosol density. Even the whole
vertical background aerosol optical depth here is only 0.00533 plus
0.00301 from the marine layer. For scale, [Polar-AOD, 2026](https://acp.copernicus.org/articles/26/1809/2026/)
reports AERONET visible accuracy of about 0.01 at unit air mass.
There is no coincident sun photometer measurement in this comparison.

## Light transport

The spherical table uses a uniform 18% ground. A valley can obscure
bright horizons while snow on a facing slope can return light into a
shaded path. [DART's 3D surface and atmosphere study](https://www.sciencedirect.com/science/article/pii/S0034425723004984)
and [explicit alpine terrain reflections](https://www.sciencedirect.com/science/article/pii/S0924271624002843)
motivate measuring visibility and surface return together.
[Adaptive multi-view radiance caching](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.70051)
motivates sharing incident light across moving views.

* On a solar shadow update, `air_boundary.comp` samples the height,
  horizon-weighted sky access, survey cover and snow, macro normal,
  lakes and solar visibility. It uses the broad reflectance classes
  of `slopeFlux` and integrates Fresnel reflection for water. Elsewhere
  the land uses the table's default reflectance.
* `air_angular.glsl` integrates in sin(elevation) across eight bearings.
  Only newly visible strips contribute. Eleven radial steps stop at
  16 km or the last measured texel. `air_sectors.comp` supplies the
  remaining sky above each horizon. The 64² boundary and 32² × 7
  volume cover each 40.96 km survey. The shared sky sectors and one
  survey take 97,728 bytes of half-float texels before allocation padding.
* `mist.comp` adds the signed difference from the spherical table to
  the dry diffuse incident radiance. A zero outer shell restores that
  table outside the chart or above 8 km. Ground shadowing enters this
  term at the boundary. Cloud visibility remains dynamic. The direct
  solar beam, wet scattering, extinction and camera response are
  unchanged. The field stays fixed through camera motion and resizing.

## Independent checks

The reference evaluates rendered terrain and water radiance in 128
azimuths × 256 sin(elevation) bins, at eight sites per ray. It uses
a 5 m radial step and integrates incoming air over 24 intervals with
phase weighting. Higher orders retain a spherical distant closure.
Errors below are RGB residual norms divided by reference norm for the
**dry secondary** alone. Each view uses three rays. The holdouts change
geometry and illumination after fixing the compact resolution.

| Rays | Spherical | Local |
|---|---:|---:|
| Hoven | 22.35% | 4.14% |
| Olden | 99.14% | 20.42% |
| Vatn | 48.84% | 11.61% |
| Tafjord | 18.23% | 5.01% |
| Olden 9° / 178° | 43.36% | 19.84% |
| Olden 24° / 28° | 50.53% | 6.68% |
| Initial 18 | 36.76% | 7.83% |
| Olden holdout | 72.97% | 10.88% |
| Vatn holdout | 4.03% | 4.19% |
| Tafjord holdout | 32.52% | 29.84% |
| Hoven holdout | 33.76% | 4.03% |
| Held 12 | 38.44% | 6.95% |
| All 30 | 37.80% | 7.30% |

A repeat at 256 azimuths, 16 sites, 4 m and 32 intervals puts Vatn's
small reversal within quadrature variation (4.39% → 4.01%). The largest
remaining relative error is among steep snowy slopes near the Tafjord
camera (dense reference 32.43% → 29.74%). The 1.28 km cells underestimate
their strong return into short paths. The lab now uses Tafjord's own
vegetation and snow survey, matching `tests/reference.cpp`. Earlier lab
results used the default Fjord cover there. Forward throughput was bit
identical in all four views.

For a separate image check, use [Olden's registered 9 × 9 means](../color/README.md#olden-pastures-forest-and-lake).
RGB at the crown moves 38/53/68 → 34/48/59 against 34/53/59.
The blue channel improves on the field 74 → 68 (photo 23) and
pasture 74 → 67 (photo 31). Green worsens on the crown and pasture.
The remaining color difference has several possible causes. No
display fit or photographic data enters the renderer.

## Cost and motion

On an AMD Radeon 780M, interleaved before/after 1920 × 1080 frames
used identical moving poses and alternated draw order. Over 80 pairs
per view, median paired time differences for the mist pass were +7.7 µs
Olden, +11.8 µs Vatn and +4.7 µs cloudy F4. Median whole-frame differences
ranged from −0.071 to +0.048 ms. A forced refresh cost 0.18–0.22 ms per
survey or 0.65 ms on a mixed 2 × 2 atlas. Ordinary flight reuses this
field until the shadow sweep changes. Cloud motion is independent.

Two 12-frame runs at 30 Hz used tracked corners with forward/backward
error below 0.5 px. The p95 change in the local-minus-spherical Y′
difference along a track was 0.28 code for both Olden (47,622 pairs) and
cloudy F4 (47,491). This check used a 1.25 px Gaussian measurement
aperture with temporal supersampling off. Guarded resizes of Olden and
Fjord returned identical images. Vulkan validation reported no errors,
and peak bindings remained 39 per set, 32 samplers and 7 storage images
per stage.

## Reproduction

Run at repository root. The [lab](README.md#reproduction) also describes
the directional file format. Use the former camera-volume shader with
the same renderer for the control. The optional full-resolution
photograph stays local.

```bash
make -j2 -f Makefile -f research/haze/lab.mk build/haze build/haze-local build/haze-angular build/haze-source
mkdir -p .cache/air/control
cp -R build/shaders build/haze .cache/air/control/
git show cbe4b0f:shaders/mist.comp > .cache/air/control/mist.comp
glslangValidator -V --target-env vulkan1.2 -Ishaders .cache/air/control/mist.comp -o .cache/air/control/shaders/mist.comp.spv
build/haze hoven .cache/air/now 4 96
.cache/air/control/haze hoven .cache/air/before 4 96
python3 research/haze/floor.py .cache/air/now.bin --control .cache/air/before.bin --km 4.4 5.34 --gain 9.35
# For the photo check append --photo "$PHOTO" --origin 880 739 to the floor command.
sample_air() {
    local p=.cache/air/$1
    shift
    build/haze-local 128 8 5 24 "$p" "$@" > "$p.local" &&
    build/haze-angular "$p" .18 24 > "$p.angular" &&
    build/haze-source "$p.csv" 0 .18 6 "$1" > "$p.field"
}
sample_air hoven hoven
sample_air olden olden
sample_air vatn vatn
sample_air tafjord tafjord
sample_air low olden 9 178
sample_air dawn olden 24 28
sample_air other1 olden 44 156 3
sample_air other2 vatn 15 37 3
sample_air other3 tafjord 34 137 3
sample_air other4 hoven 33.6710756 254.52186 3
python3 research/haze/fields.py .cache/air/{hoven,olden,vatn,tafjord,low,dawn}
python3 research/haze/fields.py .cache/air/other{1,2,3,4}
```

For the denser check, build a second `angular.cpp` with `directions=256`
and `points=16`. Use `haze-local 256 16 4 32` and 32 integration
intervals in that solver. The field probe reads the site count from CSV.

All terrain calculations use survey data adapted from © Kartverket
([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)) and
modified Copernicus Sentinel data. See [asset sources](../../assets/SOURCES.md).
