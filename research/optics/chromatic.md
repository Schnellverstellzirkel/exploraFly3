# What colour crosses a bright edge?

The moving compass in the [Grumman approach](https://youtu.be/SvJ_o_QdmI0?t=131)
has a violet line just inside the lit metal rim. The far side against the sky
loses blue. Nearby wires stay dark. In the previous wearable camera
the lens tail could add violet when a dark pixel had a bright neighbour
toward the centre. That tail contributed nothing in the other direction. A neutral grey test in
[delivery_check.cpp](delivery_check.cpp) measured +7.2 and 0.0 in B′−Y′
for those two polarities at the same field radius on the wide lens.

## Measuring a moving image

[Imatest](https://www.imatest.com/imaging/chromatic-aberration/) describes
the strong dependence of lateral colour on field radius and edge direction.
A distributed movie also contains dispersion from glass, material colour,
defocus, demosaicing and subsampling. A camera chart would be needed to
isolate the lens. [Li et al.](https://arxiv.org/abs/2606.07675) demonstrate
the importance of the optical footprint in a controlled mobile telephoto
simulation. Their lens differs from the one here. Following the separation
of camera and frame controls in [PPISP](https://research.nvidia.com/labs/sil/projects/ppisp/),
use a single footprint across lighting, scene and motion. The existing
meter, response curve, body motion and playback stay fixed.

[chromatic.py](chromatic.py) reads limited-range BT.709 4:2:0 samples.
Each chroma value covers its 2 × 2 luma cell. Measure the greatest local
luma step on every fifteenth row and column, cycling the phase. Keep
44-pixel profiles with stable eight-pixel plateaus, a step over 60 studio
codes and an adjacent difference of at least 14 codes. Order the profile
from dark to bright. Clip the normalized Y′ step to [0,1] and use it to
interpolate plateau chroma. Average the excess over the nine samples
centred on the last dark pixel. Report the median of these averages in
8-bit B′−Y′ and R′−Y′ units. This subtracts the plateau colours while
remaining sensitive to a different spread or position of the channels.
Measure 10–90% width on the median normalized luma profile.

Across the 930 approach frames the blue excess grew with distance from
the optical axis when the bright side faced inward. The same tendency
appeared during a [different moving glance](https://youtu.be/SvJ_o_QdmI0?t=51)
over 570 frames. Group scans by the projection of their direction onto
the unit radial vector, keeping projections of magnitude over 0.65.
Measure radius in half-widths with square pixels. Use the existing
[caption exclusions](../traveler/compare.py) on the approach and the same
conservative exclusions on the glance. Each cell gives inward and outward
Δ(B′−Y′). These are different edge populations.

| Source | r < 0.60 | 0.60–0.95 | 0.95–1.15 |
|---|---:|---:|---:|
| Approach | +4.1 / −1.0 | +8.9 / −0.9 | +18.5 / −3.1 |
| Glance | +3.5 / −0.5 | +6.5 / −2.1 | +12.4 / −2.8 |
| 7f4134b | +5.4 / −5.6 | +0.5 / −1.8 | +0.3 / −0.5 |
| 5f4a343 | +5.4 / −5.6 | +0.4 / −2.0 | +0.2 / −1.2 |
| fe27a68 | +2.6 / −6.2 | +7.5 / −2.7 | +19.0 / −5.6 |

## Lens and development

In [glasses.comp](../../shaders/glasses.comp) the radial coordinate is a
vector in square pixels divided by half the diagonal. Let u be its squared
length. Offset one sample of the existing 3 px guide toward the centre by
4.4 times this vector at 1080p. Scale its weight by u(2−u), reducing it
under defocus and motion. The displaced sample replaces a mixture of
70% of the current footprint and 30% of its unshifted guide. Apply the
shift separately in the [sensor primaries](../../shaders/optics_response.glsl).
For the daylight overlap matrix M and diagonal fractions D, the shader
stores M⁻¹DM in GLSL column order. Even at the largest fraction of .333,
the unshifted guide retains at least .15(1−.7 × .333)−.3 × .333 > .015
weight in each primary. The weights on a uniform field still sum to one.

An earlier trial with two sharp off-axis samples made moving points of
sunlight on water flash violet. The footprint now integrates each return
over the guide. The ratio of the 7 px surround to the displaced sample
limits colour separation on isolated glints. This is a simplified
alternative to hue-specific halo suppression, documented for example in
the [X5 ISP guide, §3.9](https://developer.d-robotics.cc/sdk_doc/versions/latest/en/multimedia_development/isp_tuning_guide/isp_tuning/isp_tuning.html).
[Development](../../shaders/camera_delivery.glsl) also reduces the transfer
of broad colour where local irradiance strongly disagrees with that guide.
The lens parameters approximate the delivered recording. They are shared
between both F4 projections and there is no luminance or white balance
fit to a particular view.

## Checks and limitations

Only the last two revisions below isolate this camera change. The earlier
render includes other material and lighting differences. All 930 frames
use the [approach comparison](../traveler/compare.py). The check columns
use the first 18 frames after each of its eight check times. These bursts
are separate from the 131 s tuning burst but included in the full film.

| Source | Inward compass rim ΔB / ΔR | Same rim, check | Inward Y′ width, px | Upper seal Y′ width, px | RGB / temporal Y′ MAE |
|---|---:|---:|---:|---:|---:|
| Recording | +36.2 / +17.3 | +35.6 / +16.7 | 1.97 | 4.90 | — |
| 7f4134b | +9.2 / +6.6 | +8.9 / +6.3 | 3.61 | 4.97 | 10.235 / 4.518 |
| 5f4a343 | +9.2 / +6.6 | +9.1 / +6.3 | 3.67 | 5.12 | 10.105 / 4.304 |
| fe27a68 | +33.8 / +17.7 | +33.5 / +17.4 | 4.34 | 4.83 | 10.080 / 4.307 |

The rim colour improves and its luma step widens. The opposite rim
changes from −2.7 to −4.7 blue against −10.3 in the video. The upper
seal retains a red deficit (−3.7 against +6.5), while some outer edges
have excessive colour. The two dark wires remain distinct against the
sky through the 18 frames at 131 s. The small overall error reduction
includes a slight increase in temporal error. Independent 18-frame
exports at game seconds 9 and 27 gave RGB MAE 9.566 → 9.520 and
10.787 → 10.781. These used [delivery.py](delivery.py) with explicit
BT.709 RGB conversion for both inputs and reference seconds 127 and 145.

On 12 moving [Wyvern cockpit frames](delivery.md), median gauge and
mountain high-pass standard deviation changed from 3.13 / 4.74 to
3.13 / 4.76 in Olden and 3.64 / 3.42 to 3.64 / 3.39 in Geiranger.
Check the lower left sun glints in the second flight. The unaided
captures at approach time 13 s and route 1 time 4 s were byte-identical.
The grey-step check now gives +24.2 / −6.4 and +23.5 / −6.1 for wide
and rectified projections, with zero at the centre and equal responses
on the mirrored edge. The neutral ramp showed zero reversal or tint.

Alternating old, new, new, old on a Radeon 780M at 1080p under RADV
gave mean resolve times of 2.304, 2.308, 2.364 and 2.432 ms, including
history, glare and playback. The difference is within run variation.
One unconditional sample of an existing quarter-resolution texture
replaces two conditional full-resolution samples.

## Reproduce

Set SOURCE to the local 1080p30 recording. Build and export each
revision separately. Run the new check and analysis on the current tree,
passing one or more exported movie paths after SOURCE.

```sh
dir=.cache/chromatic/$(git rev-parse --short HEAD)
mkdir -p "$dir"
make -f Makefile -f research/optics/quality.mk -f research/traveler/lab.mk \
    build/fly build/delivery-check build/traveler-timing
tools/validate build/delivery-check
build/traveler-timing 1920 390 72 1
build/fly --airfield --glasses --size 1920x1080 --fps 30 --mute \
    --start 0 --seconds 31 --film "$dir/approach.mp4"
python3 -m research.optics.chromatic "$SOURCE" "$dir/approach.mp4" --pan
python3 -m research.traveler.compare "$SOURCE" "$dir/approach.mp4"
for route in 1 2
do
    build/fly --single --route "$route" --mount cockpit --glasses --start 4 \
        --size 1920x1080 --fps 30 --mute --seconds .4 --film "$dir/flight$route.mkv"
    python3 -m research.optics.delivery --flight "$dir/flight$route.mkv"
done
```
