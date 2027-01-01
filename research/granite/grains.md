# A sunlit slab at walking distance

The pale blur at the foot of the Geiranger crag in `f48aacb` persists
through a locked eye with temporal reconstruction. The 260 × 270 crop
starts at (22,400) in the 1120 × 700 test view. Terrain is adapted from
[© Kartverket under CC BY 4.0](../../assets/SOURCES.md).

## Which surface does the camera see?

Use the terrain-only material probe at native resolution. Reconstruct
each point by multiplying the unit camera ray by field 7, then cross
centred differences over four pixels. Choose the sign facing the eye.
Median range is 2.92 m and the corresponding on-axis pixel width is
3.11 mm. The median geometric view cosine is .554. The material uses
.523 and its host normal differs from the reconstructed plane by 5.5°.
The slab is a single slope with no joint displacement. The middle of
the picture has a more oblique section, with a .316 geometric cosine
in the rectangle from (395,524) to (549,659).

The near patch has full sun, no snow and no visible plants. In a separate
diagnostic build I recorded `facies.ratio`, `wall.ratio` and
`chips.ratio`. Their medians were 2.14, 2.07 and .99. Two bright host
fields line up here. The 5.7 m chip field still has a 5.6 mm base texel.
The resulting median linear albedo Y was .272. For context the
[exposed-rock survey](README.md) has regional medians near .14 at 10 m
sampling. A brighter hand sample is plausible. The uniformity over
hundreds of pixels was the stronger clue.

## Resolving grains

* Use the slope and pigment of the resident rubble tile as a synthetic
  grain distribution at 1 m per tile. The same pigment feature now
  responds to a moving light. Fold the phase with the host relief.
  The native texel is .98 mm, so adding
  all the coordinates in a chart 25 km across would lose detail.
  Reduce the whole-grid origin modulo 64 m and add the subcell eye and
  ray displacement afterwards. The plane probe does the same before
  its subpixel shifts.
* The map projection covers a shelf. Blend to the two wall projections
  as the absolute vertical normal component falls from .69 to .37.
  Centre samples before the blend and normalise the weights in quadrature.
  The .477 pigment centre comes from the decoded base tile. Project
  slopes onto the host tangent before adding them. The joint lighting
  and mineral specular response both see this normal.
* At full resolution keep 16% of the host excess above .14 linear Y.
  Dark inclusions and bright grains share the remaining variation.
  The palette and contrast are visual fits, with loose debris and
  melting margins receiving a smaller contribution. Resolve the band
  up to a 6 mm footprint and fade it to zero by 55 mm. Apply it after
  the snow and plant allocation, only to the exposed share. Distant
  rock and the cheaper reflection path keep their existing filters.

[Local statistics exchange](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.70355)
motivated checking variance through projection transitions.
[Filtering after shading](https://arxiv.org/abs/2407.06107)
and [quad sample reuse](https://research.nvidia.com/labs/rtr/publication/wronski2025quadcomm/)
motivated comparing the lit result with area integration. This implementation
uses deterministic trilinear samples and needs no new asset or binding.

## Matching angles

The references are the exposed foregrounds in Palickap’s
[Nigardsbreen 23](https://commons.wikimedia.org/wiki/File:Nigardsbreen_%2823%29.jpg)
and [Nigardsbreen 26](https://commons.wikimedia.org/wiki/File:Nigardsbreen_%2826%29.jpg).
Crop each to 260 × 270 at native resolution starting at (2400,2320)
and (1870,3540), respectively. Both are different stones in cloudy light.
Unknown camera processing and ground sampling preclude fitting their
white point or physical grain diameter from these crops.

Use `measure(patch(filename, (x, y, 260, 270)))` in
[compare.py](../geology/compare.py). The last four columns give RMS of
successive Gaussian bands in encoded luma. Each test uses the same
geometry and lens. A brightness shoulder alone left the slab smooth.
Repeating the folded host at small scale produced sharply clipped streaks.

| Crop | Luma SD | 1 px | 2 px | 4 px | 8 px |
| --- | ---: | ---: | ---: | ---: | ---: |
| Nigardsbreen 23 | 46.7 | 11.52 | 12.82 | 13.01 | 11.13 |
| Nigardsbreen 26 | 39.8 | 10.51 | 9.61 | 11.06 | 10.50 |
| Original | 12.4 | 1.71 | 1.75 | 2.33 | 2.49 |
| Brightness only | 10.7 | 1.87 | 1.91 | 2.45 | 2.48 |
| Small stone chart | 31.4 | 6.90 | 5.91 | 6.84 | 6.96 |
| Small folded chart | 44.4 | 15.94 | 11.78 | 11.82 | 10.58 |
| Resolved grains | 34.3 | 11.03 | 8.89 | 9.14 | 8.21 |

The first band reaches the range of the two photos. Bands 2–8 px
remain weaker. The displayed median falls from 199 to 163. In the stride-two
material probe the linear reflectance percentiles (5, 50, 95) change
from (.188, .272, .367) to (.042, .151, .307). The median normal tilt
from the host rises from 20.5° to 26.2°. All 196,000 sampled ranges,
host normals, snow, plant fraction, cover and altitude values agree
exactly with the original. The geometric silhouette is unchanged.

## Motion, integration and cost

On a .36 m/s lateral move using the automatic sensor, the
[registered crop](../uplands/bands.py) kept 100% of tracks. Median
displacement changed from 4.25 to 4.26 px over four frames at 120 Hz.
The extra contrast increases motion-compensated luma RMS from 1.25 to
4.01. The fine-band RMS fluctuates by .47 across these five images.
Temporal reconstruction still leaves some sparkle at close range.

The Vulkan plane test, including downward faces, compares shaded samples
to a 4 × 4 integral. RMS changes from .02568 to .02734, motion error
from .01419 to .01448, and mean bias from −.00090 to +.00025. Adding
pitches .002, .005, .010 and .015 m to the test locally gives 480 cases,
with RMS .02185 to .02421 and motion .01259 to .01417. Both checks and
the reflection and water patch test pass.

A direct three-sample trial tipped RADV's terrain kernel from 128 to
129 vector registers before scheduling. Allocation rose from 128 to
168 and occupancy fell from eight to six subgroups per SIMD.
Accumulating each projection as it is read and skipping zero weights
keeps both terrain kernels at 128 allocated registers and eight subgroups.
The terrain kernel adds 174 instructions to the original 17,062.

On Radeon 780M, a local Vulkan validation run interleaved original and
new compute pipelines in one renderer. The reported medians cover
64 pairs per pose, inverting the ABBA order every 32 frames.
The 1120 × 700 land pass rose 1.9% in the test crop's view, 3.1% with
the eye 1.30 m lower, 2.2% near the north wall and .4% at 100 m.
Whole-frame changes were +1.2%, +1.2%, +.5% and −1.1%, respectively.
Power sharing and clock variation limit the precision of small changes.
The Olden [wall and grazing-sun checks](../outcrop/lighting.md) changed
by mean absolute RGB .245 and .200 display levels respectively.
With matching pose history, the north view at 100 m is byte-identical.

## Reproduction

Build both revisions separately. The material probe writes 32 floats
per sample. For stride two, compare it to odd rows and odd columns of
a stride-one control.

```bash
make -f Makefile -f research/shoreflora/lab.mk -f research/color/lab.mk \
    -f research/uplands/probe.mk build/shoreflora-lab build/color-probe \
    build/uplands-probe build/geology build/waterpatch
mkdir -p .cache/grains
camera="4379.59331 -15086.30752 952.45160 76.3 17.7 0 193.1 51.4"
SHORE_VIEW=eye SHORE_TAA=1 SHORE_WARMUP=12 build/shoreflora-lab \
    vatn .cache/grains/eye 3 1120 700 $camera 41 168 9.35
build/color-probe vatn .cache/grains/hit --cover 0 --terrain --material \
    --stride 2 --look $camera 41 1120 168 9.35 700
build/uplands-probe .cache/grains/move fjord 4379.59331 -15086.30752 \
    952.45160 76.3 17.7 193.1 51.4 1120 17 .36 4 --cross 41 --match 700 0 0
python3 research/uplands/bands.py 22 400 260 270 .cache/grains/move/{0,4,8,12,16}.png
tools/validate build/geology
tools/validate build/waterpatch
```

For the lower eye use 951.15160 m, heading 63°, pitch 9°. The two
north checks use heading 47.71912°, pitch 9.41393°, the same light
and field of view, and the respective positions (4346.41362,
−15050.59864, 934.43419) and (4280.72338, −15110.33210, 919.71327).
