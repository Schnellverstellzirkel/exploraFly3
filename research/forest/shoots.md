# What a shoot occupies

An exposed Norway spruce limb in [Ryan Hodnett's Oslo photograph](https://commons.wikimedia.org/wiki/File:Norway_Spruce_(Picea_abies)_-_Oslo,_Norway_2020-09-25.jpg)
has a long visible leader, short secondary stems and cascades of separate green
shoots. The [pine](https://commons.wikimedia.org/wiki/File:Scots_Pine_(Pinus_sylvestris)_-_Oslo,_Norway_2020-08-24.jpg)
carries its needle bunches nearer the ends. [Downy birch](https://commons.wikimedia.org/wiki/File:Downy_Birch_(Betula_pubescens)_-_Oslo,_Norway_2020-09-02_(05).jpg)
shows distinct, wide blades, and a mixture of leaf inclinations on each twig.
Compare at branch scale. A distant canopy can have a convincing silhouette even
when every nearby shoot is a solid fan.

## Independent geometry and daylight measurements

Derived from [Borysenko, Lukeš, Hanousek, Homolová, Janoutová, Uusõue,
Noe and Pisek, Mendeley Data v2](https://doi.org/10.17632/h39f9t7fjg.2),
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The
[data article](https://pmc.ncbi.nlm.nih.gov/articles/PMC12813458/) describes
the scans, sampling and optical measurements. This analysis uses all 27
Czech and Estonian specimens. The samples span three age classes and two
crown positions with unequal counts. We use these species as proxies in
Norway. No scans or photographs ship with the game.

For each triangulated twig fit the first principal axis of its vertices. Cut
both the needles and the woody part with 173 planes across the central 66%
of the twig. At each plane take 12 azimuths across half a turn. Project the
intersections of the triangles into line segments, sort and union them.
Width is the extent between the extremes. Intercept is the sum of occupied
lengths, counting each piece once regardless of depth complexity. Open
fraction is one minus the ratio of their means. Runs count disjoint pieces
wider than 0.05 mm. All 56,052 projections contribute, with equal weight
per specimen. They are correlated observations of those 27 shoots.

| Species | Shoots | Mean width | Intercept | Open | Runs |
|---|---:|---:|---:|---:|---:|
| Norway spruce | 18 | 16.446 mm | 10.911 mm | 33.66% | 5.77 |
| Scots pine | 9 | 62.315 mm | 33.935 mm | 45.54% | 13.97 |

We integrated the reflectance and transmittance spectra using CIE 1931 2°
colour matching functions and D65 on the measured band. Results below are
equal-weight means in linear sRGB. The measured optical factors depend on
the sample holder, gap estimation, geometry and age. They constrain the local
material. Aggregating a stand also requires the probability of intercepting
light en route to each visible leaf, as in the
[stand model](../botanics/README.md).

| Species | Needle reflection | Needle transmission | Twig reflection |
|---|---|---|---|
| Spruce | .0865 .1160 .0609 | .0483 .1031 .0082 | .2127 .1281 .0709 |
| Pine | .0844 .1116 .0672 | .0536 .0825 .0188 | .1975 .1369 .0858 |

## Reproduce

Extract the inner archive from the v2 download into `$shoots`. See
[the spectral workflow](../botanics/README.md) for the two CIE tables.
The reader accepts the dataset's MeshLab OBJ convention, triangular faces
and positive absolute indices. Units are millimetres. To compare single
shoots, bole contact and stand views on the same renderer, use the second
command group. The first six views include a repeatable optical zoom. The
camera primes from the first completed real exposure and depth histogram.

```sh
make -f Makefile -f research/forest/lab.mk build/shoots build/inspection
build/shoots "$shoots"/*/3D_models/* > measurements.txt
python3 research/forest/shoots.py "$shoots" measurements.txt

build/inspection /tmp/forest 8 1920 shoots
build/inspection /tmp/forest 8 1920
```

## Growth model

[The sampler](../../engine/needles.hpp) grows individual needles about a
leader in local millimetres. Pine fascicles share their insertion and
diverge. The quoted length, pitch cosine, diameter and number of insertions
per mm are effective parameters. A fit adjusted these jointly against the
log errors of mean span, intercept, runs and length-biased run width
(sum of squared widths divided by intercept). Individual dimensions are
not uniquely identifiable from silhouettes. Twig and needle contours are
approximated by capped ten-sided tapered segments for this test.

| 24 generated shoots per species | Width | Intercept | Runs | Length-biased run vs measured |
|---|---:|---:|---:|---:|
| Spruce | 16.419 | 10.888 | 5.73 | 2.99 vs 3.15 mm |
| Pine | 62.181 | 34.154 | 14.32 | 3.92 vs 4.20 mm |

These are fits to aggregate geometry. Pixel sampling and shadowing can
change the result again. Check them in the moving forest as well.

```sh
for species in spruce pine
do
    build/shoots model "$species" |
      awk '{s+=$4; w+=$5; n+=$6; r+=$8} END {print s/NR,w/NR,n/NR,r/NR}'
done
```
