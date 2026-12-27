# Connecting trees to a sloping forest floor

Compare the same frame at the foot of a roadside tree in Olden to a real
[Scots pine stand, Os, Hordaland](https://commons.wikimedia.org/wiki/File:NorwegianScotsPineForest_Os_Hordaland.jpg)
by Aqwis. The reference has a narrow visible transition from bole to root.
Look also at [conifers in Oslo](https://commons.wikimedia.org/wiki/File:Conifer_Roots_-_Oslo,_Norway_2020-08-30_(02).jpg)
for the branching of exposed roots and at
[birches in Trollheimen](https://commons.wikimedia.org/wiki/File:Mountain-birch-Trollheimen.jpg)
for asymmetric leaning. Photos stay outside the tree library. The inspection
cameras use terrain adapted from [© Kartverket](../../assets/SOURCES.md)
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

The distinction between vertical buttresses and lateral roots is described
in [Structure and functions of Norway spruce roots](https://www.agriculturejournals.cz/pdfs/jfs/2005/07/02.pdf).
The dimensions here are visual hypotheses. The first experiment swept a
set of independent arches from each trunk. They looked like separate spikes
even where the centres touched the soil. Another experiment traced each toe
over the road shoulder. The elevation was locally correct yet the wood
pierced the road.

## Bearing surface

The outermost layer of the sliding erosion cache already evaluates a
surface with height and derivatives at 2.5 m pitch. Retain the first
component in a 256 KiB R32 ring. Four texture values specify the two
rendered triangles. Choosing the SW–NE diagonal in metres relative to
the anchor preserves fractional coordinates on distant islands. At the
lowest density the terrain is fully expanded through 180 m. Root growth
ends at 128 m or earlier depending on focal length.

`make -f Makefile -f research/erosion/lab.mk build/erosion-cache` and
`tools/validate build/erosion-cache` compare sliding and fully rebuilt
rings across 72 positions. The check compares all 4,718,592 samples to the
vertex shader's elevation, plus the height and both slopes at 4,681,800
interior positions alternating between the two triangles. The absolute
limits are 0.75 mm and 0.00075 m/m. No mismatches on the Radeon 780M.

## Growth

One angular coordinate follows bent roots from the bole outwards.
Axial sampling concentrates initially on the shoulder and then on the ends
of the feet. Adjacent ridges share their intervening groove and every ring
belongs to the same surface. All 24 forms use the same indices in one draw.
The exposed geometry is in stem radii. Anchor each vertex independently to
its receiving triangle and use the inverse transpose of that shear for
lighting. Clip the buried edge to keep the surface from emerging on the far
side of a sharp terrain crease. The roots are visual detail below flight
collision resolution.

For each near tree query both the road and village spatial indices.
Round the smallest clearance down to centimetres after reserving a 15 cm
margin. For radius r and available room d, map r to
`r / (1 + (r/d)^4)^(1/4)`. The map has unit derivative at the origin
and stays inside the disk. Its convexity as a region also bounds the
triangles between the samples. Bury the tips as they reach this limit.

The plate replaces the lower two courses of the high-detail trunk. At the
neck each of 56 samples selects its nearest vertex on the actual bent,
tapered 12-sided ring. Repeated vertices make degenerate triangles at
the join. Matching projection and lighting on both sides avoids an overlap
and a change in material there. Local position in metres is interpolated
before wrapping. This also keeps bark cracks from stretching into long
stripes on the root flare.

Each plate has an extra eight-byte record in the frame's mapped stream
with the first trunk vertex and its vertical correction. As the projected
size falls, collapse the root surface into the original two courses with
the same triangle diagonals. The remaining zero-area courses disappear.
Finish before the first crown crossfade begins. The joint assumes one
primary axis per tree. A split trunk would need a separate collar per axis.

Use the `collars` group to follow the same root from opposite sides, above
and through approach. In the first RTX 4060 Laptop comparison at width
1920 the mean of nine median GPU times rose from 2.89 to 2.91 ms over two
passes each (38 timed frames per view). These are stationary scenes.
The bark field is still an approximation using the existing stem tiles,
without measured flake normals. Relevant work includes
[Lefebvre and Neyret on growth and cracking](https://www-evasion.imag.fr/Publications/2002/LN02/bark.pdf)
and [structural analysis and procedural synthesis](https://ch.whu.edu.cn/en/article/doi/10.13203/j.whugis20250189).

Run `build/inspection /tmp/base 8 1920 shoots` using
`research/forest/lab.mk`. Check the first road edge at `roots`, the steep
bank at `foot`, and the entire stand at `glade`. The library that builds the
distant canopy never sees the added geometry.

## Boreal ground reflectance

Two calibration sets are from Finland. Both are distributed under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

* Mercier, Karlqvist, Hovi and Rautiainen (2023), [Reflectance spectra of
  boreal forest floor elements](https://doi.org/10.17632/dddb2prk4p.1),
  Mendeley Data v1. Use `spectral_measurements.csv`.
* Huang, Lassila and Hovi (2026), [Understory spectral library and
  corresponding forest attributes in northern Finland](https://doi.org/10.17632/z4tydbn245.1),
  Mendeley Data v1. Use `other_data_quadrat_level.csv` and
  `spectral_data_quadrat_level_smoothed.csv`.

Put the three original CSVs in one folder. Use the same CIE 1931 observer
and D65 tables as [the shoot study](shoots.md).

```sh
python3 research/forest/floor.py /path/to/measurements /path/to/cie
```

Integrate the visible range to linear sRGB relative to a unit reflector.
For forest floor mixtures solve for five sets of effective coefficients
with robust weights shared by all three bands. Add one observation per
class at the median of the ten strongest examples in the training fold.
This regularizes the extrapolation for stone, litter and moss, which are
rarely seen in isolation. See [the reduction](floor.py).

| Cover | R | G | B |
|---|---:|---:|---:|
| Green understory | .05057 | .07179 | .00736 |
| Moss | .08313 | .04730 | .01211 |
| Lichen | .15625 | .13241 | .08777 |
| Litter and humus | .05610 | .02692 | .02115 |
| Stone, soil and unresolved | .06775 | .06551 | .02396 |
| Decaying wood, 15 samples | .19057 | .11895 | .07132 |
| Ferns, 11 samples | .06262 | .09379 | .02305 |
| May lily, 10 samples | .06673 | .08941 | .02688 |
| Wood sorrel, 11 samples | .06812 | .09092 | .01750 |

The last four rows are direct medians. Leave out each of 45 plots in
turn, keeping the three quadrats from that plot together. Across the 135
held-out observations, predicting a single median gives a mean absolute
channel error of .016216, unregularized mixing .011640, and regularized
mixing .011458. These are effective reflectance factors for natural
assemblies with mutual shading. Pure material albedos, local species and
the moisture distribution in a Norwegian valley remain uncertain.

## From a measured stem to its surroundings

`ForestFloor` visits at most four resident 128 m pages. It takes their
packed coordinates, canopy radii and species keys without copying a second
world database. The ground map accumulates four quantities in XY. These are
the contact zone, root competition and two channels for conifer or deciduous
fall. They are heuristic spatial kernels. Their support is smaller than the
16 m page apron even for the largest representable crown.

The 80 m square uses 6.25 cm texels and moves in 8 m steps. Shading fades
between 22 and 35 m. A usable observation is therefore always at least a
metre inside the retained map. A change to distant streamed pages never
invalidates these sites. Empty space and high flight skip the splats. The
map costs 6.25 MiB, the double-buffered site list 0.5 MiB. The site limit
is implied by the four-page bound. All geometry and material passes use the
same stem diameter and species functions.

The smaller-scale surface comes from a 1.024 m periodic field synthesized
at startup from granules, bent twigs, curled laminae and thin needles.
Height gradients are weighted by reflected intensity before mip reduction.
Three independently rotated neighbourhoods blend in world coordinates with
a split origin and variance normalization. This detail contributes normal
and reflectance only. It cannot change the silhouette or cast a shadow.
The kernel, patch shape, growth rates and soil moisture are artistic
approximations. No reference photograph is projected into the renderer.

The reproducibility probe crosses six cache boundaries at each of two
sites. It also checks a substep within one cache location and climbs out
of reach. On Radeon 780M all 19,791,872 overlapping RGBA samples matched,
10,659,350 of them with nonzero litter. Peak input was 341 trees.

```sh
make -f Makefile -f research/forest/lab.mk -f research/optics/quality.mk build/forest-ground
tools/validate build/forest-ground
```

## Field layer

The photographed [Oslo bilberry](https://commons.wikimedia.org/wiki/File:Common_Bilberry_(Vaccinium_myrtillus)_-_Oslo,_Norway_2020-08-07_(03).jpg)
and [Eidfjord lingonberry](https://commons.wikimedia.org/wiki/File:Lingonberry_(Vaccinium_vitis-idaea)_-_Eidfjord,_Norway_2021-07-24.jpg)
by Ryan Hodnett show open green stems, a broad moving blade and small
gaps at the rib. The reference for the spacing is
[the Norwegian inventory model of bilberry cover](https://www.sciencedirect.com/science/article/pii/S0378112718305188).
Its interactions motivate a joint effect of light, overstorey and moisture.
See also [Deussen et al. on plant associations](https://www.graphics.stanford.edu/papers/ecosys/).
The local equations are a visual model. We have no ages for the trees
and the plots used for colour measurements contain no individual plant
positions.

The compute pass samples the existing forest floor at fixed sites on the
two triangles of each fully resolved ground cell. Each of 16 strata
permutes two shrub sites, a fern site and a grass site. Stable hashes
select the actual form and orientation. Eligibility combines litter,
light, damp and competition. A spherical bound accounts for inclination
and the maximum gust before accepting a site near a road or structure.
The visible radius follows projected size, up to 26 m, with an individual
transition for each site. The plant bends gradually from zero at
ground level under the same advected gust field as the pasture.

The 22 by 22 maximum work grid proves a fixed 15,488 + 7,744 + 7,744
instance bound. Each double-buffered slot holds a 144-byte header and
32-byte records within one MiB. The three topologies each share a single
index range across twelve physical shapes. Three indirect draws write
directional coefficients into the same visibility pass as the trees.
This avoids per-frame vertex generation and fragment lighting on obscured
leaves. The shapes have no collision volume.

On Radeon 780M, two 55-frame arcs in Olden yielded 21,737 individual
observations. The CPU ground evaluator and GPU contact differed by
0.022 mm at worst. Of 20,624 consecutive pairs the bearing and template
always matched. The largest displacement was 0.0104 mm. Minimum road or
building clearance was 49 mm. Independent CPU and GPU lane queries use
different rounding. Reproduce from the project root with

```sh
make -f Makefile -f research/forest/lab.mk build/forest-bank
tools/validate build/forest-bank
```

The second generation of bilberry shoots uses an 18–30 mm reference
blade on the mature shoot and smaller blades on two lateral shoots.
Instance scaling and environmental constraints change those lengths.
The short-stalked leaves in the [species description](https://www.treesandshrubsonline.org/articles/vaccinium/vaccinium-myrtillus/)
informed their placement. A transverse coordinate and relative length
take two spare bytes in each vertex. Integrating a tapered central vein
over the fragment footprint avoids a stripe on distant leaves. A
simplified cuticle lobe supplements diffuse transmission, inspired by
[Real-Time Rendering of Plant Leaves](https://www.microsoft.com/en-us/research/wp-content/uploads/2016/02/leaf.pdf)
and [FASPECT](https://www.sciencedirect.com/science/article/pii/S0034425720305782).
There are no fitted directional measurements for the local species.
The updated bound changed one sample in the orbit, with the same 0.022 mm
maximum error and 49 mm clearance.

### Diffuse contact

At library construction, split the plant into five connected shoots or
grass sectors. For each triangle of area A and absolute vertical normal c,
the mean projected area for cosine-weighted directions in the hemisphere is

    A 4/(3π) [√(1−c²) + c asin(c)].

It gives 2A/3 for a horizontal sheet and 4A/(3π) for an upright sheet.
Weight the triangle centroid and second moment by this measure, allowing
some light to pass through the leaf. The five 16-byte samples per plant
are stored immediately after its indexed vertices. No new vertex stream
is required. Each projected sample adds a softened solid angle in the
local ground tangent plane, falling off with inverse distance cubed for
fixed height. The second moment regularizes the integral near the centre.

The 24 m square holds 768² R8 values. Aligning the field to the 10 m
terrain anchor keeps the 31.25 mm cells fixed in space. Read optical
thickness once per receiving point and attenuate diffuse light. The
optical model approximates each small neighbourhood by its local plane,
ignores multiple scattering, and softens over a leaf width. Directional visibility is handled separately.

### Sunlight and moving eyes

A directional D16 projection covers a 16 m square with 1,536 samples on
each side. Compute the global light-plane phase in double precision, then
project relative coordinates in floats. The growth transform and gust are
shared with the view. Terrain and foliage sample the depth at their actual
position. The four bilinear visibility estimates have a small separation
controlled by receiver-to-blocker depth, an inexpensive relative of
[percentage-closer soft shadows](https://developer.download.nvidia.com/shaderlibrary/docs/shadow_PCSS.pdf).
It resolves just the first opaque blocker. A multilayer transmission method
such as [real-time importance deep shadow maps](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70178)
would be useful for several overlapping translucent leaves. The local
projection costs 4.5 MiB. The mesh remains active for potential sunlight
contributors outside the camera frustum, including plants well uphill.
Limit growth by radial distance to the positive solar ray, and bound the
axial search within the active patch of forest floor.

`forest-sun` compares a 144 by 144 patch of this projection in two places
with no wind, a moving observer, 32 evenly spaced headings and alternating
zoom. Map coordinates are aligned by whole texels. Two D16 units cover the
eye-height quantization and interpolation allowance. At the roadside,
camera culling changed 50.602% of occupied samples. A spherical guard
reduced this to 6.339%, a larger guard reached 7.423%. Extending the disk
along the light reduced this to 36 of 137,208 (0.0262%). The second
site reached 94 of 100,306 (0.0937%). The changed denominators count
the union of both occupied footprints for each comparison. The comparison measures depth stability in the two selected regions.

Reproduce the fixed 7 s approach in an RGBA8 stream, or rerun the light
comparison, with

```sh
make -f Makefile -f research/forest/lab.mk build/forest-orbit build/forest-sun
tools/validate build/forest-sun
build/forest-orbit /tmp/bank.rgba 1280 48
ffplay -f rawvideo -video_size 1280x720 -pixel_format rgba -framerate 48 /tmp/bank.rgba
```

The expanded donor set would make the eye process sun-only plants. Use
the two ends of each family's reserved range for these disjoint sets.
The light traverses both halves and the eye only the visible prefix.
Every indirect count shares one placement dispatch. Including the
additional header and alignment the current frames use 288 bytes of
commands per slot within the original one MiB.

In the 110-frame bank orbit this reduced the eye's input to 18,304 of
102,255 plant instances, keeping every light donor. The two light checks
remained identical. The largest ground error measured was 0.023 mm.
The time saving is much smaller than the reduction in eye geometry
because the shadow draws and placement still run. At 1,920 pixels wide,
an alternating pair of runs for each build on the RTX 4060 Laptop
reduced the mean of nine collar medians from 3.205 to 3.178 ms and of
twelve shoot medians from 2.838 to 2.810 ms. Run-to-run spread was of
the same order.

### Grass in the same frame

The short grass uses the identical four corner gather as the understorey.
Its 60 m placement radius fits inside the 175 m uncollapsed region. Each
plant evaluates its forest transmission at its own foot, including the
grove and the small direct shadow, and receives diffuse attenuation from
the same patch of litter. This removes a second terrain evaluation from
each candidate cell. On the six RADV tiller passes the largest contact
error was 0.0045 mm. Repeating the RTX comparison gave 3.164 to 3.179 ms
for collars and 2.813 to 2.805 ms for shoots. There is no clear change
in total frame cost. These timings describe the inspection route only.
