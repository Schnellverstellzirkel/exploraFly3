# Outcrops with multi-valued contact

This study uses `7cd905c` and the Olden and Geiranger data at that revision. See
[terrain credits](../../assets/SOURCES.md) for survey provenance. The two
families of fractures are a model. Individual ledges are not identified geological features.

## Which surface is present?

* The surveyed heights, earthworks and sparse controls provide the host surface.
  [Exposure](../../engine/cliff_exposure.cpp) reserves waterlines, roads and rooted
  shelves before selecting steep rock. Both rendering and collision use this field.
  An empty field, lack of indexed multi-draw support or an over-budget combined
  storage buffer retains ordinary ground. `EF3_OUTCROP=0` disables the new path.
* In [joint.cpp](../../engine/joint.cpp), oblique coordinates and two successive
  horizontal shears at constant height allow the surface to turn back on itself.
  A vertical ray can cross rock several times. The control directions draw on
  [Åknes measurements](https://cgs.ca/docs/geohazards/GeoHazards4/geohazard/technologies/Oppikofer.pdf#page=4)
  and the [NGU structural survey](https://static.ngu.no/upload/publikasjoner/rapporter/2008/2008_042.pdf#page=12).
  The coordinate changes are directly invertible at constant gain. Where gain
  varies, apply the forward map to triangles for intersection. Use the transported
  gradient for appearance and the actual depth plane for shadow reception.
* A terrain interval is 2.5 m horizontally, but its rise can be tens of metres.
  Slicing every triangle on absolute elevation contours made arbitrarily thin
  triangles. Now each movable edge chooses equal intervals from its rise. Endpoints
  alone determine all knots, and pinned edges keep only their original endpoints.
  The most divided edge runs against the other two. Start and end with real
  corners and merge the two chains in order. Never consume a run of collinear
  knots to make a triangle. Before displacement that would cover zero area.
  After displacement it could face backwards and cut through its neighbour.
  [CPU version](../../engine/contact.cliff.mesh.hpp) and
  [compute version](../../shaders/strips.comp) use the same partition.
* For each strip the GPU selects one of six dyadic meshes. The default 8 pixel
  parameter controls a distance estimate. An edge computes its own level
  from its two endpoints and identifies the parent edge by barycentric parity.
  This adapts the shared-edge rule in [adaptive tessellation](https://developer.nvidia.com/gpugems/gpugems2/part-i-geometric-complexity/chapter-7-adaptive-tessellation-subdivision-surfaces)
  to indexed draws. Snap unused indices to a shared vertex before rasterisation.
  New points leave the parent chord gradually. On overflow of either 262,144
  records or the four million triangle budget, the whole draw reverts to regular
  ground. The cap bounds cost but can disagree with collision under overload.
  No such fallback occurred at the ten test stations.

## Accuracy at the same camera rays

```sh
make -f Makefile -f research/outcrop/lab.mk build/outcrop-scan build/contact-cliff
build/contact-cliff
EF3_OUTCROP=8 SCAN_SAMPLES=25 build/outcrop-scan /tmp/adaptive.d32
EF3_OUTCROP=8 python3 research/outcrop/oracle.py build/outcrop-scan /tmp/fine.d32
python3 research/outcrop/shape.py /tmp/fine.d32 /tmp/adaptive.d32
python3 research/outcrop/inclination.py /tmp/adaptive.d32
```

The oracle builds only private shaders and raises its triangle cap to allow
16 subdivisions of every active edge with no morphing. It checks every station
for a fallback. It samples the same model at higher resolution. It does not
test agreement with physical rock. Use one ray per 4 × 4 pixels, with a central
difference normal, on reference surfaces whose neighbours are within five
pixel widths along the ray. Project the discrepancy onto each reference plane.
For normal angles also require the test surface to pass the continuity check
and the depth change to be under 0.5 m. This retains 99.96% of the valid rays.
Here both candidate scans use the new equal-interval oracle, so the reference
partition favours the new variant.

| 10 stations at 280 m | Absolute elevation cuts | Equal edge intervals |
|---|---:|---:|
| Mean strip triangles per view | 494,535 | 424,427 |
| Distance to reference plane in mm, p50 / p95 / p99 | 11.17 / 58.63 / 93.99 | 10.68 / 56.17 / 89.97 |
| Angular difference in degrees, p50 / p95 | 5.68 / 18.43 | 5.55 / 17.94 |
| Empty depth samples of 23,592,960 | 0 | 0 |
| Terrain depth in ms, shared Radeon 780M | 1.582 | 1.619 |

The two runs of each variant are interleaved in opposite orders, 8 warmups
then 25 samples per station, mean of station medians. Fewer triangles alone did
not make this version faster. With the earlier contour partition as the fine
oracle, the p95 plane errors were 58.16 and 56.15 mm respectively.

On the new scan 17.09% of measured faces turned past vertical, 4.44% by
more than 10 degrees. This fraction depends strongly on viewpoint and the
choice of cliff stations. In the [contact suite](../ledge/README.md), Olden's
88 sampled rays up to 12 m away have 2.35 mm median absolute error, 15.81 mm
p95, 41.98 mm maximum. Geiranger's 127 have 1.07 mm median, 6.91 mm p95,
34.97 mm maximum. Contact and render use different tessellation
levels. Do not infer universal clearance guarantees from these tests.
