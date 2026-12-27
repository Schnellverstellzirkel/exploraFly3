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
