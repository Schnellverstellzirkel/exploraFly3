# Reading a dial against daylight

The route 1 forward view at four seconds contains a shaded panel and
sunlit cloud in the same frame. At `118a3ce`, 27.5% of the 1080p
samples were aircraft. The median linear luminance outside was 59 times
the aircraft median. A global increase in exposure would erase cloud detail.

## What should remain visible

* The embedded photograph in [A.P. 4272C, Part VI, Fig. 2](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed1/ap4272c-pn-ed1-p6.pdf#page=2)
  separates pale ticks, pointers and dark bezels on the six-instrument
  plate. Inspect the 310 × 204 crop at (415,332) on the original JPEG.
* In [Betty Chevalier's A-10 footage for the 355th Wing](https://www.dvidshub.net/video/593020/10-low-level-flying)
  the dark instrument left of the combiner remains readable through a
  bank. Inspect (472,582,380,228) at frames 90, 360, 450 and 720. In
  the inner (612,666,64,58) crop the median frame had gray percentiles
  2/50/98 of 20/49/165. Horizontal neighbour RMS lay between 11.6 and
  14.9 codes for the middle 90% of all 901 frames decoded to FFmpeg gray.
  [Clip details and credits](../video/README.md). These are checks on
  detail under changing illumination. Neither camera measures eye response.
* [Operational and simulated flight eye tracking, §3.1](https://www.mdpi.com/2076-3417/16/23/11780)
  shows repeated looks between panel and exterior in a single-pilot case.
  The game lacks gaze tracking. Treat head direction as evidence of
  attention while allowing the player to look around the display.

> The appearance of U.S. Department of War (DoW) visual information does not imply or constitute DoW endorsement.

## Unaided view

**Angular field.** Each of the 2,048 rays in the [daylight meter](daylight.md)
now carries the rectilinear solid-angle Jacobian `cos³ θ`. Normalize
by their actual weight. Each frame slot keeps the measured frustum
through the meter delay. At half-angle tangents x and y the viewport
covers `Ω = 4 atan(xy / sqrt(1+x²+y²))` steradians. Weight its pooled
signal by `sqrt(Ω / (2π))`. The unobserved surround receives diffuse
sky and half the direct beam, or the calibrated reference on the
approach. These approximations keep an inspection zoom from changing
adaptation across the entire visual field. A change to incident light
still moves the reference. Keep the two temporal filters through a glance.

**Accommodation.** Collect 128 central samples out to at most 8° of
scene angle. Recover range along the ray from axial depth. Use the same
robust far anchor and 160 ms response. For height H, vertical field V
and pupil diameter D in metres, the blur radius per diopter is
`D f / 2` with `f = H / (2 max(tan(V/2),tan(22.5°)))`. This accounts for
minification and caps magnification at the assumed 45° vertical display.
Draw only the excess over `.0025 f (.628 + .126 e)` pixels, with e the
central approximation to display eccentricity in degrees capped at 8.
[Sprague et al., Fig. 13](https://www.emilyacooper.org/pubs/2016Sprague_JOV.pdf#page=17)
fit this threshold to monocular edge tests with a 5 mm pupil.
[Sun et al.](https://pubmed.ncbi.nlm.nih.gov/32225914/) also find a
dependence on eccentricity. Applying the angular threshold to untracked
glances is a rendering choice. Individual thresholds and actual gaze vary.

**Local contrast.** [Mehmood et al., HVEI 2026](https://library.imaging.org/admin/apis/public/api/ist/website/downloadArticle/ei/38/10/HVEI-227)
and [Tariq et al.](https://achapiro.github.io/Tar23/Tar23.pdf) motivate
spatial adaptation. Borrow the variance weighting of the
[guided filter](https://people.csail.mit.edu/kaiming/publications/eccv10guidedfilter.pdf).
The temporal resolve reduces the first two moments of `q = p / (p + Y)`
per 16 × 16 tile, with p the exposed value of 1% reflectance. Interpolate
moments before estimating variance. Follow the centre at a broad edge,
and the local mean for a small mark over two standard deviations away.
A first version using the ratio of moments left halos on the Kerrville
arch. The resulting estimate s gives an achromatic gain
`1 + 4 s² / (1 + (Y/.22)²)`. Map the resulting luminance y to
`n / (n + .345 y² + .135 y + .0078)` with `n = y (y² + .013)`.
The shoulder keeps more headroom at high luminance. These coefficients
describe an SDR approximation. No participant study validates them.
In `optics_gpu` the two plateaus across a diagonal edge each span at
most two output codes. Fixed tile size means the local scale varies
with resolution. The non-temporal fallback uses only the centre.

**Propellers.** Use the midpoint of the [10–15 ms photopic integration
range](https://www.ncbi.nlm.nih.gov/books/NBK11559/) for swept blades
and shadows. A single time box omits the luminance, area and eccentricity
dependence of [temporal contrast sensitivity](https://arxiv.org/abs/2503.16759).
The Wyvern already integrates periodic blade intervals. At 1,200 rpm
12.5 ms happens to equal one blade passage per row. The Traveler at
2,029 rpm sweeps 2.66 radians. Solve for both chord edge angles at the
crossing, integrate their periodic interval modulo π and convolve with
the pixel footprint. Keep underlying terrain depth for translucent
sweeps. In a separate check of 65,536 intervals up to 15 radians, GPU
coverage differed from a double-precision sum of individual trapezoids
by .00043 at p99 and .0071 at worst near rest. Explicit shutter settings
and traces retain their supplied durations.

## Measurements

Radeon 780M, Vulkan validation, stock pilot. These runs isolate the
observer changes on `118a3ce`. Later terrain or cockpit revisions move
the results. Use nonlinear RGB codes with weights (.2126,.7152,.0722).
Adjacent RMS gives horizontal and vertical differences equal weight.
Values above 248 indicate little headroom and need not be fully clipped.

| Route 1, 1920 × 1080 | 56196c0 | 118a3ce | Observer |
|---|---:|---:|---:|
| Plate median, (877,698,197,143) | 31.58 | 31.65 | 47.23 |
| Plate adjacent RMS | 1.84 | 1.84 | 9.06 |
| Chart adjacent RMS, (736,663,89,99) | 3.76 | 3.79 | 12.42 |
| Cloud p90 − p10, (1100,60,460,195) | 8.65 | 8.14 | 11.49 |
| Cloud above 248 | 36.23% | 35.27% | 0% |

Over two seconds at 60 Hz with the chart held on frames 8–69 the gain
span fell from 1.189 to .359 EV and peak frame step from .132 to .055 EV.
Zooming from 124° to 1° horizontal and back brought the span from .823
to .312 EV and the peak step from .123 to .022 EV. At the narrowest
field the physical sight frame can still cross the view. Near four
seconds the held chart and level views resolved to 1.770 and .0003
diopters respectively.
The [fixed-pose sight tests](daylight.md) measure absolute EV change at
1.91 s. At 24/60 Hz the panel change went from .912/.919 to .536/.541
and the forest turn from .959/.961 to .486/.487.

All 121 live and replay samples matched in gain, focus, radius per
diopter and exposure time at shader precision. Across 31 saved frames
at 960 × 540, 70 of 48,211,200 RGB samples differed by one code. Two
replays of the same trace differed by one code in 69 samples.

For 24 frames at 960 × 540 take the RMS of per-pixel temporal standard
deviations. Hold each pose through one blade interval for the first two
rows. The moving pair uses 30 Hz starting at 13 s on the approach.
Compare [Kick Ass Adventure's Meta recording at 131 s](https://youtu.be/SvJ_o_QdmI0?t=131)
at the same coordinates after area downsampling by two. This recording
is also the [calibration source](../traveler/rotor.md).

| Crop and motion | Before interval change | After |
|---|---:|---:|
| Wyvern sight (428,114,104,130) | 19.77 | .63 |
| Traveler runway (400,221,240,190) | 7.90 | .69 |
| Moving Traveler, unaided | 8.70 | 4.52 |
| Moving Traveler, F4 | 12.58 | 12.58 |

The 24 F4 frames matched byte for byte across the interval change.
The real camera measured 12.22 on this crop. F4 captures at 1080p on
both routes matched `118a3ce`. In the 24 Hz sight test, F4 images
differed by .0020 codes on average across builds and .00185 between
repeats of the same build. Both comparisons peaked at 8 codes. The longer
Wyvern sweep costs work when it fills the view. In the 38° vertical
sight test at 960 × 540 the rotor pass rose from .080 to .390 ms.
Light moments add one packed pair per tile and 2 MiB of reserved
storage across both slots. They reuse the existing dispatch and barriers.

For the forward view we ran the same 1080p flight in old, new, new,
old order. Each run held 12 frames to warm up, then advanced 121
frames at a simulated 60 Hz with one fence per frame and no readback.
Across 242 frames per build the meter took .020 ms median in both.
Resolve median/p95 changed from 1.237/1.418 to 1.119/1.211 ms.
Tiles below the blur threshold skip the gather. Whole-frame GPU median/p95
was 12.29/13.50 and 12.06/13.13 ms respectively. Run-to-run variation
and other rendering stages limit conclusions about total throughput.
Telephoto views can cost more. The rotor stage alone measured 1.96 ms
at 4.2° vertical in one 1080p capture.

## Reproduce

Use the [project data credits](../../assets/SOURCES.md) for all images.
Fjord terrain adapted from [© Kartverket](https://www.kartverket.no/)
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The scan utility writes images and a short local trace. Its optional
analysis uses OpenCV and NumPy. Append the local 1080p Traveler video
to the Python command for the FFmpeg reference crop.

```sh
export FLY_PILOT=default
make -f Makefile -f research/optics/quality.mk build/scan build/optics build/optics_gpu
build/optics
tools/validate build/optics_gpu
out=.cache/optics/glance
mkdir -p "$out"
for mode in steady bench motion replay tele phase traveler landing glasses
do
    width=960
    case "$mode" in steady|bench) width=1920 ;; esac
    tools/validate build/scan "$out" "$width" "$mode" > "$out/$mode.log"
done
python3 research/optics/scan.py "$out"
```
