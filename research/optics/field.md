# Light transport through a cockpit

## Why separate the media

The [Kerrville sequence](../traveler/README.md) shows different contrast
loss across the rotor, pavement, distant hills and black seal. A uniform
change of camera contrast cannot recover that ordering. In particular
the white cowling is already close while the grass is much too dark.

The [Prague sky model](https://cgg.mff.cuni.cz/wp-content/uploads/2021/05/atmo_model.pdf)
fits both radiance and attenuation. [Hillaire](https://sebh.github.io/publications/egsr2020.pdf)
amortizes atmospheric integration over a view volume. The Wyvern already
has that volume. For a small clear lowland scene dominated by short rays
we can integrate two layers analytically without an additional 3D allocation.
The source is an effective fit to one daylight condition. It cannot
predict arbitrary weather or substitute for multiple scattering in clouds.

For each layer with half-height H, the density is exp2(−z/H).
A straight ray between two heights sees the logarithmic mean of those
two densities. Compute the mean via the lower endpoint and a function
of the height difference. The grazing limit uses a second-order series
to avoid subtracting nearly equal exponentials. Extinction uses this
column length. A separate low aerosol source saturates sooner than the
distant airlight. The air and the front pane have separate forward lobes.
The broad lobe is a peak-normalized Cornette–Shanks phase function.
See the [HG–Draine comparison](https://research.nvidia.com/labs/rtr/approximate-mie/)
for limits of compact phase fits to droplet scattering.

The ray then encounters the rotating blades, then the curved sheet.
[Veiling glare measurements](https://trid.trb.org/View/678888) separate
transmission scatter from interior reflections. Both follow glass
orientation and sunlight. The optical response of the camera itself
also redistributes light [inside the lens](https://graphics.stanford.edu/papers/glare_removal/).
That last operation also affects the panel and seal.

## Calibration protocol

- Use the six fit poses in [compare.py](../traveler/compare.py). With
  jitter reset and the incoming radiance captured before perspective
  and windshield shading, reconstruct rays from the view basis, depth
  and focal length. Exclude caption rectangles and cabin samples.
- Fit broad and narrow angular sources, a zenith-to-horizon gradient,
  surface gains and two attenuation lengths in linear radiance. Use a
  soft L1 penalty on 8-bit RGB residuals through the camera response.
  Constrain coefficients to be nonnegative and regularize toward the
  original daylight values. The absolute irradiance, surface albedo,
  pane scatter and sensor gain are coupled. The coefficients describe
  the combined appearance. They lack the scale for physical concentration measurements.
- Use only a few global coefficients in the scene. The material and
  light response can be evaluated at any eye position. No reference
  frames, time-dependent grading or pixel residuals are shipped.
- Recheck eight other instants with the full renderer on the same GPU.
  At 1920 × 1080 on RADV the first change in light transport reduced
  mean absolute RGB error from 21.67 to 15.31 and raised the fraction
  within eight levels in every channel from 12.40% to 28.16%.
  See [native comparison](../traveler/README.md#native-video-comparison)
  for the mask and commands.

## Reflected light in a fixed-focus rig

[Camera exposure research](https://link.springer.com/article/10.1007/s00138-024-01623-2)
uses predicted image content to control the next exposure. Our renderer
already supplies a stronger signal for the cockpit case. The signed depth
separates the exterior and airframe without a second segmentation pass.
The 2,048 samples in the existing meter cover both classes. Compute the
central 80% geometric mean per class and blend their solutions in stops
when the panel occupies 46–66% of the frame. The regular uncalibrated
controller keeps its incident light, white and shadow estimates.

Fit a fixed incident reading and a reflected correction to the same six
poses. The scene-linear outside mean varied from about 0.36 to 0.50
after incident exposure. A target of 0.436 and 60% reflected weight
predict the change in the stationary liner during the flare. These
constants describe the recorded delivery. They are independent of
playback time. An exposure change of one stop in the view produces a
0.6 stop correction before limits and temporal settling. A cut waits
for a fresh measurement. The shutter stays at 310 µs so automatic gain
does not change the rotor sweep or rack focus onto the panel.

## Sensor footprint and local compression

At 131 s the horizontal mean absolute one-pixel difference in exposed
luma in the runway sample was 0.41 levels in the source versus 1.15
in the game. The dashboard fabric gave 2.69 and 2.73. A change to one
global blur radius would erase the fibres.

[Mosleh et al., CVPR 2026](https://openaccess.thecvf.com/content/CVPR2026/papers/Mosleh_RAW-Domain_Degradation_Models_for_Realistic_Smartphone_Super-Resolution_CVPR_2026_paper.pdf)
model capture degradation before development. [Live HDR+](https://research.google/blog/live-hdr-and-dual-exposure-controls-on-pixel-4-and-4a/)
also motivates local tone adjustment. The game has linear radiance and
depth for each sample. It has no access to the original raw sensor or
the phone's processing. The following approximation uses this extra
geometry to bound work.

Four bilinear taps integrate the in-focus image even with no motion.
Let r be half the motion over the shutter and s the static spread.
The continuous box shutter adds covariance rrᵀ/3. Apply the positive
square root of s²I + rrᵀ/3 to the corners of a unit square by a
rank-one update. This avoids an angular discontinuity when motion
crosses zero. Antisymmetric changes to tap weights shift the colour
centroids without another fetch. All channel weights sum to one.
The separate defocus gather takes over near the foreground.

The glare pyramid stores average RGB. Its unused fourth component at
120 × 68 now carries average log luminance. Use a bounded correction
to the local base in stops. Differences far across an edge tend back
to zero weight to avoid lifting a dark instrument by the brightness
of its background. No additional image, dispatch or readback is needed.

In two adjacent Oldedalen runs on the RTX 4060 Laptop GPU the change
in the whole F4 resolve pass at 1080p was 0.599 to 0.617 ms. The two
1440p measurements were within 0.03 ms. These include temporal
resolve, display and compression. Use the [flight benchmark](../engine/README.md#camera-performance-during-flight)
to repeat. The eight held-out PNGs went from 14.33 to 13.22 mean
absolute RGB error.

## Digital edge response

Following the reasoning behind [slanted-edge tests](https://www.imatest.com/imaging/validating_slanted_edge/) and [adaptive sharpening](https://gpuopen.com/fidelityfx-cas/), measure a consistent natural edge separately from the total pixel error. Run `python3 research/optics/edge_response.py SOURCE RENDER` on the same extracted PNG directories. Repeat with `--check`. The script takes the largest positive vertical derivative within the upper arch and rejects cluttered plateaus. This measures a step in decoded luma, including real stray light, optics, tone curves and encoding. It is not a laboratory MTF estimate. No registration is applied in the full-frame comparison.

The old response rose 0.32% above the light plateau at the six fit poses. The recording rose 9.32%. The new filter uses the existing glare intermediate as a smaller, approximately isotropic guide. It compares fine and broad residuals and suppresses details of opposite sign at adjacent scales. A common code increment maintains chroma. Large shutter motion or defocus reduces the response. A conservative, separable maximum still propagates depth of field independently. No extra image or dispatch is needed.

At this stage the new profile reaches 6.09% on the fit poses and 6.84% on the other eight (recording 9.47%). A stronger single-scale trial gave 7.95% and 10.69% but visibly amplified high-frequency noise and lifted the eight-frame mean channel error from 13.224 to 13.407. The two-scale filter measured 13.251 and 37.44% of pixels within eight code levels in all channels (formerly 37.02%). Two alternating 1080p F4 cockpit runs measured 3.572 and 3.573 ms median versus 3.551 and 3.553 ms beforehand on the RTX 4060 Laptop GPU. These numbers include the whole GPU frame.

## History representation

The [temporal antialiasing survey](https://www.leiy.cc/publications/TAA/TemporalAA.pdf) discusses history reconstruction, neighbourhood clipping and the influence of dynamic range. Our neighbourhood bounds still use reversible luminance compression with signed chroma. Once the new sample is accumulated, the camera stores radiance and signed axial depth in the same RGBA16F image. The reprojected cubic taps are now interpolated before compression. Aperture, glare and shutter interpolation can use linear samples directly. A camera cut and zero-depth analytic coverage preserve the original source pixel.

This change alone made little difference to the natural edge test. Across 930 frames the mean RGB error stayed at 13.960, within-eight coverage went from 35.14% to 35.11%, and temporal luma error from 5.334 to 5.332. It removed per-tap colour inversions and restored 1080p F4 performance to 3.556 and 3.549 ms on the same laptop and route. The moving silhouette test measured a maximum one-level trail. This representation also serves the clean camera, so test focus and transitions as well as glasses mode.

## Pile depth and grazing light

The [2024 multiscale cloth work](https://doi.org/10.1145/3641519.3657426), [2025 ray and wave model](https://research.nvidia.com/labs/rtr/publication/yu2025realistic/) and [OpenPBR fuzz discussion](https://blog.selfshadow.com/publications/s2025-shading-course/openpbr/s2025_pbs_openpbr_notes_v1.3.pdf#page=51) distinguish scale, fibre scattering and the appearance of an aggregate. We use a low-cost model for the part of a felt pile that projects over neighbouring roots. The seat, clothing and coaming share the same [integrated lobe](../cockpit/cloth.py). No wave calculation is used.

For local normal n and direction v toward the eye, the tangent-plane shift per metre of pile height is v/(v·n) − n. Integrate the metric root field and its slopes at five heights along this shift. The binomial-like weights sum to one. The second moment sets pile depth and the screen footprint controls the remaining variance. This approximation neglects detailed self-occlusion and bounds travel at grazing incidence. Individual stray fibres are a separate layer.

To check the effect, select the inside of the coaming (material Felt, local v from 0.19 to 0.81) in the 1080p material buffer at the six fit poses. Use positions for which horizontal and vertical offsets of 1, 2, 4, 8 and 16 pixels remain on the part and clear of captions. Measure nonlinear Rec.709 luma in the same windows of the footage and game. For differences, omit starting pixels more than 35 levels from each median and take half the 16th-to-84th percentile interval.

| Signal | Median | 1 px horizontal | 1 px vertical | 8 px horizontal | 8 px vertical |
|---|---:|---:|---:|---:|---:|
| Recording | 128.2 | 3.0 | 3.0 | 8.9 | 10.5 |
| Surface only | 110.1 | 3.9 | 7.0 | 15.0 | 17.0 |
| Finite pile | 128.1 | 2.9 | 3.0 | 8.4 | 9.0 |

The 172,749 samples measure aggregate appearance. They do not establish that individual fibres coincide. Full-frame mean channel error on the other eight poses dropped from 13.253 to 12.944.

## Angular daylight and the side light

The forward and side windows see different fields of light. Solve the
observation in the pupil frame, where moving the eye changes both the
bearing and the aperture. The [Prague model data](https://zenodo.org/records/19140728)
include angular variation in sky radiance. Full spectral interpolation
is too costly to repeat per ray in this fixed-daylight experiment.
Use two non-negative angular end members, one for rays in the aerosol
layer and one above it. Interpolate with an exponential in elevation.
Evaluate a common forward lobe around the actual directional light.
Allowing a second direction to drift away from this light improved the
fit slightly but would detach sky from illumination on turns.

Sample sky rays at least 20 pixels inside the opening, excluding the
titles and all opaque samples. Carry the automatic gain and vignetting
through the fitted response. Fit the RGB endpoints, angular widths and
elevation falloff by robust least squares on the six calibration poses.
On the eight remaining poses the full renderer changed the mean absolute
channel error of 34,434 front sky samples from 4.57 to 4.02 levels.
The largest remaining error is near the bright edge of the frame.

The bright corner visible through the port window moves about 15° in
the world across the take. Its reconstructed intersections with the
plane of the rolled return cluster within millimetres. Use a separate
physical aperture in front of the pilot, light scattered from the bend,
and three finishes on the retaining channel. The transmission fit is
an effective contrast model under forward glare. A single video cannot
separate actual coating absorption from optical scatter. It does not
establish the type of glass or prove the origin of the highlight. The
directional attenuation relaxes off axis. No time, pose or screen
rectangle enters either law.

The eight full-view checks changed from 12.96 to 12.56 levels MAE.
The first 930-frame experiment with the new apertures and the original
undivided trim measured 13.330 levels, 20.95 dB and 38.09% within eight
in all channels. Exact equality decreased to 0.229%. Monitor both
temporal error and the actual opaque geometry as well as stills.

## Directional windshield contrast

A uniform additive veil can match the brightness of either shadow or sky
while leaving the other wrong. Use the same angle and one fitted lobe for
both inscatter and the loss of transmitted scene contrast. Keep reflection,
dust and the inner sun core separate. This follows the observational idea
behind [veiling glare measurements](https://www.image-engineering.de/en/resources/image-quality-factors/flare).
Here the foreground blade periodically occults neighboring bright sky. It
provides a dark moving target across the field while the background
constrains transmission. Combining it with samples of rendered pre-glass
radiance from the airfield reduces degeneracy between the two terms.
The fitted optical depths and back-face albedo are effective estimates for
daylight. Camera processing, compression and unknown finish limit what
this observation can identify.

Use the [rotor strips](../traveler/rotor.md) to compare the delivered video
without shifting anything. Across the 32,286 high-contrast strips (within
90 mm of each predicted centre) the mean absolute error in limited-range Y
went from 11.89 to 6.41 codes with the blade, scan and pane changes together.
Across strips with a measurable blade in both videos, the absolute centre
discrepancy went from 3.57 to 0.73 px at the median, 9.97 to 2.27 at p90.
The retained counts changed from 29,730 to 31,619. The reference was used
for fitting, and these are local diagnostics on a single sequence.

## One clock for motion and optics

[Perceptual Rasterization](https://www.homepages.ucl.ac.uk/~ucactri/PerceptualRasterization/)
treats time as part of the projection. [3DGUT](https://openaccess.thecvf.com/content/CVPR2025/papers/Wu_3DGUT_Enabling_Distorted_Cameras_and_Secondary_Rays_in_Gaussian_Splatting_CVPR_2025_paper.pdf)
addresses nonlinear camera projections including rolling shutter.
We keep one central depth sample for the rigid transforms already used
by temporal resolve. Use the inverse image velocity to sample these
layers at the [sensor position](../traveler/rotor.md). The pixel time
tracks ray angle through zoom, aspect changes and the action lens.
F4 uses the same horizontal direction for moving parts and for camera
motion. The rigid approximation limits the displacement to five delivered
pixels to avoid exposing large areas behind disoccluded edges. Rotors
compute their own nonlinear sweep, with no such limit.

A second rig solve removes the predicted displacement from landmark and
edge observations. Otherwise some rolling distortion would enter both the
camera pose and the final exposure. The held-out fastener's p90 error
increases from 0.96 to 1.34 pixels when applying scan alone. Including
it in calibration brings this back to 0.97 pixels. The residuals at the
seal change from 0.949 to 0.933 pixels at the median. On the full video
the first trial changed mean RGB error from 12.207 to 12.218 uncorrected
and 12.205 after the refit. This is a timing consistency improvement.
Image error remains dominated by other factors.

## Light admitted by a curved border

Moving the eye and banking the aircraft separate a dark surface's colour
from the light it receives. The same point on the moulding can be darker
than the old rendering against ground and brighter against sky. Compared
eight radii of spatial scatter applied to linear HDR irradiance, following
[the camera glare model](https://graphics.stanford.edu/papers/glare_removal/).
An extra broad lobe improved the dark seal at the expense of neighbouring
materials. The best unconstrained regression required a negative offset
and a gain greater than one on the narrow lobe. We did not add it.

There is a second path for light at a bonded edge. [Acrylic can guide
light](https://www.acrylite.co/resources/knowledge-base/article/what-information-do-you-have-on-light-piping?category=product-properties).
Use an effective scattering fit here. The exact construction and the
relative contributions of internal scatter, reflection and flare cannot
be identified from this recording. The input is the sky radiance through
the adjacent clear aperture. The mesh supplies the perimeter point at
the same station as each receiver. The distance across the seat controls
attenuation. The two sight lines give the direction into the clear region.
The fit uses their extrapolation by a factor of 2.38 and a 13.7 mm
half-distance. It is an estimate for this material, independent of
framing, output resolution and playback time.

For a finite angular cone with vertical density 3(1−x²)/4, let t be the
lower cut relative to its radius, clipped to [−1,1]. Direct integration
gives the visible fraction (1−t)²(2+t)/4. Its conditional mean is
3(1+t)²/(4(2+t)). Evaluate [the sky](../../shaders/airfield_light.glsl)
once at the visible centroid and apply the remaining mass. This is finite
even as the visible area goes to zero. The low angular frequencies permit
vertex evaluation. The effective skyline lies about 0.038 radians above
the geometric horizon. Distant ridge detail is averaged out by the
0.117 radian kernel. The method would need a local horizon estimate under
nearby mountains. This is not a measured model of an optical product.

Run after the [rig fit](../traveler/rig.md). A pair of native PNG
directories works in place of the two films.

```sh
python3 research/traveler/edge_light.py /tmp/rig "$SOURCE" approach.mp4
```

| Mean absolute RGB error at the projected stations | Fixed illumination | Aperture illumination |
| --- | ---: | ---: |
| Six calibration views, 2,728 interior samples | 13.021 | 5.686 |
| Eight check views, 3,645 interior samples | 14.353 | 5.974 |
| 930 frames, 425,394 interior samples | 14.684 | 6.573 |
| 930 frames, 722,708 samples including the ends | 14.807 | 9.178 |
| Whole frame over the film excluding publisher graphics | 11.767 | 11.422 |

The film includes the calibration frames. The remaining discrepancy at
the left end includes a changing width error. One A/B/B/A sequence of
930-frame GPU runs on a laptop RTX 4060 at 1920 × 1080 measured 0.1449,
0.1472, 0.1488 and 0.1463 ms average for the cabin. Power state and load
varied, so differences of a few microseconds deserve a repeat test.
