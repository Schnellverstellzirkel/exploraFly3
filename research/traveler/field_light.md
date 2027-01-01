# Light over the Kerrville field

Compare [the pilot's arrival](https://youtu.be/SvJ_o_QdmI0?t=118) at
118–149 s with the 31 s approach at 1920 × 1080 and 30 Hz. In the native
crops the earlier pasture moved in green patches and the distant woods
were very dark. A free camera four metres above the field also exposed a
regular distribution of spots in the first sparse-clump experiment.
All field coordinates come from the [survey](canopy.md) and runway layout.
Only the measurements use footage or frame numbers.

## From soil to cut leaves

The old grass term perturbed the terrain normal, which changed even the
sign of the low sun's incidence on small patches. We now treat the grass
as a porous layer over soil. For leaf area A and projected path factors
v and l toward the eye and light, the first direct scatter integrates to
`v / (v+l) × (1 − exp(−A(v+l)))`. The two-sided [leaf
phase](../botanics/README.md) apportions reflection and transmission.
The soil sees both paths, and diffuse return from dry litter rises on
maintained ground. [Mowing changes projected leaf area](https://turf.umn.edu/light-reflection-and-mowing-patterns),
so opposing passes affect both paths. The cuts, 84 mm near managed strips
and 190 mm beyond them, are estimates. Surveyed compacted ground near
either strip receives the [pavement highlight](pavement.md). Road,
bridge, gravel and water coverage reduce that contribution.

[Filtering sparse kernels](https://www-sop.inria.fr/reves/Basilic/2009/LLDD09/LLDD09PNSGC_paper.pdf)
and [orientation-selective detail](https://arxiv.org/abs/2602.05081)
informed the sampling. In ground metres the covariance of a projected
pixel is `J Jᵀ / 12`. Add the spread of stem heights projected along the
view, then convolve each clump's Gaussian and its sun-facing derivative
with this footprint. The determinant ratio conserves the untruncated
kernel's integral. Four nearby roots per scale and a smooth cutoff bound
the work. Smaller litter and stem variations fade with footprint size.
Two displaced mip samples preserve more cross-field survey detail in
long footprints. Individual airborne leaves and grass silhouettes remain
unresolved.

## Woods and haze

Following [Bruneton and Neyret](https://doi.org/10.1111/j.1467-8659.2012.03016.x),
separate a tree's self-shadow from its neighbors' sky obstruction. At load
a temporary 2 m grid stores the upper crown surface and its owner. At
half height, take the highest slope in each of eight directions, ignoring
the same crown. A horizon at elevation a blocks `sin²(a)` of the projected
sky in that sector. Five spare bits per tree hold the mean. Both the mesh
and directional atlas adjust the equivalent slope with branch height.
The sun still uses the shadow maps. This approximation misses some
overlapping crowns and gaps within a crown.

The low aerosol used to add light without reducing transmission. The
[Prague model](https://cgg.mff.cuni.cz/publications/skymodel-2021/)
and [Hillaire](https://doi.org/10.1111/cgf.14050) distinguish finite-path
extinction and in-scattering. Integrate both exponential density profiles
along the actual segment. Mix their angular sources by optical depth,
then use the combined extinction for surface and incoming light. At
constant airfield elevation the transmission over 1 km falls from 0.747
to 0.620. The mixture is approximate on steep paths. Coefficients describe
this daylight and have no weather-station calibration.

## Native checks

The comparison starts at `9ffdba3` and includes the shared asphalt lobe.
Eight repeated draws per still, no registration, and the same publisher
graphics exclusion and fit/check split as [compare.py](compare.py) gave
RGB MAE 10.181 → 10.007 for six fit views and 10.017 → 9.820 for eight
withheld views. A temporary material and range readback let us erode
each class by one pixel and compare the same pixels on all three images.
These masks label the engine view. Real trees and buildings can differ
in both outline and position.

| Withheld pixels | Earlier MAE | Revised MAE |
| --- | ---: | ---: |
| Grass within 50 m | 10.49 | 8.83 |
| Grass 50–200 m | 8.59 | 7.75 |
| Trees 650–1800 m | 18.88 | 15.51 |
| Land beyond 2 km | 12.03 | 11.39 |

Over 300 consecutive exported frames starting at game second 10, RGB
MAE fell from 9.784 to 9.722 and temporal Y error from 5.392 to 5.262.
PSNR fell from 23.03 to 22.97 dB. The 18-frame crops below use 709 luma
in code values. Fine SD is the median standard deviation after subtracting
a Gaussian of σ = 1 px. Change is the mean absolute frame difference.
The last column compares those **signed** changes against the pilot
video before taking absolute values. Each triple is pilot / earlier /
revised. Each pair is earlier / revised.

| Reference second | Crop | Fine SD | Change | Temporal error |
| --- | --- | --- | --- | --- |
| 129 check | Short final | .34 / .93 / .54 | 6.77 / 7.91 / 6.75 | 2.92 / 1.94 |
| 131 fit | Cut turf | .62 / .86 / .56 | 2.17 / 4.44 / 2.33 | 5.20 / 3.38 |
| 133 check | Threshold | .56 / .70 / .65 | 8.25 / 9.03 / 7.65 | 9.51 / 8.66 |
| 136 check | Roll | .48 / .67 / .52 | 2.75 / 5.35 / 3.04 | 6.15 / 4.31 |
| 137 fit | Rollout | .43 / .73 / .46 | 2.38 / 5.07 / 2.48 | 5.60 / 3.42 |

An intermediate version was too smooth. At 131 s its SD was .34 and
its change .89. Bringing back dry litter increased the error on some
individual pixels while better matching the motion. Near trees at 118 s
remain roughly 15 Y codes too bright and the shoulder crop at 134 s
retains too much fine contrast. The lidar and the flight are from
different years. Separate free views over the strip shoulder,
a grove and the higher tree line checked the appearance away from the
recorded path. Broad clusters of leaves are still apparent up close.

## Cost and reproducibility

On the Radeon 780M, three alternating 96-frame runs after 96 warmup frames
gave the following median GPU times in ms. The two stages show medians
of per-run means. Clock variation was substantial, including in the
unchanged resolve pass. This test does not establish a speedup.

| First frame | Total earlier / revised | Airport | Trees | Resolve |
| --- | --- | --- | --- | --- |
| 0 | 7.31 / 7.30 | 1.36 / 1.41 | 2.38 / 2.29 | 2.65 / 2.60 |
| 350 | 5.09 / 5.53 | 1.18 / 1.27 | .68 / .75 | 2.46 / 2.71 |

The 134,370 crown estimates use 16.5 MiB during loading. Two 20-run CPU
checks gave medians of 26 and 34 ms. Rebuilding produced identical
records and preserved the lower 27 bits. Isolated maximum-radius crowns
at all four grid corners remained unoccluded. Against 96 azimuths through
individual parabolic crown envelopes within 30 m, sampling every 113th
tree, the mean absolute obstruction error at mid-height was .128.
The 95th percentile was .633, largely where crowns overlap. Geometry
and proxy draws passed Vulkan validation in both indirect modes across
207 views, 37 bins and 10,443 transitions.

Use a local copy of the reference. The crop analysis below
accepts one or more matching game clips. Use the same options on each
build to obtain a controlled comparison.

```sh
make -f Makefile -f research/traveler/lab.mk build/fly build/traveler-timing build/traveler-probe build/survey-order
build/fly --airfield --film approach.mp4 --fps 30 --start 10 --seconds 10 --size 1920x1080 --mute
python3 -m research.traveler.field_motion --start 10 --seconds 10 "$reference" approach.mp4
build/traveler-timing 1920 0 96
build/traveler-timing 1920 350 96
tools/validate build/survey-order
tools/validate build/survey-order single
build/traveler-probe grass.png 13 12 1920 0 1 36 160 4 25 -15 43
build/traveler-probe woods.png 13 12 1920 0 1 0 -600 12 -23 -6 56
build/traveler-probe crowns.png 13 12 1920 0 1 300 -900 34 125 -37 55
```
