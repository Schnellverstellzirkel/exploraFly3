# Fitting a rigid cabin to a moving eye

The engine needs the shape to survive a change of viewpoint. A point on a
windscreen can project almost perfectly in the survey view at any depth.
Its parallax during a head turn constrains the depth. In the first model
the dashboard moved far too much relative to the engine cover. The near
end of the side window was completely outside the survey frame.

The [subsequent glasses pose refinement](eye_pose.md) adds evidence from
the moving blade and the foot of the windshield to the rigid fit.

## Model

Use the cabin pose estimate from [cabin.py](cabin.py) and separate that
rigid frame from the runway solve. This is a particularly constrained
case of [bundle adjustment for dynamic scenes](https://openaccess.thecvf.com/content/ICCV2025/papers/Chen_Back_on_Track_Bundle_Adjustment_for_Dynamic_Scene_Reconstruction_ICCV_2025_paper.pdf).
[Direct Sparse Odometry](https://arxiv.org/abs/1607.02565) optimizes
inverse depth attached to a reference view. Here the observations include
broad, poorly textured curved surfaces. A normal constraint on the
silhouette can slide tangentially. Corners give both components. The
rotation of the propeller at different scan positions is a separate
problem, as the [rolling shutter literature](https://openaccess.thecvf.com/content/CVPR2023/papers/Liao_Revisiting_Rolling_Shutter_Bundle_Adjustment_Toward_Accurate_and_Fast_Solution_CVPR_2023_paper.pdf)
makes particularly clear for moving objects.

* [lofts.tsv](lofts.tsv) gives approximate bearings in a 1920 × 1080 frame
  and nominal depths. The eye at 131 s defines the survey. Keep a strong
  scale prior on the bow and engine cover. The AA-5 [station drawing,
  section 6-1-1, figure 1](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=50)
  places the firewall at FS 50 and gives the order of magnitude of the
  blade-to-firewall gap. The [side view](https://www.aircraft.com/aircraft/201156777/n1329r-1975-grumman-slash-american-general-aa5-traveler)
  helps disambiguate the deck and the windscreen. The fitted screen seam
  is about 1.13 m behind the rotor plane at its nearest station. This
  is a dimensional cross-check. The exact pilot eye position is unknown.
* [contours.py](contours.py) resamples normal profiles in the original Y
  plane. A signed multiscale derivative gives subpixel edges. Detect the
  second boundary of the side surround relative to the first one. This
  avoids alternating between two nearly parallel stripes. Estimate the
  unseen end from robust offsets in views where it is visible. Two short
  normalized-correlation searches on the visor hardware keep constraints
  above the bow when the compass leaves the view.
* [rigsolve.py](rigsolve.py) jointly fits one shared set of cubic sections
  and six pose corrections per frame. Use a scalar reciprocal-depth
  correction per assembly, a rake term across the bow and small depth
  adjustments for the tie points. A shared section knot can move across
  the edge with a penalty on both first and second differences along
  the section. The 3D interpolation basis matches the engine loft.
* Robust reweighting downweights occlusions. Temporal acceleration couples
  cameras two frames apart. Eliminate all 5,580 pose variables with a
  half-bandwidth of 12, then solve the small Schur complement for shape.
  Only the correction is regularized in time, retaining measured motion.
  The final exports contain motion and rigid control vertices. The
  side-pane basis comes from the same spatial fit.

## Side-window return

The inside surface of the retaining strip and the outside edge of the
glass are separated in depth. Making them share one depth displaced the
sill during the leftward turn. [aperture.py](aperture.py) samples each
along its own projected normals, using different contrast tests for
rubber against glass and moulding against vinyl. Fit four reciprocal-depth
modes common to both edges and allow an offset and taper between them.
A stiffer prior on the latter two terms prevents collapse of the strip.
The original observations for the bow and the two fasteners remain live.

Use `--check` to leave out every fifth frame from this refinement.
In that test the median and 90th percentile across 12,850 glass edge
observations were 1.84 and 7.05 px. The 6,485 moulding observations gave
2.20 and 6.56 px. This checks the incremental solve. The initial solution
and the other components still use these frames.

## Reproduce

Run the [tracking steps](README.md#camera-motion-within-the-cabin) first.
Use the same Python environment with SciPy, NumPy and OpenCV.

```sh
python3 research/traveler/fit_rig.py .cache/traveler /tmp/rig \
    --check .cache/rhythm/meta/track-118.csv
```

The check file is optional. The staging outputs correspond to
`engine/traveler_sections.inc`, `shaders/traveler_pane.inc` and
`assets/kerrville.track`. The latter preserves the world and rotor
channels from the checkout. The script checks signed winding and
minimum ribbon width, and samples the cover for blade clearance.

| Third fastener, 524 sightings | median | p90 | p99 |
| --- | ---: | ---: | ---: |
| Nominal cabin | 1.41 px | 2.37 px | 4.38 px |
| Joint sections and camera | 0.49 px | 0.96 px | 2.17 px |
| Including scan time in the measurement | 0.49 px | 0.97 px | 2.17 px |
| Fitting the glass and return separately | 0.50 px | 0.92 px | 2.22 px |
| Adding the latch depth prior | 0.52 px | 0.94 px | 2.24 px |

The third fastener is excluded from pose and shape estimation. The
check fits its location on every 26th sighting, then measures reprojection
on the others. We used the result to compare models, so it is a
validation measure on this landing. The side-window edge has much larger
residuals (median 1.00 px, p90 4.55 px with all frames). These are errors against the
detector, including its outliers. Neither measure establishes metric
accuracy in the hidden parts of the cabin or whole-frame image parity.

## Interpolating a manufactured sheet

The seal, the window return and the upholstery do not have corresponding
knots. Connecting two of them with equal-parameter rulings twisted the
sheet near the third, and left part of the header in front of one of
the fixings. [header.py](header.py) samples the actual curved seams at
the subdivisions used by the renderer. The joining intervals are hidden.
Their depths and the upholstery depths away from the contact points
are estimates.

[Stein, Jacobson, Wardetzky and Grinspun](https://www.cs.toronto.edu/~jacobson/images/a-smoothness-energy-without-boundary-distortion-for-curved-surfaces-acm-tog-compressed-stein-et-al-2020.pdf)
describe boundary artefacts and the role of the Hessian in smooth
interpolation. Here there is a useful simplification. In the bearing
chart of the reference eye, reciprocal depth of *any* plane is affine.
[sheet.py](sheet.py) penalizes the jump in the transverse derivative of
this scalar between two incident faces, weighted by edge length divided
by mean height. A synthetic tilted plane over the complete chart gave
less than 3e-13 m maximum depth error in double precision.

A projected Delaunay tessellation keeps one ring of samples on each
seat. Split or missing boundary edges cause rejection. The single
viewpoint chart cannot represent an undercut. Check the viewing side of
every face from all 930 camera positions. The minimum signed distance is
0.135 m here. The pack carries model-space positions, normals, physical
seam distance and a cross-panel coordinate. No solve occurs during play.

The [AA-5 series maintenance manual, windshield assembly](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf)
illustrates the use of washers and nuts on this aircraft family. The
fastener dimensions and finish here are estimates from the footage.
An observation of a bolt constrains its exposed end. Intersect the ray
through the washer with a sphere about the end, choosing the far
solution. The perpendicular contact disk then constrains the fit over
a finite area. This avoids forming a cone of triangles about each bolt.

Run this after the rig fit with zstd available.

```sh
python3 research/traveler/header.py /tmp/rig
```

The staged outputs are `traveler_pad.inc` and `kerrville.shell.zst`.

## Latch clearance

The high view at 146.5 seconds reveals the centre strip, lever, catch
and lamp housing. The [AA-5 series parts diagram, 52-1-1 figure
202](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=620)
shows the relative order of the latch assembly. This is a closed-pose
exterior reconstruction. The internal mechanism and exact submodel
are unknown.

The tracking corners provide extra depth priors along the starboard
extension of the bow. At the left corner of the rail, 767 observations
led to a depth estimate of 549 mm. Two edges of the lower housing gave
584 mm and 588 mm with 660 and 357 observations. The previous nominal
depth at the corresponding flange stations was only 518 to 536 mm. This
made the clasp and the trim intersect. The revised estimates in
`lofts.tsv` give the assembly space. The seal median improved from
0.82 to 0.72 px, with a small increase in the fastener residual above.

[Blender's bevel shader](https://docs.blender.org/manual/en/4.5/render/shader_nodes/input/bevel.html)
shows the role of rounding in highlights. For a small number of parts
silhouetted against the sky, generating the edges once costs little and
makes the same outline available for depth and lighting. `engine/fillet.hpp`
samples the sum of an oriented core and a ball. Six parameter patches
evaluate identical corner positions across each seam. One subdivision
per patch border costs 108 triangles per closed solid. In
`build/survey-header` all 1,296 edges pair and no handle triangle crosses
the roof, gasket or surround.

## Keeping shared vertices

A general-purpose [vertex remap](https://github.com/zeux/meshoptimizer#optimization-pipeline)
compares all the attributes of a vertex. The parametric builder already
knows exactly which evaluations are shared. Sample each lattice once,
keep the existing header indices, and share the diagonal on each quad.
Preserve separate normals at hard edges. Check each range before
narrowing to 16 bits. Upload the vertices and indices together.

The staged data went from 44,958 × 48 = 2,157,984 bytes to
12,563 × 48 + 44,958 × 2 = 692,940 bytes. Expanding the indices produced
the original vertex bytes in order. All 15 native 1080p RADV captures,
including the high view at 146.5 s, were byte identical. Building the
mesh 100 times on one Ryzen 7840HS logical CPU including decompression
took about 1.0 ms each, previously 3.7 ms. Excluding the cold start in
six alternating 930-frame runs, the cabin pass on the laptop RTX 4060
took 0.137–0.138 ms at 1080p with indexing and 0.140 ms without.

## Optical surface

[Verbiest et al.](https://www.ecva.net/papers/eccv_2020/papers_ECCV/html/6100_ECCV_2020_paper.php)
show why treating curved glazing as an ideal camera can bias calibration.
The [AA-5 series manual](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=654)
identifies the material as Plexiglas. The inner and outer faces and the
thickness of this particular windshield have not been independently measured.
We fit one effective optical surface to the two observed rims. The nominal
view is exactly at the origin and positive Y points forward.

A fifth-degree polynomial in bearing coordinates can fit the boundary
within a couple of millimetres and still curl inwards between the edges.
Use the shape constraint itself. [Input-convex models](https://arxiv.org/abs/1609.07152)
preserve convexity with non-negative weights. [Martinet's 2026 preprint](https://arxiv.org/abs/2605.03520)
identifies the additional positive homogeneity needed to represent a gauge.
For our open patch, a plane plus a non-negative sum of elliptic norms
gives both properties. On the rays through the pane,

    G(p) = plane · p + Σ weightᵢ hypot(axisᵢ · p, radius p.y)
    G(p) = 1 on the sheet
    F(s) = G((s.x, 1, s.y)) = 1 / depth

The fixed dictionary turns fitting into a single non-negative least-squares
problem. Only 18 of 1,728 terms survive. Angular bending energy damps
rapid curvature changes between anchors. The gradient of G is the tangent
plane with unit offset. An independent integrable material chart uses
two cubics, each with a single directional cubic term. Its surface
Jacobian has median stretch error 2.12%, 90th percentile 6.07%, worst
23.9% near a shoulder, sampled on 5,202 rays. It keeps both the location
and the direction of wear attached to the part.

Run `python3 research/traveler/windscreen.py CACHE` after the rigid solve.
Copy `CACHE/traveler_wind.inc` to `shaders/`. The fitted Y depths on 192
rim stations differ from the reconstructed arcs by 1.10 mm at the median,
3.30 mm at p90 and 8.24 mm at worst. Four interleaved fits from pins alone
withhold each of 33 non-endpoint depths once. Their errors are 1.74, 7.07
and 29.69 mm respectively. Bearings remain available for placing the
dictionary. These test consistency with the reconstruction. A bright line
in the real video near (1579,590) at 131 s showed very different apparent
parallax in different sections of the approach. It is excluded as a
surface constraint. Its cause is still undetermined.

### Testing the runtime approximation

Store the components of each supporting plane with the inverse depth
at its own bearing. Given a translated eye, start 78 cm along a
normalized ray. Intersect the sampled plane and repeat at the predicted
point. On this second lookup, call the bilinear interpolation weights
`w_i`. The two inverse depth estimates are

    A = Σ w_i F(s_i)
    B = Σ w_i [ F(s_i) + ∇F(s_i) · (s - s_i) ]

The linear error vanishes because the weights reproduce the bearing.
For a quadratic, the two second-order errors are equal and opposite,
so add (A-B)/2 to the interpolated plane's Y coefficient. This costs
one extra channel, a dot product and a multiply-add. The table occupies
25,600 bytes at 80 × 40, using the existing filterable RGBA16 SNORM
device requirement. Neither iterative ray marching nor a depth texture
of the view is involved.

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-windscreen
tools/validate build/survey-windscreen
```

The check aims 2,048 rays from each of the 930 solved eye positions at
locations on the full double-precision surface. On the laptop RTX 4060
the 99th percentile intersection error falls from 844 µm with interpolated
planes alone to 78 µm. On the 780M it falls from 844 µm to 54 µm.
The largest observed normal error on either GPU is 4.74 mrad or less.
These are numerical errors relative to the fit, independent of its
accuracy against the real windshield.

The cabin raster now identifies exterior aircraft skin in the intermediate
coverage channel. Resolve it through the same glass as the landscape and
retain signed depth for body-space reprojection. The physical propeller
casts a shadow on the cowling but does not pass in front of it. In 14
1080p RADV stills, the native RGB channel MAE on cowling pixels (8 px
sampling interval) fell from 14.6 to 12.8. The eight check views went
from 11.215 to 11.033 over the whole view. On the RTX 4060, the median
airport pass across three 930-frame runs increased from 0.344 to 0.366
ms at 1080p. The end-to-end medians were 643.7 and 640.2 FPS.

## Parallax of paired profiles

The coarse pose and scalar rake tracked the fasteners well, but the
bottom of the windscreen moved sideways relative to its retaining strip.
In the first head turn the error at the lower end could exceed 20 pixels.
Measuring the edge on both sides showed related errors in the same
direction. Treating the seam as one flat strip would also give it the
wrong apparent width as the pilot moved.

[Curve-Aware Gaussian Splatting](https://openaccess.thecvf.com/content/ICCV2025/papers/Gao_Curve-Aware_Gaussian_Splatting_for_3D_Parametric_Curve_Reconstruction_ICCV_2025_paper.pdf)
optimizes a 3D curve directly against image evidence.
[CGGT](https://arxiv.org/abs/2609.14521) uses evidence from several views
to infer editable parametric curves. Our application already knows which
curves meet, and how the engine joins their knots. That makes a much
smaller inverse problem possible.

* [paired.py](paired.py) remeasures both silhouettes on the original Y
  plane after the aperture solve. Allow ±44 pixels of travel and use
  opposite signed derivatives of a Gaussian. The cable clamp and latch
  can hide the edge. Reduce confidence toward the hardware.
* On the physical length of the extruded section, construct two
  Matérn-3/2 covariance matrices. For distance d and correlation length l
  each element is (1 + t) exp(−t), with t = √3 d / l. The common bend
  has length 185 mm. The differential bend has length 125 mm and 12%
  of the amplitude. Retain the significant eigenmodes and give them
  independent penalties in the same bundle adjustment. One displacement
  moves both sides in reciprocal depth. The other moves them oppositely.
  Keep a separate transverse correction on each spline.
* Compute the derivative with respect to the individual depths once.
  A matrix multiply then supplies derivatives for all shared modes.
  Checking 3,400 samples on each of six curves with central differences,
  the largest absolute discrepancy was below 0.00000005.
* Preserve information from the point tracks and the other silhouettes.
  With excessive weight on one long edge the camera can rotate and
  translate together to improve it while displacing the propeller at
  the other end of the nose. One such fit raised p99 on the separate
  [blade study](rotor.md) from 8.21 to 8.69 pixels. Rebalancing the
  point and curve evidence gave 8.12. The visible sample sets vary
  slightly with the fitted pose.

Run the same rig commands above. The optional check withholds 24 consecutive
frames out of every 90 from both new refinements. The coarse calibration
and remaining landmarks are shared. Errors in pixels along the edge normal
are relative to the original measurement rays.

| Excluded refinements | Count | Mean before → after | Median | p90 | p99 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Clear edge | 22,272 | 1.48 → 1.34 | 0.77 → 0.69 | 3.04 → 3.39 | 13.28 → 8.88 |
| Retaining edge | 20,178 | 2.07 → 1.38 | 0.83 → 0.76 | 5.82 → 3.21 | 17.12 → 9.51 |
| Clear edge, port end | 7,769 | 2.60 → 2.48 | 1.01 → 1.87 | 7.80 → 5.18 | 17.54 → 11.32 |
| Retaining edge, port end | 6,977 | 4.53 → 2.55 | 2.64 → 1.74 | 11.42 → 5.68 | 21.23 → 12.26 |

This improves the large misses more than the small ones. The independent
fastener check now gives 0.48 / 0.91 / 2.11 pixels. On the curved glass
the median withheld depth residual changed from 1.74 to 1.94 mm. These
are consistency measurements within one flight. Absolute depth is weakly
constrained. The regenerated shell has 2,388 faces and 223 exact joints.
The test walks the oriented boundary and checks the Euler characteristic
so that changing the spacing of hidden edges is safe.
