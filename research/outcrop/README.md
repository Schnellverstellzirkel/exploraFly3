# Measuring cliffs in three dimensions

The ground slope in a square metre of map is a poor measure of exposed
rock. The square can cover tens of square metres of steep cliff, or even
intersect several faces. Instead, centre a *sphere* on a return, fit a
plane by orthogonal least squares and measure RMS point-to-plane distance.
Repeat with radii from 0.5 to 16 m. Also measure the angle between the
plane at the smallest scale and the plane at each larger scale. The
normal is unsigned. The analysis works without knowing the scanner's
orientation. This is the local roughness part of the multiscale approach
of [Lague, Brodu and Leroux](https://nicolas.brodu.net/common/recherche/publications/M3C2.pdf#page=7).
It does not estimate displacement between two registered epochs.

## Reproduction

From the repository root with Python 3.11+, NumPy, SciPy and laspy[lazrs] installed, run

```sh
make -f Makefile -f research/outcrop/lab.mk build/outcrop-scan
tools/validate build/outcrop-scan /tmp/walls.d32
python3 research/outcrop/planes.py /tmp/walls.d32 --count 960 --verbose
curl -fL https://opentopography.s3.sdsc.edu/dataspace/OTDS.022020.21781.1/pointcloud/lauterbrunnen_tile.laz -o /tmp/wall.laz
python3 research/outcrop/planes.py /tmp/wall.laz --count 960 --verbose
```

[Solmaz Mohadjer (2020), Rockwalls, Lauterbrunnen Valley, Bernese
Oberland, Switzerland, April 2012](https://doi.org/10.5069/G9GQ6VX7),
distributed by OpenTopography. The [survey report](https://opentopography.s3.sdsc.edu/dataspace/OTDS.022020.21781.1/docs/MetaDataTemplate_SM.pdf)
describes the stations and raw conversion. The code checks the file hash
before seeking to ten record windows between angular sweep reversals.
Treat each window independently. The unregistered data include walls,
scree, instrument noise, holes, and potentially repeated surfaces. The
scans never enter the game or repository. The sample is useful as a
scale check, not as ground truth for a particular Norwegian cliff.

The renderer draws just terrain at ten sites, five each in Olden and
Geiranger, with the regular lake masks, earthworks, LOD and real Vulkan
pipeline. Each virtual scan has 1536² range samples at 280 m nominal
standoff, about 107 mm pitch on a front-facing plane. Keep returns within
40–160% of the nominal range to reject sky and distant terrain. Read
reversed D32 directly in camera space. No surface normals, depth
derivatives, atmospheric effects, textures or shading enter the metric.

Select core points from occupied half-metre cells. Limit sampling bias
by keeping one original return per rotated 11 cm voxel, progressively
thinning to a twelfth of the support radius once it exceeds 1 m.
Exclude fits with too few observations, nearly line-shaped support or
strongly one-sided coverage. These exclusions are recorded in the counts.
The fine supports are sensitive to acquisition noise and beam size.
Adjacent supports overlap. Percentiles describe the sample and are not
independent confidence intervals.

## Baseline

Actual AMD Vulkan captures at `79066df` with 960 candidate points per site.
Entries are the median over accepted centres. Roughness is in millimetres,
normal spread in degrees relative to the 0.5 m support.

| Radius (m) | Survey RMS | Game RMS | Survey angle | Game angle |
| ---: | ---: | ---: | ---: | ---: |
| 0.5 | 29.06 | 1.40 | 0 | 0 |
| 1 | 54.50 | 12.69 | 4.6 | 0.8 |
| 2 | 108.87 | 46.33 | 7.9 | 2.3 |
| 4 | 223.04 | 129.05 | 10.3 | 4.2 |
| 8 | 443.34 | 298.65 | 12.1 | 6.2 |
| 16 | 865.66 | 669.04 | 13.5 | 8.2 |

The deficiency increases with magnification. At 2 m the 10th to 90th
percentile range is 57–242 mm in the scan and 13–115 mm in the game.
A uniformly noisy wall could still return the right median. Check the
spread, the real side profiles, persistent shadows and the same 3D
features viewed across camera angles before judging a change.

## Isolating shape from materials

Append an image prefix to the scan command to write one neutral-light
view per site. The compute pass reconstructs the geometric normal
from reversed depth. For a plane, inverse axial distance varies affinely
with screen position. At a crease the pass chooses the side whose two
neighbours predict the centre more accurately. This extends the
[shorter triangle approach](https://wickedengine.net/category/devblog/2019/09/22/improved-normal-reconstruction-from-depth/index.html)
to avoid selecting a foreground object merely because the background
surface is steep. Thin profiles narrower than two pixels remain ambiguous.
No image is used to displace or light the terrain.

```sh
SCAN_SAMPLES=36 build/outcrop-scan /tmp/walls.d32 /tmp/shape-
```

With multiple samples the probe discards eight warm-up draws per site
and reports median GPU time for the depth pass, excluding readback and
the diagnostic lighting. These isolated draws are not game framerates.
