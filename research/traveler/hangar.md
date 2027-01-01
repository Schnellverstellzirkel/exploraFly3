# Recovering the stepped hangar beside Runway 12

The two broad rectangular roofs at approximately (240,952) and (267,999)
metres hid the open corner of this complex and missed its entrance. The
[2018 USGS 3DEP flight](https://rockyweb.usgs.gov/vdelivery/Datasets/Staged/Elevation/LPC/Projects/TX_Hurricane_2018_D18_SUPPLEMENTAL_DRRA/TX_Hurricane_B1_2018/LAZ/),
tile `14RMU905150` in the [survey set](canopy.md), resolves two main
levels, a separate steeply pitched entry and a long asymmetric rear roof.
The [20 August 2024 USDA NAIP survey](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip/items/tx_m_2909908_nw_14_060_20240820)
confirms the stepped outline beside the [newer parking area](traffic.md).
The pilots' views serve only as an independent appearance check.

## Geometry

Recent work on [piecewise planar reconstruction](https://isprs-annals.copernicus.org/articles/XII-4-W1-2026/285/2026/)
uses the change in slope to separate neighbouring surfaces. Work combining
[orthophotos and surface heights](https://isprs-archives.copernicus.org/articles/XLIX-B2-2026/459/2026/)
also motivates checking each outer boundary independently. These four
sections permit a simpler fit with manually separated interior samples.

Use `kerdata.py` and the 479.52496 m datum. Measure u and v along
and across the original 51.86 m section, centred at (240.12,951.96)
and rotated 2.329 radians from local x. Split the pulses by rounded
microsecond GPS time modulo seven as in `returns.py`, reserving residue
zero. Select returns at least 2 m above terrain in these interior boxes.
Fit z = peak − slope × |u cos θ + v sin θ − offset| with SciPy's
`least_squares` using soft L1 and 5 cm scale.

| Section | u, m | v, m | θ, radians | Offset, m | Peak, m | Slope | Median residual on reserved interior |
|---|---|---|---:|---:|---:|---:|---:|
| Side wing | −26 to −5 | −11 to 19 | 1.53779 | 4.002 | 8.150 | 0.0847 | 1.0 cm |
| High bay | −2 to 26 | −20 to 19 | −0.02973 | 12.181 | 9.784 | 0.0806 | 1.4 cm |
| Rear | 8 to 23 | −80 to −25 | −0.03497 | 12.208 | 9.424 | 0.0830 | 1.0 cm |
| Entry | 9 to 22 | 23 to 36 | −0.02597 | 15.455 | 8.142 | 0.4785 | 5.0 cm |

Use the extent of returns within 0.25 m of each fitted surface,
allowing for the model's overhang. Constrain the walls to a shared
orientation, with intersecting eaves at the joins. The rear spans
5.34 m on one side and 15.59 m on the other. In `EFSITE02` a positive
rise forms a symmetric gable and a negative rise represents a single
slope ascending toward positive local v. The two planes meet at
the same physical crest. The ridge can run along the shorter dimension.
Eaves refer to the centre height on the active terrain triangles.
Door placement, overhangs, small trims and finishes are estimates.

Across 3,630 withheld returns within u = −30…31, v = −86…42 m,
including bare ground, compare the highest modelled roof or ground
to the observed elevation. Mean absolute error falls from 0.854 to
0.242 m and the share within 0.25 m rises from 59.5% to 95.5%.
For the 1,801 returns more than 2 m above the ground the error falls
from 1.280 to 0.128 m. Occupied area intersection over union at that
height increases from 0.793 to 0.924. Vertical building edges and
the change in survey date still dominate outliers. This tests one
complex, with the terrain, original axes and broad footprint already
known from the full scan.

## Rebuilding the three affected layers

Run after [regrowth](regrowth.md), retaining the original props.
The following uses the pre-refinement layers already in the repository.

```sh
mkdir -p .cache/hangar/base
for layer in ground props stand; do
    git show 2316d65:assets/kerrville.$layer.zst > .cache/hangar/base/kerrville.$layer.zst
done
python3 research/traveler/hangar.py .cache/hangar/base .cache/hangar/result
```

The two overlapping tree echoes are removed. A 384 m square contains
the complete change in the [diffuse horizon integral](roads.md).
Of 2,660 affected sky samples, 1,011 see more sky and 1,649 see less.
Heights, terrain reflectance, vegetation and mineral material channels
remain byte-identical. Two runs produced identical compressed layers.
Re-evaluating the earlier regrowth with the generalized sky integral
also reproduced its previous ground layer exactly.

## Inspection

```sh
make -f Makefile -f research/traveler/lab.mk build/traveler-probe
build/traveler-probe estate.png 13 3 1920 0 1 357 432 120 58 -49 63
build/traveler-probe entrance.png 13 3 1920 0 1 235 882 8 -5 -12 47
build/traveler-probe trees.png 13 3 1920 0 1 173 186 7 78 -6 41
```

Each capture uses 13 s on the scene clock, three renders at 1920 × 1080,
the unaided eye and multi-draw. The final six arguments are metres
across and along the runway, metres above local terrain, heading,
pitch and vertical field of view in degrees. The same geometry was
tested in both viewing modes through 211 live flight frames with
opposed roll inputs and ±27° head turns, plus seven off-course looks.

At the original 8 m solar resolution the changes use 3,577 pages
instead of 3,573. The prop pass averaged 0.081 ms on the Radeon 780M
over the 930-frame film. Geometry alone raised whole-frame RGB MAE
from 7.134 to 7.138 and temporal luma MAE from 3.605 to 3.607. The
newly visible sunlit sheets exposed a separate lighting problem.
