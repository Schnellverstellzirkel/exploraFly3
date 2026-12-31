# Coastal air and finite cloud banks

This is a world change. It runs in the main view, mirror and aircraft surround,
before either camera response. The flight dynamics and airfield calibration are unchanged.

## Audit and references

Of the six changes from `56196c0` to `118a3ce`, `f1f3f46` changed these weather paths.
The path through the shadow atlas was useful. Three effects obscured the relief.

* The inversion retained 70.6% of its lowland weight with **zero shelter**. Even an open fjord
  accumulated condensate. The enhanced wet angular function integrated
  to 1.859884 over the sphere before the 0.95 albedo. A second independent horizon
  treatment could only brighten the background.
* A thin high shell projected transversely stretched noise into near-parallel
  streaks. Low cumulus retained an almost common condensation level and a 52–64 km
  view fade. On route 8 the end of the fade was visible under the cloud deck.
* The lower hemisphere of the slab solver sampled four region IDs and estimated
  snow from the height of the camera. A climb changed light returning from the
  same patch of ground. The later camera changes also affect the final pixels,
  so the captures below measure the combined screen result.

The [WMO on cumulus](https://cloudatlas.wmo.int/en/explanatory-remarks-and-special-clouds-cumulus.html)
relates vertical growth to the distance from condensation to a stable layer.
Its [cirrus account](https://cloudatlas.wmo.int/en/explanatory-remarks-and-special-clouds-cirrus.html)
describes crystal trails. [Bergen valley observations and LES](https://acp.copernicus.org/articles/17/7261/2017/)
motivate a shallow sheltered layer. No route has measured humidity or a temperature profile.

[Guerrilla's Nubis³](https://www.guerrilla-games.com/read/nubis-cubed) supports
distance-guided marching of detailed cloud volumes. The [2026 neural shading work](https://diglib.eg.org/items/6f41f638-636c-4b73-9013-7f8fac74ab5c)
conditions relightable assets on thickness and sky illumination. Here the water field
must also advect with the shadow map and serve arbitrary observer positions including
inside cloud. We retain that shared volume and estimate transverse optical depth
during its existing distance sweeps. [3D shortwave transport in cumulus](https://acp.copernicus.org/articles/24/10567/2024/index.html)
motivates accounting for lateral escape. The six-direction approximation below
does not reproduce the full 3D solution.

## Model

See the [existing cloud transport study](../clouds/README.md) for the voxel field,
solar atlas and slab lookup used by these changes.

* Mist and sky share a wet background with 430 m scale height, 0.007/km surface
  extinction and 0.95 scattering albedo. The HG–Draine phase function uses a
  representative 5.5 μm diameter and [Jendersie & d'Eon, equations 3–7](https://research.nvidia.com/labs/rtr/approximate-mie/publications/approximate-mie.pdf).
  The view volume integrates extinction and in-scattering once per slice. Below
  cloud it averages visibility at two Gauss nodes along the projected sunlight
  path with filtered direct transmission. Inside cloud it uses the atlas height
  moments. Extra condensate requires low ground and shelter in the sunward
  shadow sweep. Overhead diffuse loss changes its cap between 125 and 305 m.
* In the open sky a rational approximation to the scaled complementary error
  function integrates the wet half-chord, including descending, tangent and
  ground-hit cases. A 9.5 km ice shell advects in world coordinates with shear.
  Skew integer lattices wrap at the weather boundary. A 240 m layer thickness
  filters projected trails at low elevation. Both wet air and ice attenuate the
  apparent disc. Surface sunlight and the dry molecular lookup stay calibrated.
  Thin ice contributes single scattering to the sky and has no separate ground
  shadow. The standalone dry-sky diagnostic remains independent of scene uniforms.
* Local lifting, stability and entrainment vary the base, head, shear and thickness
  of the liquid deck. At 40% requested cover, base slice percentiles (10/50/90) in `clouds`
  change from 2/3/7 to 3/5/10 and top slices from 7/15/23 to 8/16/26.
  Extending the same test to 28 cover settings gave peak error 0.0058
  versus 0.0212. At 40% it measured 0.4005 versus 0.4116.
* Each occupied voxel integrates reduced extinction out to 1,024 m along four
  horizontal rays in shared memory. Its former zero skip distance stores a
  quantised estimate of escaping diffuse light. Empty voxels retain conservative
  quarter-voxel distances up to 3,568 m. No extra volume, binding or per-frame
  update. The view integral preserves the direct single-scattering term and
  scales the diffuse solar remainder by lateral support and loss of directional
  memory. The atlas still owns ground lighting. There is no re-emission into
  neighbouring banks. Regional albedo uses the two half-plane marginals of a
  Lambertian footprint with radius set by cloud base, approximating tile corners.
* The view march now reaches 88 km. Beyond the 64 km air volume it damps
  contrast using the extra green-band optical depth and fades from 72 to 88 km.
  The first moment is limited to 64 km for half-float storage. Apparent depth
  for a mixture of near and far cloud remains approximate.
  Periodic weather repeats after 32.768 km.

## Native flight comparison

At 1920×1080 with `--single`, capture route 2 chase at 5 s as `geir.png`, route 1
cockpit with `--no-glasses` at 4 s as `river.png`, and route 12 port at 4 s as
`ice.png`. Also inspect route 8 port at 2 s, 3 fin at 4 s and 4 chase at 7 s.
Use `--film ice.mkv --mute --seconds 0.4 --fps 60` in place of `--capture ice.png`
for 24 frames, likewise for the fjord. With NumPy and OpenCV, run
`python3 measure.py prior live candidate --ref path/to/835450.mp4`. Each folder may contain stills,
films or both. Values are 8-bit display luma from zero-based crops.

| Crop and measurement | 56196c0 | 118a3ce | Candidate |
|---|---:|---:|---:|
| Geiranger above water, 115,386 230×58, mean | 115.0 | 146.8 | 110.0 |
| Same crop, RMS difference between σ 1 and 2 px | 0.956 | 0.680 | 1.004 |
| River bank, 1030,42 405×210, fraction ≥247 | 59.1% | 55.4% | 35.0% |
| Ice, 85,0 625×300, mean | 181.3 | 187.8 | 172.1 |
| Ice, fine/coarse RMS ratio (σ 1–2 over 4–8 px) | 0.252 | 0.249 | 0.263 |

The near-white area reflects both changed coverage and brightness.
The fjord regained slope detail, and the distant bank extends toward the horizon
with a softer boundary. Thin cells still read grey at times. Bright desert clouds
remain pale under the same exposure.

For motion, inspect [William Lewis, F-15E low-level aerials](https://www.dvidshub.net/video/835450/f-15e-low-level-aerials)
at 59.94 fps, 24 frames from 25 s, 1295,0 625×300. The cool undersides, warm
lit contours, translucent gaps and ragged 1–3 px wisps survive camera rotation.
Mean luma is 191.4 and fine/coarse ratio 0.464. The simulated edges are still
softer at the one-third linear rendering resolution. A test with 106/53 m
billows raised the sparse-bank opacity error to 0.01025 against a 0.008 bound,
so the coarser detail field stays. From the start, 372,0 660×283 shows genuine
aligned ice streaks. [Anthony Clingerman, F-15 GoPro B-roll](https://www.dvidshub.net/video/743229/f-15-gopro-b-roll)
at 42.7 s, 40,175 605×332 in 1024×576 shows a low, fairly level deck fading
into haze. The film crops differ in exposure, lens, speed, geography and codec.

Over 23 frame pairs, Lucas–Kanade tracks with under one pixel of round-trip
error moved a median 1.44 px/frame in the reference, 1.04 in `118a3ce` and 1.06
in the candidate Ice crop. Corresponding frame-difference RMS was 4.77, 1.96
and 1.75 codes. The fjord crop moved 0.57 and 0.59 px/frame. This checks that the
banks move coherently. Camera motion contributes to both measurements.

## Verification

* `python3 research/weather/columns.py` integrates the phase function to 1.000001.
  Against 4,096 midpoint samples per spherical ray, 1,848 wet chords from 2 m
  through 9 km gave transmittance MAE 0.000012, peak 0.001013. These checks cover
  the angular law and analytic background, excluding local condensate.
* `skycheck` and `horizon` test the dry paths. `cloudstep` reported zero skip
  mismatches at 15%, 40%, 75% and full cover. `clouds` measured peak atlas
  energy split error 0.00016 across six solar elevations, separate from the
  view model. Also run `cloudshape`, `cloudsource`, `cloudpath`, `cloudsun`,
  `cloudground`, `cloudshell`, `clouddetail`, `cloudtrace` and `cloudmotion`.
* The standard motion probe stops at 65 km with a 24 m initial bin. To check
  the actual 22–34 m camera policy and full 88 km range against uniform 4 m
  samples, run the same harness with the isolated probe below. Across six
  levels, 50 to 9,000 m, maximum normalised opacity and beam errors were
  0.00710 and 0.01806. Peak temporal MAE was 0.000472, worst p99.9 was 0.00964.
  A 112 km experiment with fourfold bin expansion exceeded the error budget
  (0.01178 opacity at 9 km). Keeping the original quadratic spacing was better.

```sh
make build/cloudmotion
mkdir -p .cache/weather-test
cp -R build/cloudmotion build/shaders .cache/weather-test/
.deps/usr/bin/glslangValidator -V --target-env vulkan1.2 -Ishaders \
    research/weather/visible.comp -o .cache/weather-test/shaders/cloudmotion.comp.spv
tools/validate .cache/weather-test/cloudmotion
```

## Cost and limits

Radeon 780M, RADV, 1920×1080, release build, two runs per version of the
`tests/cost.cpp` fjord path with 12 warm frames and 72 measured frames. For
stage timings match each frame's `names[k]` to the desired pass and sum
its `ms[k]`. Optional passes move the indices during this flight.

| Mean GPU ms | 118a3ce | Candidate |
|---|---:|---:|
| Mist | 0.701 | 0.334 |
| Clouds | 5.272 | 5.465 |
| Mirror | 0.634 | 0.661 |
| Land including sky pixels | 3.333 | 3.532 |
| Full frame | 12.468 | 12.608 |

The lower mist cost mostly paid for extra horizon distance and sampling.
The 24-frame film tests included aircraft, temporal rendering and capture.
Median GPU time rose from 22.06 to 24.39 ms on Ice, 25.98 to 26.32 on
Geiranger. On Ice the cloud pass cost 0.69 ms more and the hull pass cost
1.33 ms more. Changing cloud positions also changes which surfaces see
direct sunlight. These timings do not isolate the cause of the hull delta
and should not be extrapolated to a discrete GPU.

The appearance of U.S. Department of War (DoW) visual information does not
imply or constitute DoW endorsement. Flight captures use terrain adapted
from Kartverket and Náttúrufræðistofnun under CC BY 4.0 and modified
Copernicus Sentinel data. See [asset sources](../../assets/SOURCES.md).
