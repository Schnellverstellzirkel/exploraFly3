# Matching the photographs

Neither EXIF camera data nor a GPS pose was available. Work with full
photo dimensions. The game receives a camera transform and lens, never
the photographs. A second draw of the same view emits the actual
sky/land/water classification as a lossless diagnostic. All error
numbers are measured in original pixels. These landmarks also guided
the fit, so this measures alignment, not generalization.

## Oldevatnet · third photograph

[Photo-to-terrain registration](https://resources.mpi-inf.mpg.de/photo-to-terrain/photo-to-terrain.pdf)
motivated using ridge silhouettes. Add the shoreline as a second
constraint at a much shorter distance. It supplies parallax that the
distant skyline lacks. Compare both contours under the same camera and
a robust least-squares loss. `olden.py` reproduces the solution from the
height grid left by `tools/dtm`. Axes and curvature follow the renderer.
Fitting both features reduced the median vertical error at the skyline
from 13.69 to 1.03 px and the median projected lake distance from 3.86 to
1.68. These are survey predictions before mesh rendering.

```sh
make build/reference
build/reference olden work/frames/olden.png .cache/olden-mask.png
python3 research/matching/measure.py .cache/olden-mask.png
```

Actual rendered contour measurements at 1280 × 786, using 60 lake and
42 skyline points, were 1.12 / 3.35 / 5.32 px and 1.12 / 2.06 / 4.03 px
respectively (median / 90th percentile / maximum). The GPU metric uses
the nearest boundary in two dimensions. Trees and airframe are excluded
from this geometry test. The pinhole model assumes centred optics, square
pixels, no lens distortion. See [terrain attribution](../../assets/SOURCES.md).


## Vatnedalsvatnet · first photograph

The shape search used 1,611 lake outlines from the
[NVE Innsjødatabase](https://www.nve.no/kart/kartdata/vassdragsdata/innsjoedatabase/)
based on ©Kartverket N50 (NVE, [open data terms](https://www.nve.no/om-nve/aapne-data-og-api-fra-nve/)).
The query to [layer 5](https://kart.nve.no/enterprise/rest/services/Innsjodatabase2/MapServer/5)
selected lakes above 0.6 km² intersecting E300000–590000, N6540000–6980000
in EPSG 25832. The outlines were for identification only. No photo pixels
were sent to external services.

On a horizontal water plane, remove roll from a centred pixel to obtain
`(x,y)` with y down. Its plan position, up to scale, rotation and translation,
is `(x,K)/(y+H)`, where H is the horizon offset and K² = H² + focal².
Use that family to compare partial arcs by normalized complex correlation
over different lengths and starts, then refine promising matches in pixel
space using point-to-segment residuals. The best refined candidate was
Vatnedalsvatnet near Geiranger. The far headland and foreground ridge
corroborate it in the existing survey. Match specific capes, then refine
the pose against the game silhouette. The independent elevation model
is coarser than some inlets. Camera pose remains an estimate.

```sh
build/reference vatn work/frames/vatn.png .cache/vatn-mask.png
python3 research/matching/measure.py .cache/vatn-mask.png
```

At the original 718 × 1280, the median, 90th percentile and maximum
errors across 57 shoreline points were 3.04, 9.75 and 23.01 pixels.
Small coves are the weak spot. The objective here is photo alignment
of the terrain, with the original photographer's airframe excluded.

