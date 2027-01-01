# Kerrville structures and lights

The [arrival recording](https://youtu.be/SvJ_o_QdmI0?t=118) shows an
alternating red and white enclosure, a low array in front of the threshold,
two distinct fences and a metalworking yard across the road. Several of the
bright structures had been classified as trees. The PAPI units nearest
the pavement were also showing the wrong colour.

## What constrains the reconstruction

* Use [3DEP tile 905150](https://rockyweb.usgs.gov/vdelivery/Datasets/Staged/Elevation/LPC/Projects/TX_Hurricane_2018_D18_SUPPLEMENTAL_DRRA/TX_Hurricane_B1_2018/LAZ/USGS_LPC_TX_Hurricane_2018_D18_SUPPLEMENTAL_DRRA_14RMU905150.laz)
  for individual above-ground returns. Compare footprint edges against the
  [2024 NAIP tile](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip/items/tx_m_2909908_nw_14_060_20240820)
  and [2022 NAIP](https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer)
  scene `m_2909908_nw_14_060_20220606`. The two orthophotos resolve 60 cm
  on the ground. All positions below use metres, x right of runway 12 and
  y along the centreline from its threshold. Heights use local terrain.
  Only geometric measurements and material estimates enter the game.
* The [published runway data](https://www.airnav.com/airport/KERV) give a
  four-unit PAPI on the left at 3°. The housings were about 120 m too
  close to the threshold. Four returns near y = 435.1 m and the four pads
  agree on a row starting at x = −30.4 m with 9.144 m spacing. The lenses
  share one level plane. From the runway out, the cutoff elevations are
  3°30′, 3°10′, 2°50′ and 2°30′. Compute the angle in the plane normal
  to the bar. The [FAA installation guidance](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-30J.pdf)
  and [lamp manual, p. 13](https://flightlight.com/app/uploads/2025/02/PAPI-Instruction-Manual-ZA737-757-Style-A-RevC.pdf#page=13)
  constrain orientation. A free camera at 3° sees two white units on
  the left, then two red. Individual runway edge lights remain estimates.
* An oriented rectangle over the shelter roof gives 5.63 × 4.29 m centred
  on (62.30, −111.45), rotated −4.88°. The survey resolves eight groups
  near y = −97.7 m on a 1.965 m pitch. Compare the
  [localizer siting diagrams](https://www.faa.gov/documentLibrary/media/Order/FINAL_SIGNED_Order_6750_16E_ILS_Siting_Criteria_06-09-2014_for_Web_posting%5B1%5D.pdf#page=26),
  [an exposed array](https://commons.wikimedia.org/wiki/File:Localizer_M39.jpg)
  and [wind cone construction](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5345-27F-Wind-Cone.pdf).
  Supports, vents and covers are approximate. The cone has a fixed
  partially inflated shape. It does not measure live wind.
* The approach fence is 2.43 m high. A second, curved line was missing
  along the highway. Eleven graded spans fit 173 of 179 returns within
  0.75 m laterally, with 0.26 m p95 error over those inliers. Its 2.82 m
  posts are consistent with a woven section and three strands on top.
  For each diagonal, the apparent width on the fence plane is the wire
  diameter times `sqrt(1 + (dot(view, transverse) / dot(view, normal))²)`.
  Integrate the periodic coverage across the pixel before combining the
  two strands, rails and posts. The [FAA fence drawing](https://www.faa.gov/sites/faa.gov/files/airports/engineering/construction_standards/Detail-F-164-1-Typical-Wildlife-Exclusion-Fence-Details-Model.pdf)
  and examples of [2 inch](https://flysanantonio.com/wp-content/uploads/2023/08/SAT-Design-Standards.pdf#page=76)
  and [1 inch mesh](https://www.panynj.gov/content/dam/port-authority/business-opportunities/tcap/external-tcap-road-map/new-documents/Airport%20Security%20Guidelines%20Manual_Ver%201_June%202024.pdf#page=53)
  give plausible dimensions. The roadside line uses the wider opening.
  The gauges at KERV are uncertain.
* [Zhu et al.](https://arxiv.org/abs/2611.03143) separate façade layout
  from local construction. Here measured roof orientation, eave height
  and available frontage determine repeated bay openings. Jambs and
  recessed shutters have real depth. The material integrates sheet ribs,
  panel joints and mullions. [Dugosh](https://www.dugosh.com/) provides
  local hangar examples. The specific doors and windows are inferred.
* At (243.65, 197.41), 1,012 high and 542 lower laser samples support two
  levels with roof gradients close to 0.044. A single fitted block had
  lost the lower eave. The fabrication hall at (364.72, 836.75) appears
  in both orthophotos after the 2018 survey. A shadow ratio to the adjacent
  building gives its approximate 4.05 m eave. The two corrections retain
  the existing asset format. Rebuild with [the site pipeline](canopy.md#reproduction).
  Check for a single workshop within one grid cell of the original centre.
  Withholding one in seven pulses displaced the fitted centre by 0.64 m.
* [State records](https://www.tdlr.texas.gov/TABS/Projects/EABPRJB2811756)
  identify the yard. Compare [the manufacturer's photographs](https://foxtankcompany.com/product/oil-water-storage-tanks/)
  and [API 12F dimensions, table 2.1](https://eballotprodstorage.blob.core.windows.net/eballotscontainer/API%2012F%20Phase%204%20Project%20Report%202021-04-13.pdf#page=48).
  Seven round roofs have laser heights near 7.40 or 4.95 m. Foreground
  stock moves between surveys. The current model uses positions from
  relative motion in the flight, standard vessel sizes and two banks of
  tanks. A signed offset along each shell chord divided by the apothem
  rotates its shading normal continuously. The shell keeps its
  face normal for shadow visibility. [Jain et al.](https://arxiv.org/abs/2609.23915)
  distinguish pole clusters from evidence for overhead spans. Fourteen
  crossarms have support in the scan. Interconnecting wires are unresolved.
* At the [commercial entrance on the highway](https://www.glo.texas.gov/sites/default/files/documents/asset-enhancement/2019-real-property-evaluation-report--part-ii--txdot-archived.pdf#page=32),
  32 pier clusters trace an angled corner. Most are 7.6 m apart. Between
  them the only elevated samples in two strips of 277 and 288 returns
  belong to crossarms. Leave the spaces open. The pale vertical reflection
  near the bend persists as traffic passes. Relative parallax to the
  adjacent trees at (209.81, 404.81) and (215.50, 397.50) places it on
  grass at (204.72, 395.75). Seven relative offsets in four short groups
  of frames give a median residual of 1.04 px. The limestone finish and
  the object type are estimates. A [TxDOT cabinet drawing](https://ftp.dot.state.tx.us/pub/txdot-info/cmd/cserve/standard/traffic/its%2821%29-15.pdf#page=1)
  supplies plausible construction details.
* To avoid a tree crown and a metal tank at the same place, the
  offline equipment check requires agreement in plan, height and radius.
  It removed 20 false crowns. The separate footprint check removed 20
  more around the workshop and hall, preserving the other 134,330 caps
  byte for byte in this pass. The nearest corrected roof had 1.38 m of
  clearance from a retained crown envelope. The closest building wall
  anywhere on the site remained 2.82 m from a modelled road.

## What changed in motion

The comparison uses the 930-frame native interval starting at 118 s,
1920 × 1080 at 30 Hz. Frame zero is the first frame of the interval.
Inspect the recording and the previous approach side by side, then run
the approach through the game camera with its history intact. Start each
test up to 18 frames early and read the resolved pixels before encoding.
Project the same surveyed region into both images. Score the mean absolute
error in 8-bit RGB and the error in the change in Rec. 709 luma between
successive selected crops. The latter includes any gaps in selection.
Lower values indicate a closer local match. These comparisons isolate
individual changes on the `54a3abc` scene, so their gains do not add.

| Region | Frames | Crops | RGB before → after | ΔY before → after |
| --- | --- | ---: | ---: | ---: |
| PAPI at measured station | 351–515 | 165 | 7.833 → 7.824 | 2.331 → 2.321 |
| Approach fence, round wire | 60–178 | 119 | 13.391 → 10.345 | 5.576 → 4.584 |
| Highway fence, absent to 2 inch mesh | 512–670 | 159 | 9.645 → 5.978 | 2.403 → 2.236 |
| Highway fence, galvanized finish and rail size | 270–539 | 270 | 9.626 → 8.973 | 2.032 → 1.961 |
| Same finish farther along | 502–681 | 180 | 7.953 → 7.121 | 2.275 → 2.170 |
| Tank group | 502–681 | 137 | 13.635 → 13.250 | 3.800 → 4.106 |
| Foreground yard poles | 502–681 | 163 | 16.523 → 11.360 | 3.503 → 3.071 |
| Workshop, roof and openings | 75–200 | 126 | 23.500 → 22.433 | 4.580 → 4.438 |
| Shelter | 60–189 | 126 | 19.389 → 17.466 | 6.253 → 6.172 |
| Adjacent pole | 60–189 | 111 | 18.041 → 16.377 | 3.862 → 3.724 |
| Array | 60–189 | 117 | 7.986 → 8.077 | 4.738 → 4.714 |
| Entrance along the road | 270–450 | 181 | 11.819 → 11.684 | 1.894 → 1.958 |

* The first three comparisons retain the original sun. The remaining
  comparisons use the same normalized (−0.34, 0.90, 0.39) direction on
  both sides. Fence samples cover 0 to 2.4 m above grade, x = 21 to
  46 m for the approach and y = 660 to 870 m for the first highway
  comparison. Substituting 1 inch mesh on the highway scored 7.491.
  The finish tests sample the visible parts of y = 150 to 740 m and
  600 to 930 m on the right, resampled to 255 × 27 before selecting
  heights. A wider approach strip from −1.5 to 4 m scored 12.394 → 11.013.
* Use the projected image scale to set crop size. The tank group at
  (236, 762, 4 above grade) covers 35.6 × 12.2 m and the foreground
  poles at (194, 796, 8.5) cover 30 × 11 m, each resized to 148 × 52.
  Exclude the 17 fitting views at 525–675 every 25 frames and 530–650
  every 10. Tank highlights still vary too much. With the earlier sun,
  tank RGB error increased from 13.317 to 13.762. The workshop uses
  38 × 12.6 m resized to 196 × 55. The newer hall improved little
  (13.643 → 13.593). A more distant factory worsened (10.078 → 10.242).
* The last four rows also use the revised `91c16da` track in both runs.
  The equipment comparison restores the earlier stand and omits the
  shelter, array and wind cone for the baseline. Limit the shelter crop
  to the visible approach before frame 186, 8 × 7.6 m plus 2 px on each
  side and 3 px at top and bottom. Omit array crops with median RGB
  over 170 in the reference to limit cowling interference. Ten tighter
  shelter crops with two measured roof corners score 24.575 → 20.328
  at fixed pixel coordinates or 22.226 → 16.592 after matching the
  first corner and horizontal roof width. With the earlier track the
  same fixed crops scored 23.997 → 24.815. Pose error matters here.
* The road crop is 103 × 33 px at (201.63, 468.98, 0.9 above grade).
  At the entrance bend 169 wider crops were nearly unchanged
  (13.070 → 13.092). Tight 23 × 21 px crops at the cabinet worsened
  (10.970 → 11.528). For a separate appearance check, align 54 measured
  highlight centres with the projection corrected by the median rendered
  highlight offset of (−2.04, −0.15) px. Error in those 13 × 15 px
  windows fell from 15.987 to 13.496. Registration is confined to
  analysis. The game places the enclosure on the verge in world space.

The full mesh grew from 47,694 opaque and 2,148 wire vertices to 68,910
and 8,136. On a shared Radeon 780M, frames 60–189 took 0.054/0.060 ms
for props and 0.006/0.011 ms for wire (median/p95) with the revised
track and sun. The initial scene on its original track and sun took
0.040/0.053 and 0.004/0.007 ms. These are pass timestamps and include
clock variation. A native game capture at 5.3 s and off-route views
with indirect multi-draw disabled also passed Vulkan validation.

For example, the following views exercise the PAPI cutoff, lateral bay
depth and entrance geometry in the [probe](lab.mk).

```sh
make -f Makefile -f research/traveler/lab.mk build/traveler-probe
build/traveler-probe /tmp/kerv-lights.png 13 8 1280 0 0 -44.26 100 19.55 0 -3 5.2
build/traveler-probe /tmp/kerv-bays.png 21 8 1280 0 0 -188 792 7 -45 0 29
build/traveler-probe /tmp/kerv-entry.png 10.3 8 1280 0 0 184.8 374 4 41 -4 17
```
