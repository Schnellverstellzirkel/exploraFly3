# Cumulus over the fjord

This study uses the supplied photographs locally to measure light and structure.
The simulation has no photograph input. Terrain in the flight views is adapted
from [© Kartverket, CC BY 4.0](../../assets/SOURCES.md).

## 1 · What is in the second photograph?

I measured unmodified RGB bytes, with a Rec. 709 weighted sum on the display
codes for brightness. The camera frame is 719 × 1280 and positions are zero
based. The plateau of nearly neutral pixels and the blue gaps between them are
separate targets. The shape and scale of the gaps matter to the match.

| Window | x, y | size | Mean RGB | Luma p05 / p50 / p95 |
|---|---|---|---|---|
| Cumulus and sky | 241, 446 | 216 × 133 | 177, 203, 230 | 158 / 206 / 232 |
| Top of one turret | 268, 483 | 87 × 63 | 190, 213, 237 | 163 / 224 / 237 |
| Gap | 60, 538 | 80 × 87 | 141, 176, 219 | 159 / 170 / 189 |
| Thin veil | 360, 293 | 194 × 88 | 177, 198, 228 | 164 / 198 / 219 |
| Nearby white | 17, 280 | 109 × 144 | 232, 239, 246 | 230 / 237 / 246 |
| Open blue | 598, 163 | 70 × 50 | 97, 129, 184 | 118 / 127 / 132 |

The photograph has a sloping line of low clouds, broken tops, and a softer
layer overhead. The [WMO cloud atlas, Cumulus mediocris](https://cloudatlas.wmo.int/cumulus-mediocris.html)
describes the combination of fairly level bases and upward projections of
different sizes. [Remarks on Cumulus](https://cloudatlas.wmo.int/en/explanatory-remarks-and-special-clouds-cumulus.html)
describe how lighting direction changes the apparent relief. The photograph
supplies no known camera pose or exact cloud height.

## 2 · Can the weather move without crawling against the ground?

The camera moves in metres. Advect the cloud coordinates by the wind aloft,
take the remainder in a 32,768 m tile in double precision, and only then
narrow for the shaders. [Nubis³](https://www.guerrilla-games.com/read/nubis-cubed)
describes deforming a voxel field at render time. Here the same moving
coordinates serve the visible volume and its shadows. Straight advection
does not simulate thermodynamics or birth and loss of clouds.

In 640 CPU tests over 1.2 million metres and up to a million seconds,
narrowing before reduction lost as much as 0.2471 m. The revised phase
lost at most 0.000489 m. Translating the eye with the moving air for half a
second left the phase unchanged in this test. Sampling inside the GPU adds
its own interpolation errors.

## 3 · Does 40% cover describe 40% of the region?

Adapt [Schneider's 2017 modelling approach](https://d3d3g8mu99pzk9.cloudfront.net/AndrewSchneider/Nubis-Authoring-Realtime-Volumetric-Cloudscapes-with-the-Decima-Engine-Final.pdf)
to a fully three-dimensional grid as in [Nubis³, SIGGRAPH 2023](https://advances.realtimerendering.com/s2023/Nubis%20Cubed%20%28Advances%202023%29.pdf).
Generate a small periodic volume once. Hash the cells in three dimensions
using the method of [Jarzynski and Olano](https://jcgt.org/published/0009/03/02/).
Warp feature points, vary the radius per cell, and blend nearest distance
with the gap to the second nearest point. A 512 × 512 × 32 field combines
these billows with different projections for the moisture field, regional
cloud top, level of condensation and downwind lean. The voxel pitch is 64 m.

For this diagnostic, count a column if it has more than 8 equivalent metres
of condensate at model density one, before adding fine erosion. A linear
threshold gave 61.52% coverage for a request of 40%. Fitting a quadratic
in log odds gave 40.40% on the RTX 4060 Laptop and 40.48% on the 780M.
At that setting the 10th, median and 90th percentiles of the lowest
nonzero layer across occupied columns were 2, 3 and 8. The corresponding
uppermost indices were 7, 14 and 23. The thin outermost slices stayed dry
at every tested setting, preventing vertical wrap seams.

The field generation pass alone took 0.99 ms and 2.81 ms median respectively
for the 13 cover values in the initial sweep. These are warm GPU timestamps
excluding setup, readback and pipeline creation. Field generation runs on
weather changes. The test measures one deterministic tile and does not
predict opacity along a slanted view.

## 4 · How much of the sun can a wing, tree or water sample see?

[Deep shadow maps](https://aperture.stanford.edu/papers/deepshadows/gamma-fixed/)
store fractional visibility through a volume. [Hadwiger et al.](https://cgl.ethz.ch/people/archive/siggc/publications/gh06.pdf)
compress that curve. [Epic's current cloud guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-cloud-component-in-unreal-engine)
discusses Beer shadows in real-time scenes. Our map is a periodic 768²
projection onto the cloud base. Trace through the actual density from
the sun side, and accumulate the zeroth, first and second height moments
of the light removed. Below the base all receivers need just the final
transmission. Inside the layer, fit a smoothstep with equal mean and
variance to the visibility curve. Its derivative has variance b²/5 for
half-width b. Store the endpoints multiplied by opacity, so bilinear
filtering mostly weights relevant columns.

I use the visible-band approximation of a nonabsorbing water droplet.
[NASA MODIS Collection 6, Appendix D](https://atmosphere-imager.gsfc.nasa.gov/sites/default/files/ModAtmo/MODISCloudOpticalPropertyUserGuideFinal.pdf)
lists single-scattering albedo 1.000, asymmetry 0.862 and extinction
efficiency 2.100 at 10 µm effective radius, band 1. The model's condensate
loading of 0.11 g/m³ at full density gives an extinction coefficient of
0.017325 m⁻¹ using 3 Qe LWC / (4 r ρ). These parameters describe a
plausible medium. They are not measurements of the photographed clouds.
See also [Kokhanovsky, Optical properties of terrestrial clouds](https://www.sciencedirect.com/science/article/pii/S0012825203000424).

At each sun angle, 8,192 points below the layer and 8,192 within it were
checked against 512 midpoint steps. Values are mean absolute errors of
unit-scale direct transmission on the RTX 4060 Laptop.

| Solar elevation | Ground | In cloud, linear ramp | In cloud, moments |
|---|---:|---:|---:|
| 90° | .0065 | .0867 | .0069 |
| 49° | .0045 | .1060 | .0084 |
| 25° | .0038 | .1454 | .0118 |
| 13° | .0034 | .1919 | .0173 |
| 7° | .0022 | .2291 | .0263 |
| 3° | .0007 | .2540 | .0303 |

At 49°, increasing the projection resolution from 512² to 768² reduced
the ground error from .0091 to .0045. A single smooth transition can
miss separate absorbers on a grazing ray. The largest in-cloud point
error in this set was .738. The 3° case shares the model's minimum
vertical ray component of 0.06 with the numerical reference. This sweep
checks the map against its source density, including bilinear and
quantization effects. It does not check the plane-parallel assumption.

## 5 · Where does intercepted solar flux go?

Thin edges can pass much of the flux as diffuse light even when the
unscattered beam is nearly extinguished. A constant shadow floor would
confuse that illumination with directional sunlight. I first tested
[two-stream models](https://amt.copernicus.org/articles/13/3909/2020/index.html)
including the forward-peak correction in
[δ-Eddington radiative transfer](https://acp.copernicus.org/articles/20/10733/2020/acp-20-10733-2020.html).
Grazing incidence was the largest error.

Instead, solve the transfer equation on a slab at startup using
[Hansen's doubling method](https://www.giss.nasa.gov/pubs/abs/ha09400v.html)
and [Jakob et al., §3.4.3](https://www.cs.cornell.edu/projects/layered-sg14/layered-tr.pdf).
Use angular flux, 16 Gauss–Legendre directions per hemisphere and 64
azimuths over the symmetric half-circle. Normalize transition columns
after projecting the scattering distribution. Join identical layers by
solving (I − RR)D = T. The doubled layer has transmission TD and
reflection R + TRD. Four interleaved doubling sequences produce a
65 × 73 table from optical thickness 2⁻¹² through 2⁶ in quarter octaves.
Each entry records the hemispheric transmission for both a collimated
beam and a sky of constant radiance. A 10-build CPU run averaged
0.95 ms per table on the reserved core.

Independent [photon walks](https://www.pbr-book.org/4ed/Light_Transport_II_Volume_Rendering/Volume_Scattering_Integrators)
used the same [Henyey–Greenstein phase function](https://pbr-book.org/3ed-2018/Volume_Scattering/Phase_Functions).
At optical depths .1, .5, 1, 2, 4, 8, 16 and 32, measure transmission
for an isotropic sky and a beam at cosines .1, .25, .5, .75 and 1.
With 32,768 paths per case, the Monte Carlo standard error is at most
.00277. Measured absolute differences include that noise.

| Solver | Mean | Peak |
|---|---:|---:|
| Angle-independent sky closure | .11135 | .44719 |
| Coakley–Chylek | .14493 | .48805 |
| δ-Eddington | .02783 | .12196 |
| Adding–doubling table | .00177 | .01038 |

These are slab flux results under a scalar phase function. They do not
establish accuracy of edge scattering in heterogeneous 3D clouds.

## 6 · How do cloudy and clear patches share diffuse illumination?

In each projected column the fractions are direct beam, transmitted
diffuse and reflected diffuse. Obtain the first from Beer transmission,
the first two combined from the slab table, and the last by conservation.
Treat diffuse skylight separately using vertical optical depths. For a
horizontal receiver at separation h beneath a Lambertian plane the
normalized weight per area at horizontal radius r is
h² / [π(h² + r²)²]. Its equal-flux radius is h√(q/(1−q)). Use opposite
pairs to cancel the first moment. Store the resulting flux for distances
0, 512, 1024, 2048 and 4096 metres in lower mips of the shadow atlas.
A surface samples the direct shadow along the beam and diffuse response
above the receiver. This allows adjacent clouds to brighten a clear gap
while dense overcast reduces sky illumination. The [broken cloud study
by Mol and van Heerwaarden](https://acp.copernicus.org/articles/25/4419/2025/acp-25-4419-2025.html)
shows why flux is worth examining independently from local beam visibility.

The same six sun angles at 40% cover gave a maximum error in **mean**
energy closure across the tile of .00080 on the RTX 4060 Laptop and
.00018 on the 780M. Mean down-scattered solar fraction at 49° was .2848
and .2853. Maximum shift of the tile mean after spreading across all
tested distances was .00228 and .00217. The source uses a local slab
closure, constant incident sky radiance and a black lower boundary.
Ground–cloud interreflection, detailed angular variation and transport
through adjacent cloud sides remain approximations.

## 7 · Does broken lighting survive projection onto a real hillside?

The bright shoulder in the first photograph and the darker slope beneath
it are a test of direct and diffuse illumination. I compared the native
718 × 1280 Vatn projection with a clear sky and with one weather system
at three simulation times. I selected weather times by comparing the
sun visibility of manually identified patches to the moving field. The
offset is global, with horizontal advection of 7.2 m/s and base 2,280 m
above sea level. The renderer has no camera-dependent weather logic.
These are in-sample lighting checks. Matching an individual photograph's
weather requires selecting a suitable cloud phase.

| State | Bright shoulder | Shadow | Larger window, mean ± standard deviation |
|---|---:|---:|---:|
| Photograph | 188.2 | 107.0 | 137.2 ± 27.2 |
| Clear | 165.0 | 146.5 | 145.8 ± 21.7 |
| 40%, 0 s | 113.7 | 105.4 | — |
| 40%, 6,868 s | 165.4 | 96.9 | — |
| 40%, 12,998 s | 165.0 | 85.4 | 136.3 ± 24.9 |

The windows start at (503,165), (513,258) and (373,73), with sizes
89 × 42, 84 × 38 and 321 × 183. The matched phase brought local
contrast within two luma codes of the reference. Both small patches
were still about 22 codes dark. The larger window averaged RGB
(137.8,135.8,136.6) versus (119.6,140.6,156.6). This renderer snapshot
predated later sky, terrain and colour changes. The remaining warm
cast calls for a separate material and air-column comparison.

## 8 · What does dynamic lighting cost?

I measured a private renderer snapshot from 26 December with cloud
shadows enabled and the visible volume yet to be added. Two pairs of
500 headless frames after 100 warmup frames at 1920 × 1080 ran in
clear / cloudy / cloudy / clear order. The RTX 4060 Laptop GPU shared
the machine with other activity. Each pair below gives run medians
in milliseconds, with GPU tails shown separately.

| Work | Clear | 40% |
|---|---:|---:|
| CPU | .1394, .1168 | .1207, .1321 |
| GPU | .6839, .6326 | .7347, .6986 |
| Mist | .0638, .0620 | .0811, .0802 |
| Mirror | .0911, .0850 | .0915, .0894 |
| Land | .3604, .3256 | .3830, .3564 |
| GPU p95 | 1.3093, .9808 | 1.0692, 1.7276 |
| GPU p99 | 1.8071, 1.8245 | 1.7464, 2.1574 |

While the sun and the weather pattern stay fixed, advection updates
four existing uniform floats without allocations, readbacks or map
rebuilds. The direct and diffuse components share a sampler and the
direct visibility lookup uses one bilinear sample. The diffuse lookup
also interpolates across two mips. A new light direction at 49°
elevation needed about .61 ms on the 4060 Laptop and 2.58 ms on the
780M for the atlas and spreading. The rebuild cost increases toward
the horizon. A continuously rotating sun would incur this cost each
frame in this version.

RGBA8 field storage is 32 MiB at 512² × 32, the noise 1 MiB,
the 768² shadow atlas with mips 3 MiB and its intermediate 384²
surface .5625 MiB. The slab table takes 74 KiB and is uploaded once.
These are texel counts before driver padding. GPU image generation
avoids a recurring transfer of the 3D field. To repeat the numerical
checks, use the same local build directory for all commands.

```sh
make -s -j2 BUILD=build-clouds-shared build-clouds-shared/clouds build-clouds-shared/cloudslab
tools/validate build-clouds-shared/clouds
FLY_GPU=780M tools/validate build-clouds-shared/clouds
build-clouds-shared/cloudslab 32768
```

## 9 · Which empty volume samples can be eliminated?

[Nubis³](https://www.guerrilla-games.com/read/nubis-cubed) uses compressed
distance fields. [Deakin and Knackstedt](https://ldeakin.com/publications/2019_accelerated_volume_rendering/2019_Deakin_Knackstedt_Accelerated_Volume_Rendering_with_Chebyshev_Distance_Maps.pdf)
show the value of Chebyshev maps for empty traversal and
[the parallel banding algorithm](https://www.comp.nus.edu.sg/~tants/pba.html)
shows how to parallelize Euclidean distance transforms. [Muth's 2026
forecast-field renderer](https://www.cg.tuwien.ac.at/research/publications/2026/muth-2026-clouds/muth-2026-clouds-thesis.pdf)
tests coarse-to-fine density lookup. Here all three dimensions fit
inside workgroups along individual axes. That allows a compact Euclidean
lower bound in one spare byte of the existing texture.

At each lattice centre, measure distance to the **support** of nonzero
trilinear density. Each such sample spans a box extending one grid step
along each axis. A single bit in a column mask records each altitude during
density generation. Rotate the 32-bit mask to find the nearest bit in
either direction. Then do two truncated one-dimensional transforms in
shared memory, minimizing prior squared distance plus
max(0, |offset|−1)². Every saved distance rounds down to the nearest
16 m and saturates at 4,080 m. All three axes wrap, which errs on the
side of shorter skips near the cloud base and top.

The exact distance function is 1-Lipschitz. Interpolating the bounds adds
at most the mean distance to the eight neighbours using trilinear weights.
By Cauchy–Schwarz this is at most the root mean square distance, which in
grid units is √Σfᵢ(1−fᵢ) ≤ √3/2 for fractional coordinates f. Subtract
one grid step to include some subtexel rounding margin. For straight
queries this allows a jump to the earliest uniform sample at or beyond
the bound without displacing later integration samples.

I tested 32,768 rays per cover setting from within the layer, step size
16 m, lengths up to 32.768 km and no early termination. Counts of
nonempty samples and first occupied indices matched exactly. Summed
density was identical at half-float readback precision in all cases on
both devices. The brute traversal used 547.60 samples per ray on average.
These are stress rays across the field. Times are not frame times.

| Cover | Visits after skipping, 4060 | Nonempty visits | Visits after skipping, 780M |
|---|---:|---:|---:|
| 15% | 94.04 | 30.18 | 94.17 |
| 40% | 215.52 | 101.90 | 215.77 |
| 75% | 351.44 | 221.16 | 351.67 |
| 100% | 517.83 | 452.20 | 517.89 |

At 40% cover, the first implementation spent 3.37 ms on three full
transform sweeps alone on the 4060 Laptop. Early exits and reuse of
periodic rows in shared memory reduced this. Fusing the vertical pass
with density generation removed 64 MiB of logical reads and writes per
rebuild and an extra dispatch. The combined build then took about 1.28 ms
in warm runs including density generation. The ray test fell from about
1.47 to .8 ms. A 780M validation run gave 7.51 ms to build and
12.57 to 5.90 ms on the ray test. The skip benefit shrinks toward full
overcast. Test with `make BUILD=build-clouds-shared build-clouds-shared/cloudstep`
and `tools/validate build-clouds-shared/cloudstep`.

## 10 · Where does the ray enter and leave at a grazing angle?

The renderable terrain chart defines altitude with a curvature offset
relative to the eye's tangent plane. The boundary at signed initial
height h satisfies t² + 2(R+h)d_z t + h(2R+h) = 0 for a unit ray.
Keep the constant term factored and recover the small root by division,
following the numerical issue examined in
[Precision Improvements for Ray/Sphere Intersection](https://research.nvidia.com/publication/2019-03_precision-improvements-raysphere-intersection).
Intersect the outer interval with the positive view range and subtract
the interval below cloud base. A shallow downward ray can see two
disjoint cloud segments before it reaches the terrain.

`cloudshell` tests 65,536 GPU queries using mirrored negative altitudes,
layer boundaries, near-tangent and random rays up to 65 km. Of these
2,164 had a second interval. Evaluate returned crossings in double
precision using the original chart and check membership at 64 positions
per ray excluding the 1 cm boundary tolerance. On the 4060 Laptop the
largest altitude residual fell from .798 to .00253 m with zero incorrect
memberships versus 41,191 from the textbook formula. On the 780M the
numbers were .750 to .00272 m and 41,190 to zero. Altitude error is the
quantity being tested here. A near-tangent ray can travel much farther
along the boundary for the same vertical error.

## 11 · What radiance does the volume itself scatter?

The forward lobe and the broad body of a cloud have different dependencies
on optical depth. [Kallweit et al.](https://la.disneyresearch.com/publication/deep-scattering/)
condition on local and wider geometry. [Leonard and Westermann, November
2026 preprint](https://arxiv.org/abs/2611.12103) explore integrated radiance
prediction from compact ray and environment features. I tested a small
deterministic source table using the actual transfer equation in simplified
geometry. It accepts incoming and outgoing optical thickness along the
beam and the cosine between eye ray and solar direction. The solution
assumes a plane slab normal to that beam. A voxel near the irregular
boundary of a real cloud can differ considerably.

A seventeenth channel in the adding–doubling matrices tracks a
collimated normal beam. Scattering transfers its energy into the 16
angular bins. Assemble arbitrary layer pairs around a query point by
solving D = (I−R₁R₂)⁻¹T₁L, U = R₂D for two incident fields L. The first
field has unit irradiance in the beam. The second has unit radiance
in the illuminated hemisphere. Project D and U onto the phase function
in the viewing direction, dividing angular flux by polar cosine.
The first table value then has units sr⁻¹. The second is the unit
hemisphere response. Conservation makes the response to illumination
on the opposite hemisphere its complement.

The two optical coordinates each have a zero node and 41 nodes in
quarter octaves, 1/16 through 64. Let v be half the chord between
directions. Redistribute 65 angle nodes by 2v/(1+v) to resolve the
bright forward peak. The volume is 458,640 bytes of RG16F and needs one
trilinear lookup per contributing density sample. A CPU build took
19–24 ms including the flux table under contention. Upload runs once.
At 32,768 random queries against CPU interpolation, the 4060 Laptop and
780M gave mean absolute source errors of .000081 and .000045 sr⁻¹,
with peaks .00339 and .00183. Mean hemisphere errors were .000102 and
.000029.

Integrating through 11 slabs from optical thickness .01 to 64 and
then over both hemispheres showed at most .00130 unit-flux discrepancy
including numerical integration. Constant sky reconstruction across
opposite directions showed a peak .00229 error. With linearly spaced
chords those numbers had been .00218 and .00133 respectively. I chose
the revised distribution because it gives better incident-beam flux
and lowers the near-forward interpolation error.

Independent backward random walks start at the query collision,
connect the beam at every subsequent collision, and estimate incident
hemisphere probability by the direction of escape. For 14 depth pairs,
10 view directions and 32,768 paths per case, mean absolute beam error
was .00401 sr⁻¹ versus .19984 for direct single scattering alone.
The mean estimated Monte Carlo standard error was .00283 sr⁻¹. The worst
beam difference was .04641 sr⁻¹ near the forward peak of about
3.88 sr⁻¹, larger than sampling uncertainty. Mean and peak hemisphere
errors were .00170 and .01194 with mean standard error .00198. Further
accuracy would require a finer angular solve and a more faithful
droplet phase function, e.g.
[Jendersie and d'Eon](https://research.nvidia.com/publication/2023-08_approximate-mie-scattering-function-fog-and-cloud-rendering).
These results check the slab source against the same scalar phase model.
Run `build-clouds-shared/cloudsource` to check the GPU lookup or add
`32768` for the CPU photon walks.

## 12 · Can illumination follow a low sun inside the cloud?

[Shear-warp volume rendering](https://cgl.ethz.ch/teaching/scivis_common/Literature/lacroute_thesis.pdf)
describes light-space traversal of slices. [DiffusionShadow, September
2026 preprint](https://arxiv.org/abs/2609.30658) explores caching directional
volume shadows. This weather field can construct two-sided optical
depths for a changed light without a second 3D image. Use the same
integer translations at each slice when reading and writing.

The first version marched from bottom to top in 32 altitude samples.
A 3° solar elevation stretches the sample spacing to more than a
kilometre. Instead, select the largest absolute component of the solar
direction and take one grid step in that coordinate. Round the other
increments to multiples of 1/512. For a horizontal major direction
let H be the vertical rise in integer voxels for 512 steps. Use H
starting rows j. At signed step i, the height index is
j + floor((Hi+256)/512). Advancing by 512 changes height by H and
returns to the same horizontal major coordinate. The requested height
therefore determines j uniquely modulo H and fixes the number of wraps.
The remaining horizontal translation is a permutation. This establishes
that each texel belongs to exactly one path. A CPU check enumerates all
512 possible positive rises, yielding every height and horizontal
coordinate once. Rays sum the density and then store both partial
optical depths at every cell along the same path. The two bytes live
next to density and the skip distance, allowing one filtered read per
primary-ray sample.

The GPU check evaluates 65,536 test locations, half at voxel centres
and half at subvoxel positions, discarding densities below .003.
Compare to 512 midpoint samples of the original density through the
layer. Weight source discrepancies by density and divide by the summed
reference source. The direct error here measures illumination inside
the cloud, separate from the receiver map in §4.

| Sun | Source error, vertical sweep | Source error, dominant axis | Direct MAE, dominant axis | 4060 warm ms |
|---|---:|---:|---:|---:|
| 90° | 1.6% | 1.6% | .0138 | .161 |
| 49° | 3.3% | 3.3% | .0199 | .187 |
| 25° | 3.4% | 3.1% | .0145 | .275 |
| 13° | 5.4% | 3.3% | .0118 | .456 |
| 7° | 9.4% | 3.5% | .0085 | .542 |
| 3° | 15.3% | 3.5% | .0059 | .551 |

These are subvoxel results from one azimuth. Warm timings are medians
of five dispatches excluding formation and the receiver map. The two
reads and one write have a logical volume of 96 MiB. Cache reuse and
driver tiling affect physical traffic. Diagonal lattice quantization
remains visible to the numerical comparison. This model also shares
the receiver map's minimum upward component of .06. The full sweeps
only run for changes of sun or cover.

## 13 · Stable integration of the visible cloud

The [2026 TU Wien cloud study](https://www.cg.tuwien.ac.at/research/publications/2026/muth-2026-clouds/muth-2026-clouds-thesis.pdf)
and [volume graphics course](https://dvr-course.github.io/res/Advanced_Real-Time_Volume_Graphics_Course_Notes.pdf)
discuss the quality trade-offs of sparse marches. [PBRT's volume
integrators](https://www.pbr-book.org/4ed/Light_Transport_II_Volume_Rendering/Volume_Scattering_Integrators)
give a useful transport reference. For this moving observer the sampler
should keep its phase after every skipped cell. Define knots at
t(k) = bk + ck²/2 metres. Invert with
k(t) = floor(2t/[b + sqrt(b² + 2ct)]). Skip to the bin containing the
safe endpoint, preserving every subsequent knot. The 3D skip distance
has an additional .989 factor for eye-tangent curvature out to 65 km.
Intersect both shell intervals. Cap each at 1 + ceil(length/b) bins.
Clip the first and last bins to the actual endpoints.

At every occupied interval, sample the source function at its midpoint.
For piecewise constant extinction integrate transmittance analytically.
Each response carries weight T_in − T_out. Accumulate beam and diffuse
response, opacity and its distance moment in four half floats. Terminate
below 1/512 transmittance, tightening to 10⁻⁶ near the solar disc. The
centroid supplies a single distance for aerial perspective. Keep full
resolution surface silhouettes by rejecting clouds when both endpoints
are below the convex base or a surface occludes that centroid. Cloud
opacity above .5 supplies a representative hit distance. The display
pass receives axial depth, while water uses physical distance along the
reflected ray. A single centroid can mishandle partly obscured clouds
near mountains or separated patches with very different ranges.

The field, light and angular tables are shared between the panorama
probe, the main ray pass and its reflected view. The ray pass writes
a 640×360 main view and a 240×136 reflection at 1920×1080 with the
original half-resolution mirror. Together those two scratch images
occupy 2.01 MiB before allocator padding. They resize with the main
targets. No cloud history, stochastic phase or per-frame CPU image copy
is needed. The reflected path starts the atmospheric segment at the
water. Both the reflected and surround paths approximate air density
at the segment midpoint. The main view uses the mist grid.

A private 640×360 probe used five elevations (50, 2013, 2750, 3800,
4800 m), 40% cover, headings 311.883°/220° for camera/sun, a 47° sun,
and times separated by 391 s. The sample below gives the mean over
five medians of eleven GPU dispatches on the RTX 4060 Laptop. Compare
against the same directions at b = 4 m, c = 0. For opacity and beam
the metric is sum absolute difference / sum of the reference per view,
then mean over views. The tail column counts individual rays with
opacity error above .05 out of 1,152,000. Timings vary with other jobs.

| b | c | ms | Opacity | Peak | Tail | Beam |
|---:|---:|---:|---:|---:|---:|---:|
| 24 | .060 | .298 | .00042 | .068 | 5 | .00146 |
| 32 | .060 | .276 | .00054 | .088 | 7 | .00188 |
| 40 | .128 | .222 | .00088 | .132 | 129 | .00344 |
| 48 | .160 | .203 | .00114 | .239 | 299 | .00484 |
| 64 | .250 | .173 | .00188 | .427 | 1146 | .00798 |
| 48 | 0 | .314 | .00066 | .030 | 0 | .00244 |
| 64 | 0 | .260 | .00098 | .043 | 0 | .00404 |
| 80 | 0 | .228 | .00154 | .078 | 22 | .00686 |

The initial production choice is 24/.060 for main, 48/.160 reflected,
40/.128 for the aircraft probe. An alternative with three ranges and
steps 16, 32, 64 m changing at 2048 and 4096 m had a lower .043 peak
but mean .00054 and .358 ms compared to .337 ms for 24/.060 in that
paired run. The shipping GPU test `cloudtrace` sweeps eight observer
heights including −1700 m for the virtual reflection and 9000 m above
the deck. Its 192×96 angular probe took .055–.125 ms across the eight
warm medians under Vulkan validation on the 4060, with beam error
.008 or less. The separate finer 18/.05 check stayed within .003.
Its coverage comparison excludes errors from upsampling.

A captured early 1080p game snapshot, 60 frames warm then 210 frames
each, gave cloud pass p50/p95 of .413/1.307 ms in a valley, .465/1.728
banking, .497/.982 above and .232/.405 inside. Whole-frame GPU medians
were 1.193, 1.179, 1.293, .981 ms respectively, with .650 ms for a
clear valley. Setup, shader compilation, evolving unrelated game stages,
driver load and clock changes limit extrapolation to a finished game.

## 14 · Comparing nearby white, open blue and mixed cumulus

The second private photograph is 719×1280. Read numerical samples at
native size without modifying the source. Initial banking view estimate
(4627.174, −7488.68, 2013.596) m, heading 311.883°, pitch −3.23°,
roll 22.078°, vertical field 91.883°, sun 220°/47°, time 0 s. The
terrain is derived from © Kartverket, CC BY 4.0, see
[asset sources](../../assets/SOURCES.md). The first two simulations
use a 2280 m cloud envelope and .40 cover. The third uses a 2070 m
envelope and .22 cover, changing only globally available weather.
Each entry is average display RGB at a fixed photo rectangle.
The trial display used manual gain 12 and a work-in-progress response.

| Sample (x, y, w, h) | Photo | First | Trial display | Second weather |
|---|---|---|---|---|
| Mixed cumulus (241,446,216,133) | 177 203 230 | 176 178 182 | 213 218 226 | 174 193 223 |
| Nearby white (17,280,109,144) | 232 239 246 | 202 198 195 | 242 240 238 | 241 239 237 |
| Open blue (598,163,70,50) | 97 129 184 | 86 118 156 | 52 118 193 | 52 118 193 |
| High veil (360,293,194,88) | 177 198 228 | | | 66 128 201 |

These independent variables influence both contrast and perceived
coverage. The revised geographic fit from the banking camera study
puts the eye at (4526.326536, −7345.842029, 2002.083704) m, heading
311.468782°, pitch −3.329045°, bank 23.106735°, vertical field 97.01056°.
It also shows a major structural difference. Thin, streaked high cloud
above the broken cumulus is absent from the single liquid layer.
The photographed weather is a statistical reference. No photo pixels,
image-space mask or special-case heading enter the renderer.

## 15 · Separating incident light by altitude

A private receiver probe sampled the Vatn basin with the horizontal
clear-sky irradiance table. At the eye the beam normal to the sun was
(.937,.840,.722), horizontal beam divided by π was (.225,.202,.173)
and diffuse sky divided by π was (.0075,.0156,.0347). At 12,998 s
the water mask in reference area 11 (27,647 samples) saw mean direct
transmission .003 and diffuse (.0729,.0730,.0812). After terrain sky
visibility and the air-to-water interface the horizontal flux was
(.281,.302,.354) of clear. In area 13 (80,101 samples), direct was
below .001, diffuse (.0770,.0765,.0838), with ratios (.292,.312,.361).
At 6868 s the same ratios were (.366,.385,.431) and (.596,.606,.630).
At time zero both patches were sunlit. This isolates a strong moving
physical effect on water brightness.

Cloud illumination had inherited the observer altitude. The renderer
now evaluates direct and diffuse incidence at the middle of the cloud
layer. Encode the relative red and blue slopes from the illuminated
boundaries alongside these two RGB values. Below the ozone layer use
the Rayleigh cross section to interpolate the green slope. Use the
first-order 8 km density profile for the diffuse term. The CPU
`cloudsun` test probes five bases from .7 to 5.1 km, eight solar
elevations from 1 to 90° and 65 steps across the layer. Against
direct table evaluation at those 2600 heights, beam MAE drops from
.010947 for a constant centre value to .000452, peak .059192 to
.004685. Diffuse MAE drops from .000562 to .000204, peak .003989
to .001701. This comparison checks the interpolation against the
same underlying sky model. It does not bound atmospheric model error.

## 16 · Ground feedback under broken cloud

[Recent measurements and simulations of irradiance under broken
clouds](https://acp.copernicus.org/articles/25/4419/2025/acp-25-4419-2025.html)
identify surface albedo and side escape among the main influences. For
this question isolate the lower boundary of the model from the 3D
droplet scattering approximation. Start with the same Lambertian
albedo A = .18 as the atmosphere's ground boundary. In the flux atlas,
D and S are down-scattered beam and transmitted sky convolved with the
Lambertian kernel at ground separation h. P is direct solar
transmission with the same footprint displaced by h sun.xy/sun.z.
A horizontal receiver sees first-pass (D, S) diffuse and the ordinary
sharp direct beam. The cloud underside sees approximately

    U = A (D + P, S) / [1 − A (1 − S)]

in unit horizontal beam and sky flux. This sums round trips using the
hemispherical reflectance 1 − S of the lossless slab. The cloud source
receives U on its lower hemisphere. The receiver gets the additional
diffuse pair V = (1 − S) U. This is exact for a laterally invariant
slab with no intervening absorption. In the heterogeneous case the
filtered product approximates the product before filtering. The
upwelling cloud colour uses incident light at the cloud base and a
sea-level ground plane. The receiver uses its own height. Local snow
or water albedo, terrain obstruction, intervening air and side escape
remain approximations.

The next check solves the spatial problem independently. Periodically
extend the unfiltered 384² plane, and apply K, the normalized parallel
Lambertian kernel, using real 2D FFTs. Let S₀ be the unfiltered sky
transmission, F the first-pass ground incident flux including the
shifted direct beam. Iterate U ← A K[F + K[(1 − S₀) U]] from zero
nine times. Its contraction factor is at most .18. Compare to the
actual GPU samples at 128² locations for each of six sun angles and
four gaps from 500 to 3500 m. The peak algebraic balance residual
among 393,216 half-float outputs was .000220.

| Error relative to unit horizontal input | Up beam | Up sky | Return beam | Return sky |
|---|---:|---:|---:|---:|
| Mean absolute | .00485 | .00377 | .00148 | .00151 |
| 99th percentile | .01661 | .01517 | .00723 | .00828 |
| Peak | .02931 | .02054 | .03266 | .01522 |

A test of the unshifted direct term at 13°, 1500 m gave upwelling
beam MAE .0393. With the projected term and the same exact kernels
it was .0047. This warrants the extra lookup. Reuse the fourth
component of the existing irradiance atlas. No new persistent image
or per-frame CPU allocation is needed.

To reproduce, build the test with the normal build directory and run

    build/cloudground --dump >sample.bin
    python3 research/clouds/feedback.py sample.bin

The executable writes numerical arrays to stdout with diagnostics on
stderr. Validation wrappers that merge output streams will contaminate
the binary data. Run `tools/validate build/cloudground` separately.

With this term the Vatn 12,998 s flux ratios from §15 become
(.295,.316,.369) and (.307,.327,.377). In three 1080p scenes, 105 frames
after 30 warmup, land p50/p95 in ms went from .454/.663 to .395/.681
in the valley, .271/.509 to .294/.495 banking and .352/.623 to
.377/.636 above. Mirror medians changed −.015, +.001, +.002 ms.
The spread between runs exceeds some differences. The interval timings
include all land and mirror work. They do not isolate texture bandwidth.

A separate optimization candidate replaced the rationalized square
root in each march sample by the first two Taylor terms in squared
lateral distance. A paired 640×360 probe gave .291/.289 ms for the
main stride and .219/.225 for the surround stride, with identical
mean errors to reported precision. The production shader retains the
shared exact expression.

## 17 · Can small cloud edges retain the measured coarse water content?

[Wang et al. 2025](https://doi.org/10.1016/j.cag.2025.104456)
combine stratified density and a noise-driven flow map for detail.
[Nubis³](https://www.guerrilla-games.com/read/nubis-cubed) develops a
volume representation for flying close to clouds. Here I isolated the
effect of a fine trilinear detail field on both the image and the water
content represented by the cached light field.

The target is a random density Y with E[Y|x] = x for each value x of
the coarse density, and support inside the existing skip bounds.
Map a sample of the advected billows to its approximate uniform rank u.
For half-width w let c = clamp(x,w,1−w) and let
s = smoothstep(−w,w,c+u−1). By symmetry of the transition E[s] = c.
Then

    Y = x + a min(1,x/w,(1−x)/w) (s − c)

has the requested mean for any amplitude a in [0,1] independent of u.
The min term keeps the entire distribution in [0,1], includes the
fully saturated limit and preserves the exact dry support. Independent
rank is a model assumption because both fields share a periodic noise
texture. To decorrelate them, the extra sample uses a rotation and
scale with integer horizontal coefficients (19,25) and (−25,19).
This preserves the horizontal seams and produces a leading cell size
of 32,768/(8 sqrt(986)) = 130.4 m. The rank lookup uses a quartic
least-squares fit to the filtered texture's empirical CDF in the
form 1/(1+2^p(x)). For 1,048,576 positions from a rank-1 lattice the
maximum CDF discrepancy was .00184, compared with .0341 for a
two-parameter smoothstep fit. Actual layer mass and transmitted light
are checked separately. Jensen's inequality implies that preserving
mean extinction alone cannot preserve mean direct transmittance.

A first trial at w = .20 and amplitude fading across 20–86 m projected
footprints yielded mass ratios .9973–.9999 at four sun elevations.
At 49° the mean absolute mismatch against the receiver map rose from
.0044 to .0436, with a .0157 transmission bias. At b = 24 m the
640×360 timing in §13 rose from .299 to .427 ms and normalized opacity
error against a 4 m detailed reference reached .00436. With the new
camera estimate in §14 at .22 cover, 2070 m, the cloud summit patch
(268,483,87,63) follows. Band RMS compares successive Gaussian scales
in native display luminance. These include image compression,
camera response and display dithering as well as subject texture.

| Summit | 1 px | 2 px | 4 px | 8 px |
|---|---:|---:|---:|---:|
| Photo | .78 | 1.06 | 2.28 | 4.47 |
| Coarse | .39 | .44 | 1.23 | 2.91 |
| First trial | .69 | 1.14 | 2.62 | 4.43 |

The larger mixed patch also showed too much variation. At 4 px the
trial had 2.45 compared with 1.62 in the photo and 1.70 in the
coarse rendering. Those two crops argue for a variance control check
across the whole scene and a smaller discrepancy with the light field.

## 18 · Isolating square silhouettes in sparse, backlit cloud

The low-sun flight and a separate mountain test at 13.3° and .06
cover revealed square outlines on small puffs. The grid contained
nonnegative density. One wet lattice sample therefore occupied almost
the entire 2×2×2 cube around it. A strong forward lobe made even very
small densities visible. The distinction between interpolating
density and interpolating the field driving it is discussed in the
[hardware volume rendering reference](https://vcg.seas.harvard.edu/publications/20040101-hardware-accelerated-volume-rendering/paper#page=3)
and [analytic volume integration study](https://www.cs.cit.tum.de/en/cg/research/publications/2021/analytic-ray-splitting-for-controlled-precision-dvr/).

Store signed saturation potential in the same byte as before, with
128 marking onset and 248 marking full condensation. Trilinearly
interpolate potential and only then apply the smoothstep transfer.
The skip field uses a conservative wet bit for every unrounded
potential above 128. The light paths, primary view, shadow and
reflection all use the same material law.

Straight interpolation lost 10.0% of integrated water at .06 cover
and 2.8% at .40 in 262,144 subvoxel probes per setting. The loss is
largest in sparse clouds where the low end of the nonlinear transfer
dominates. In a separate numerical fit, compute the positive potential
increment needed to match the total of the continuous generator. At
.06, .40 and .90 cover the increments were 4.109, 2.116 and .961
UNORM counts. The quadratic through these values in log odds x is
.082 x² − .591 x + 1.863. Apply it when forming the volume. At .22
and .75 cover, withheld from the fit, mass ratios were .9998 and .9998.
The following GPU test changes the sample sequence and checks nine
cover settings. Each result compares the old interpolation and the
new one against direct evaluation of the same continuous generator.

| Cover | Density MAE before | After | Support mismatch before | After | New mass ratio |
|---:|---:|---:|---:|---:|---:|
| .06 | .00048 | .00034 | .00511 | .00092 | 1.00315 |
| .13 | .00184 | .00127 | .01445 | .00257 | 1.00011 |
| .22 | .00369 | .00255 | .02560 | .00486 | .99929 |
| .35 | .00639 | .00439 | .03826 | .00720 | 1.00052 |
| .40 | .00740 | .00510 | .04239 | .00816 | 1.00025 |
| .55 | .01048 | .00712 | .05403 | .00980 | .99937 |
| .72 | .01402 | .00932 | .06321 | .01128 | .99926 |
| .75 | .01465 | .00969 | .06391 | .01188 | .99935 |
| .90 | .01797 | .01138 | .06767 | .01151 | .99991 |

The support criterion is a density of .001. The peak pointwise error
at .40 still reached .382 and the occupied **column** fraction rose
from .404 to .411 in the discrete field. This test isolates smooth
shape reproduction from the independent fine detail in §17. Refit the
profile if the underlying procedural shape changes.

## 19 · Matching the primary ray, sun and moving observer

The final detail transition in this pass uses w = .36 and attenuation
1 − smoothstep(0,80,footprint). Beyond 80 m the projected ray footprint
approaches the smaller billow spacing and can skip the detail lookup.
The main and mirror cameras compute the footprint from their actual
projection. The shadow map uses its 42.67 m texel spacing. The small
surround probe and the digital illumination sweep retain the coarse
expected water content. This keeps the large volume and source table
shared without another image. Detail and shadow creation reuse the
existing noise volume.

The 49° receiver comparison against a direct 8 m walk through the
fine field improved from .0287 MAE using a coarse shadow to .0203
with filtered detail. Against a 512-sample march at the actual map
footprint, MAE was .0074. At 90°, 49°, 25° and 13° in the finer
comparison the mass ratios ranged from .9981 to .9999 with transmission
bias .0058–.0068 on the 4060. The 780M gave .9983–1.0001 and
.0057–.0067. The measured map creation at 49° changed from .804 ms
to .875 ms in one paired run. It is reused while light and cover
stay constant.

The 640×360 test gave .341 ms coarse and .429 ms detailed with the
same signed shape. Normalized opacity and beam errors against the
4 m detailed reference were .00148 and .00422. The largest opacity
error was .091, down from .544 with the first detail trial on the
signed field. The initial fade depended on integration step width,
so the reference and the tested step could see different fields.
The revised fade depends on the optical footprint alone. In the
bank summit crop the resulting 1, 2, 4 and 8 px RMS values were
.57, .96, 2.39 and 4.30. The mixed patch at 4 px still has excess
contrast, 2.39 against the photograph's 1.62. A single projected
cloud sample still covers roughly 3×3 display pixels. Distant
backlit puffs can show that footprint.

The `cloudmotion` test flies at 150 m/s and 180 Hz, comparing two
frames against the 4 m march in both frames. Include six altitudes,
a sparse low sun and one crossing of the horizontal wrap. At
384×216, peak temporal MAE of opacity across poses was .000203 on
the 4060 and .000186 on the 780M. The highest 99.9th percentiles
were .00635 and .00610 respectively. These errors measure the
difference between opacity changes, before scene compositing,
exposure and display filtering. The test does not bound camera
rotation or low-resolution spatial reconstruction error.

Reproduce with `cloudshape`, `clouddetail`, `cloudmotion`, `clouds`
and `cloudstep` from the same local build directory. The dedicated
step test counted zero skipped contributions at all four cover
settings on the signed field.

## 20 · A tighter lower bound from the same distance byte

[Deakin and Knackstedt](https://researchportalplus.anu.edu.au/en/publications/accelerated-volume-rendering-with-chebyshev-distance-maps/)
study skipping with distance maps and [the 2024 IEEE VIS
work](https://arxiv.org/abs/2407.21552) addresses changes in
classification. Here the transform is already built. The next
question was how much additional space a trilinear read can certify.

Let p be the query point, P its random grid vertex with probabilities
given by trilinear weights and q the point of the support nearest p.
For the stored lower bound L on distance D,

    E[L(P)]² ≤ E[|P−q|²] = |p−q|² + E[|P−p|²]
                          ≤ D(p)² + 3 × 64²/4.

The cross term vanishes since E[P] = p. Subtract 9 m from the
interpolated byte to cover texture weight rounding, then use
(d − 9)² − 3072 as a conservative squared step. If d < 9 this
expression is negative and cannot be selected. The old linear
bound subtracted 64 m everywhere. At d = 128 m this change raises
the skip from 64 to 105 m before the curvature guard. Only take
the square root if the bound is larger than a bin.

The 16 m fixed-sample test at .40 cover dropped from 218.66 to
198.10 lookups per ray on the 4060. In four weather states both
GPUs gave zero missed contributions. A paired 640×360 detail probe
cycled four implementations and then reversed their order. At
each of the five heights it recorded two sets of 17 dispatches
per variant. The means of per-set p50/p95 were .428/1.712 to
.399/1.442 ms on the 4060 and 2.203/2.694 to 2.084/2.923 ms on
the 780M. The small sample and noisy tails do not establish a tail
latency improvement. On both devices the output half floats were
identical for all variants.

An anisotropic experiment stretched the distance metric vertically
by factors 2, 4 and 8. Dividing by the corresponding ray speed and
using the larger interpolation variance retained agreement, but
the .40-cover sample counts were 196.12, 217.05 and 263.41.
The simple isotropic bound keeps a smaller margin and lower
preprocessing cost.
