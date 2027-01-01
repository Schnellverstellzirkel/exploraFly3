# Directional light in fractured rock

A bright area on a granite or gneiss face can be a mineral vein, the
tilted lip of a joint catching sunlight, or a gap receiving less sky.
Separating those effects is important when circling a face. This material
adds directional transport at intervals below the terrain grid. It applies
to the Norwegian surveys and keeps the existing snow and plant allocation.

## Geometry and lighting

[NGU mapping at Åknes](https://static.ngu.no/upload/publikasjoner/rapporter/2008/2008_042.pdf),
[mechanical weathering](https://diglib.eg.org/items/746b88cc-a946-435d-a248-986036057849),
[implicit blocks](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-04360946/)
and [recent joint trace modelling](https://link.springer.com/article/10.1007/s00603-026-06119-1)
inform the geometry. The joint tile is synthetic. It cannot identify a
particular local discontinuity. A 96 m periodic patch contains tilted slab
faces, smaller cross cuts, 696 bounded offsets and 1,310 finite joints with
bevelled lips. Both attached blocks and recesses left by detached neighbours
appear. A weathering field breaks up the partings. Pigment varies across
the plates and quartz occurs intermittently. Position is evaluated in the
[existing survey frame](../geology/README.md), shared across views.

[Sloan and Cohen](https://www.ppsloan.org/publications/bs.pdf) sample
azimuthal horizons. [Heidrich et al.](https://www.cs.ubc.ca/~heidrich/Projects/HFVisibility/)
connect direct occlusion to scale. [Ambient apertures](https://www.chrisoat.com/papers/AmbientAperture_I3D2007.pdf)
and [bent cones](https://graphics.tudelft.nl/Publications-new/2011/KRES11a/SS_Bent_Cones_Klehm11.pdf)
suggest how to compress a directional opening. For the flight renderer the
goal is a relightable, filterable response with no per-frame height march.

The bake takes 14 samples along each of 16 azimuths to 2.25 m, wrapping at
the map edges. At each azimuth start at the highest of the geometric
horizon, the local tangent and zero elevation. Integrate the positive
incidence cosine over solid angle from that limit to zenith. The area
divided by π gives the hemispheric access A. Its vector moment points
towards incoming irradiance, including off-centre openings. Average pigment
and both pigment-weighted integrals over each mip footprint before
normalising. RG stores the tangent components of this direction, B relative
pigment and A the integrated access. The loose blocks in layer zero retain
their original bytes. Their directional correction uses height and squared
tilt fitted against ray tests. Relative sky occlusion was already present
in that field.

At a directional cosine c the diffuse lobe is
`A max(0, c − k) / (1 − k)²`. A resolved texel uses k = 1 − A. Each mip
drops the cutoff by one fifth of its original value, reaching an ordinary
cosine at 3 m per pixel. The sphere integral remains πA. The shader passes
the ratio to the existing direct cosine and attenuates specular visibility
at the same opening. Indirect light uses A. The coarsest map and mirror
retain mean sky access. Tangent perturbations support overhangs without
dividing by the vertical component. This local approximation does not
replace terrain cast shadows or multiple scattering.

## Reproduction

From the repository root with a working Vulkan build, NumPy and zstd, run

```sh
mkdir -p .cache
make build/strata build/geology build/waterpatch
build/strata .cache/strata.mat.zst .cache/talus.mat.zst .cache/geometry.f32
cmp .cache/strata.mat.zst assets/strata.mat.zst
cmp .cache/talus.mat.zst assets/talus.mat.zst
python3 research/lithic/raycheck.py .cache/geometry.f32
tools/validate build/geology
tools/validate build/waterpatch
```

The optional geometry export contains independent joint and talus arrays of
1024² float pairs in height and relative pigment order. The check traces
48 half-texel intervals in each of 24 off-axis directions. Twelve additional
elevation samples per azimuth form an equal-solid-angle reference over
24,576 texels in 96 patches. Values below are RMS error in unit-irradiance
diffuse response. The rays use a denser quadrature over the same geometry.
They quantify approximation error, independent of flight exposure.

| Pitch in metres | Normal alone | Static occlusion | Fixed cone | Filtered cone | Sky |
| --- | ---: | ---: | ---: | ---: | ---: |
| .094 | .1728 | .1609 | .1114 | .1114 | .0106 |
| .188 | .1456 | .1383 | .0921 | .0901 | .0076 |
| .375 | .1207 | .1190 | .0868 | .0741 | .0063 |
| .750 | .1003 | .1022 | .0907 | .0587 | .0055 |
| 1.500 | .0860 | .0886 | .0933 | .0415 | .0053 |

The separate talus check estimates coefficients in the western half and
checks the rounded shader approximation in the eastern half. RMS error in
sky access falls from .1434 with the mean alone to .0927. Loose scree is
less accurate than the full joint representation.

## Native pictures and flight

The photo comparisons use original pixel dimensions. Nothing from these
references ships in the material. Narrow breaks terminate at other cuts in
the [Oldedalen view from Hoven by Simo Räsänen](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg).
Both bright hinges and deep recesses occur in the same patch. In the
[Geiranger face](https://commons.wikimedia.org/wiki/File:Geiranger_fjord,_face_in_the_vertical_cliffs.jpg),
[wall](https://commons.wikimedia.org/wiki/File:Geiranger_fjord,_vertical_cliffs.jpg) and
[block field](https://commons.wikimedia.org/wiki/File:Geiranger_fjord_rocks_and_vegetation.jpg)
by Szilas, distant sheets can be much smoother.

Use the same [spatial and registration measurements](../uplands/bands.py)
on the references and the game. The three values are RMS contrast in
8-bit grayscale codes at successively wider scales. The first is a
high-pass residual at σ .84 px. The next two are the differences between
successive Gaussian levels at doubled σ, scaled by √2. Focal length,
distance, cloud, camera sharpening and exposure vary. Treat the results
as checks for lost or excessive detail. Matching all three numbers would
not establish geographic or photometric agreement.

| View | x y width height | RMS 1 / 2 / 4 |
| --- | --- | ---: |
| Hoven | 1072 992 257 229 | 15.08 / 15.52 / 13.10 |
| Geiranger face | 1465 1824 472 354 | 6.18 / 8.67 / 10.60 |
| Geiranger wall | 1566 2078 472 354 | 2.42 / 2.90 / 5.27 |
| Geiranger blocks | 1635 892 472 354 | 8.29 / 12.43 / 13.68 |

Rebuild the executables and shaders for each revision. Pair them with
their own assets. For the two oldest revisions also copy the
[probe source](../uplands/probe.cpp) and [link rule](../uplands/probe.mk).
The inspection script runs a single view per invocation.

```sh
make -f Makefile -f research/uplands/probe.mk build/look build/fly build/uplands-probe
i=research/lithic/inspection.sh
$i side .cache/side.png
$i side .cache/shade.png 112 55
$i traverse .cache/traverse
python3 research/uplands/bands.py 440 85 506 450 .cache/side.png
python3 research/uplands/bands.py 534 265 231 236 .cache/traverse/{0,8,16,24}.png
for t in 2 2.06667 2.13333 2.2
do
    $i lens .cache/lens-$t.png "$t"
done
python3 research/uplands/bands.py 1350 295 560 330 .cache/lens-{2,2.06667,2.13333,2.2}.png
PERF=1 $i traverse .cache/perf
```

The following comparisons isolate the material at `9b67367`. Its base
`54a3abc` already excludes canopy colour on bare faces. Older builds
showed green even on this wall. Each row gives the narrowest band. The
first three stills use fixed exposure 12, sun heading 193.1° and elevation
51.4°. Lens uses the game's cockpit F4 preset on route 8 over
Vatnedalsvatnet, 1920 × 1080 at 2 seconds.

| Frame and native crop | 56196c0 | 118a3ce | 54a3abc | 9b67367 |
| --- | ---: | ---: | ---: | ---: |
| Side 440 85 506 450 | 8.81 | 8.80 | 11.73 | 14.75 |
| Bank 390 90 80 275 | 6.10 | 5.96 | 8.94 | 8.36 |
| Gully 132 163 193 245 | 6.42 | 6.39 | 9.49 | 9.20 |
| Lens 1350 295 560 330 | 3.72 | 3.55 | 4.37 | 3.96 |

On the side wall the three bands went from 11.73 / 12.99 / 15.57 to
14.75 / 15.30 / 16.60. Median gray dropped from 74 to 68 and the 95th
percentile from 203 to 191. The widest band is stronger than in the Hoven
photo. Repeating the side crop at 250° / 53° gave 11.84 → 14.59 in
the first band, 112° / 55° gave 8.36 → 8.60 and 246° / 23° in deep
shade gave 2.01 → 1.88. At 82° / 14° it fell from 1.26 to 1.16.
The response depends strongly on which lips the sun reaches. No change
to the camera is needed for either direction.

### Motion and camera angle

The probe moves at 120 Hz, saving every eighth frame. Lens uses four
independent single-frame game captures at the same time spacing, so it
tests spatial stability without temporal history. The table gives
bidirectionally trackable sites in percent, median displacement in pixels,
and intensity RMS after tracking. It includes disocclusions, slight
registration errors and velocity changes. High contrast raises this
residual even when an edge stays attached to the wall.

| Native crop | 56196c0 | 118a3ce | 54a3abc | 9b67367 |
| --- | ---: | ---: | ---: | ---: |
| Traverse 534 265 231 236 | 100 / 6.84 / 3.10 | 100 / 6.84 / 3.09 | 100 / 6.85 / 3.26 | 100 / 6.84 / 4.05 |
| Approach 283 108 311 290 | 100 / 2.81 / 3.88 | 100 / 2.82 / 3.88 | 100 / 2.82 / 3.42 | 100 / 2.82 / 3.35 |
| Crossing 180 272 600 190 | 76.10 / 43.47 / 8.19 | 76.09 / 43.45 / 8.19 | 75.61 / 43.53 / 8.00 | 74.45 / 42.44 / 8.27 |
| Valley 740 359 670 406 | 66.98 / 5.15 / 3.61 | 66.99 / 5.16 / 3.57 | 66.95 / 5.16 / 3.49 | 66.97 / 5.15 / 3.43 |
| Lens, same crop | 99.77 / 1.62 / 2.35 | 99.81 / 1.64 / 2.23 | 99.67 / 1.74 / 2.78 | 99.64 / 1.74 / 2.54 |

The traverse is the most visible trade. Its detail rises from 6.74 to
8.22 and registered error per unit of fine contrast from .48 to .49.
The two low-sun flights at 181 96 431 318 keep over 99.8% of sites.
At 246° / 23° and 82° / 14°, respective errors change from 1.75 to
1.62 and 1.89 to 1.73. The Geiranger crossing and valley are held-out
scenes. Crossing within 10 m of the cliff remains the hardest case.

For a real moving rock wall, [William Lewis, F-15E low-level aerials](https://www.dvidshub.net/video/835450/f-15e-low-level-aerials),
1920 × 1080 at 59.94 Hz, frames 2618, 2622, 2626 and 2630, crop
1390 170 490 315 yields 34.14 / 43.96 / 10.17. First-frame bands
are 8.72 / 11.36 / 10.56. The rendered crossing has similar pixel travel
and lower contrast. The Nevada face, canopy, aircraft and camera differ.
The reference shows moving shadows between angular plates even near
the limit of reliable image tracking.

### Displacement trial

[Tatarchuk](https://www.realtimerendering.com/advances/s2006/Tatarchuk-POM.pdf)
and [Hoetzlein](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70235)
describe more complete intersection methods. A separate prototype
tested a single view-dependent offset, adding the angular material to
`14fc68c` with `EF3_OUTCROP=10` and transporting both light and pigment
from the shifted texel. A gather decoded signed height in 12.5 cm steps
from four low pigment bits. It faded at grazing incidence and pitches
above .08 m. At view cosine .42, displacing by .18 and .42 times the
height folded .29% and 3.26% of a random set of 262,144 bilinear samples.
The test counted a nonpositive Jacobian determinant along the shift.

Registered errors for contact (364 116 460 292) were 3.29 / 3.29 / 3.29
at zero, low and high gain, glance (142 76 430 315) gave
3.48 / 3.60 / 3.61 and face (92 28 458 326) gave 3.95 / 3.96 / 4.04.
The crossing lost trackable sites from 81.54% to 80.81% and 80.09%.
The shipped material keeps all eight pigment bits and leaves displacement,
occluding outlines and large cast shadows to the terrain.

### Cost and validation

The two-layer 1024² texture uses an extra 5,592,404 bytes of texel
payload across 11 levels, retaining the existing sampler count.
Compressed size goes from 5,147,766 to 10,362,149 bytes. The local C++
bake took 2.93 s including compression versus 1.06 s previously. Median
in-memory Zstd decompression over 63 runs was 11.09 versus 5.39 ms once
at load. No per-frame CPU generation is involved.

AMD Radeon 780M RADV land pass p50 / p95 milliseconds, median of three
53-frame runs after twelve warm frames. Each probe alternated revisions.
The shared mobile GPU varied considerably. For example, traverse p50 on
the material ranged from 2.12 to 3.60 ms. These timings describe cost on
this integrated GPU, with no claim about dedicated GPU frame rates.

| View | Resolution | 54a3abc | 9b67367 |
| --- | --- | ---: | ---: |
| Traverse | 1120 × 630 | 2.14 / 2.52 | 2.71 / 3.20 |
| Approach | 1120 × 630 | 2.50 / 2.96 | 2.72 / 3.16 |
| Crossing | 960 × 540 | 1.06 / 1.29 | 1.19 / 1.41 |
| Valley | 1536 × 864 | 3.78 / 4.72 | 3.79 / 4.31 |

The 320-plane test includes signed slopes, a downward plane and
supersampled motion. Integration RMS changed from .02790 to .02701
and motion error from .01486 to .01420. The surveyed 192-case subset
gave .03351 and .01719. Waterpatch validation retained the original
linear RGB means .02165 / .02351 / .02621. In unrelated survey controls,
route 3 fin at 4 s and route 4 chase at 7 s, RGB frame differences were
below .01 display code RMS at 1920 × 1080.

### Loose gravel on steep faces

The concavity and beach terms could place debris on an overhang. Its
horizontal projection stretches by the reciprocal of the absolute
vertical normal component. At a vertical wall it degenerates into a line,
visible at close range even in the weak gravel fraction.

[Field studies of talus slopes](https://www.sciencedirect.com/science/article/abs/pii/S0169555X03002265)
put a typical steep upper segment around 35–40°. In `6c57dc3` the support
for both rubble fields fades from full near 40° to zero near 55°.
That extra margin allows unresolved ledges. At and beyond 55° the
shader skips both map-view samples. Triplanar mineral seams remain.
The change also affects the slope and deposit feeding the existing
vegetation and snow rules. It does not move the terrain.

I checked this patch separately on `03b2c3a` with transported normals,
tilted sky response and `EF3_OUTCROP=10`. For the contact crop
340 58 378 298, the RMS ratio of horizontal to vertical first differences
of the finest band dropped from 1.51 to 1.08. The dark vertical stripes
gave way to angular, intersecting planes. The same ratio in the glance
crop fell from 1.60 to 1.40. On the left of the side view (5 171 275
236) fine contrast rose from 9.18 to 12.52. The main side crop retained
14.25 / 14.33 / 15.80, and 14.40 / 14.72 / 15.78 with sun at 250° / 53°.
At 112° / 55° it measured 8.02 / 6.71 / 7.54.

Contact tracking remained 99.98% at 5.54 px with registered error
2.73 → 3.00. Glance remained at 100%, 5.48 px and 3.04 → 3.15.
Crossing gave 82.20%, 38.29 px and 6.08 → 6.00. The four reservoir
frames with F4 gave 99.61%, 1.74 px and 2.53. The 320-case integration
and motion errors were .02634 and .01374. Without those separate
terrain and lighting changes, `6c57dc3` measured .02678 and .01429.

For comparison, `6c57dc3` alone yields 16.31 / 16.65 / 17.67 on the
side, with fifth percentile gray 10. The tilted sky and terrain changes
bring that percentile to 15. Both the dark recesses and the very strong
fine contrast make it important to compare on the integrated terrain.
The isolated traverse, approach, crossing and valley at `6c57dc3` have
registered error 4.58, 3.42, 8.33 and 3.43 respectively.

On `03b2c3a` with and without the support patch, 780M land p50 changed
from 2.37 to 2.58 ms on contact, 2.70 to 2.41 ms on glance, 2.99 to
3.26 ms on traverse and 2.42 to 1.87 ms on crossing. These are single
short runs. Skipping two reads on a steep face does not guarantee a
speedup in groups of pixels spanning both shelves and steep rock.
