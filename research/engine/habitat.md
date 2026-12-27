# Settlement morphology

[Émilien et al.](https://perso.liris.cnrs.fr/egalin/Articles/2012-villages.pdf) combine accessibility, local resources and social preference when growing a village. The [Agatunet museum](https://agatunet.no/en/some-history/) documents a western Norwegian cluster of farms. [Oldedalen from Hoven](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg) is a useful check on how much open land, tree cover and working space lies between roofs. These are references for relationships. The generated settlements are fictional.

The road survey provides access and junctions. We score local connectivity in metres, scatter candidate parcels once in world coordinates, project their entrances onto nearby segments and filter by water, grade, canopy, slope and proximity. Local density determines frontage pressure. Within each accepted plot the entrance faces access, the ridge partly follows the contour and outbuildings share a yard. The service gable can face across the court or towards the drive. A failed siting leaves space. All of this runs at load time. Neither the camera nor individual draw calls participate.

## Measuring the difference

Use `make -f Makefile -f research/engine/lab.mk build/habitat`, then `build/habitat /tmp/olden` and `python3 research/engine/neighbours.py /tmp/olden`. The lab writes the actual renderer’s placements and fixed-exposure first frames from eight stationary views. The survey is the fixed prefix of the list. The report compares neighbours within each group. Parallel and transverse mean within 15° of the nearest neighbour's longitudinal axis or its perpendicular.

| Olden sample | Roofs | Median nearest | Median neighbours within 100 m | Parallel | Transverse | 8.25 × 5.75 m |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Inferred survey | 120 | 24.0 m | 4 | 40.8% | 29.2% | 0.8% |
| Generated before, 4b01fe9 | 992 | 18.3 m | 6 | 63.1% | 19.0% | 31.7% |
| Generated with parcels | 561 | 23.3 m | 3 | 39.6% | 35.5% | 0.4% |

In the 900 × 700 m valley around the test flight the median count within 100 m changes from 15 to 4. The 120 surveyed roofs are unchanged. Identical dimensions now occur by chance at quarter-metre quantisation. Matching these statistics does not validate a parcel's surroundings or reconstruct the actual houses. Inspect the oblique and roadside frames as well. The denser survey and sparse outlying sites differ in land use.

Terrain adapted from [© Kartverket](https://www.kartverket.no/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [data sources](../../assets/SOURCES.md).

## Entrances and woodland

[Galin et al.](https://perso.liris.cnrs.fr/egalin/Articles/2011-network.pdf) model the influence of terrain and hierarchy on connections. [Research on small-town planning](https://www.sciencedirect.com/science/article/pii/S1524070323000012) describes how land-use constraints influence growth. For this engine the public network already exists. The unsolved problem is the last few metres to the actual steps and service doors.

Each doorway proposes up to 16 local connections, to either a segment projection or an existing private branch. The link price combines construction length, turns, grade, road access, clearance of regrowth and distance along the door normal. Chord length and junction cost bound solutions before expensive terrain and occlusion queries. The network grows out from roads. An accepted branch always has a parent route. A second search permits foot access where vehicle access fails. It has the same constraints on protected trees, wet ground and occupied structures. This is a bounded local solver. It can miss safe connections requiring a long detour.

The linked ground uses a union of metric capsules. The page directory already used for roof clearance has two unused bits per half extent. One now selects the capsule distance. The renderer, roadside props and streaming trees share this geometry. The crown worker reads an immutable directory once per 128 m page. Outside settlements it skips the distance work. Measured trees stay in place. Treating every partly wooded 10 m cell as a solid obstacle would reject valid entrances.

On Olden the planner found 566 vehicle links and 15 additional walking links for 616 candidate entrances, with 150 shared connections. It left 35 unresolved. The renderer lab reports counts at load. Surveyed roofs, landings and service doors are included, as are generated buildings. This is an engine coverage measure, not a reconstruction of actual driveway locations.

## Land management

[Sub-parcel observations](https://www.mdpi.com/2072-4292/15/1/181) and [Fields of the Planet](https://arxiv.org/abs/2607.04449) motivate treating an agricultural map unit and the grass at a particular stage of growth separately. In the 900 × 700 m test area only two large [N50](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac) cultivated polygons intersect the rectangle. Both extend beyond it. We keep the [measured reflectance estimates](../plots/README.md) where present. Elsewhere we use the survey as a plausibility check on the material family, with added variation to represent fresh growth, mature grass and cut hay. Field colours, cutting and boundaries are inferred. There is no satellite-colour drape.

Each household can tend ground on several sides. Seed a home plot and trace toward candidate centres with costs for slope, canopy, water crossings and intervening unsuitable land. For each usable area the longitudinal axis follows a blend of local contour and the nearby holding’s main axis. The GPU compares normalized longitudinal and transverse distance, retaining the best two candidates for the bisector. A bounded outer distance and a 12 m halo keep that competition continuous at 32 m bin boundaries. The field filter has finite support. Its output uses the same premultiplied linear units as measured plots. The glass, water reflection, mirror and main view receive the same ground model. A buried rock layer can be skipped entirely when the grass already covers it and the survey reports no snow.

The Olden run generated 719 field nuclei. Its one storage buffer for buildings, clearances, drives and plots was 705,376 bytes. In a six-view 1440 × 960 comparison the buried-material optimization changed two pixels by one code level each. Keep this check separate from changing the appearance of the fields themselves.

## Tree placement and streaming

[Boundary and cluster planting](https://cs.purdue.edu/homes/bbenes/papers/Niese22ToG.pdf#page=10) provides a useful alternative to scattering individual stems. The field generator uses the same directional score on the CPU and GPU. A radial search toward a parcel margin locates the change of ownership, including competition from adjacent plots. Seed only parts of those margins with mixed-age groups. Near the dwelling the generator also considers shade and widely spaced orchard rows on gentle rear slopes. Roots are snapped to the crown grid before acceptance. Reject wet ground, roads, driveways, buildings, existing wooded cells and the measured canopy swath.

The CPU page stream merges these records after native trees. The GPU gets the same packed crown format, terrain correction, shadow and LOD system. The distant surface receives each crown's area distributed over survey sample centres with overlapping areas attenuated exponentially. This change is restricted to the upload. Feeding the adjusted map into procedural generation would generate extra trees.

The lab checks the full list of placements against the packed ground directory. For Geiranger use `build/habitat /tmp/strand fjord`. Olden had 3,761 new crowns and a minimum margin of 0.736 m from a crown edge to built ground. Geiranger had 3,769 at 0.755 m minimum. These are geometric envelope tests. Animation can move branches beyond the nominal extent.

The 1440p cockpit crossing on route 7 measured 179.0 and 176.9 FPS with all three stages, versus 178.5 and 178.1 at 4b01fe9. Each run used 480 timed frames after warmup on an RTX 4060 Laptop GPU. These are headless driver timings on this laptop. The differences are within run variation. They say little about the cost of a cold launch or another route.

## Surfaces in motion

[Flow and Changes in Appearance](https://graphics.stanford.edu/papers/flow/) demonstrates the relationship between water paths and surface wear. The [urban material library](https://centaur.reading.ac.uk/36997/1/IJPRS_Kotthaus_2014_albedo_emissivity.pdf#page=20) gives context for variability within a roof family. The coefficients here are estimates. Sheets have independent oxidation, slight bow, seams, fastener rows and downhill runoff. The analytic corrugation distribution still takes over from resolved relief at a distance. Gravity and joints also organize staining on painted cladding. Trees and the aircraft intercept the direct beam independently of the sky.

Run `build/habitat /tmp/olden flyby` to capture a fixed-illumination pass at 32 m/s. Use `python3 research/engine/flyby.py /tmp/olden/roofs.tsv /tmp/olden/flyby.mp4` with NumPy and OpenCV. This follows 4,480 points on two roof slopes and discards points outside the frame or at grazing angles. The second difference in decoded luma includes the codec, motion sampling, occlusions and real changes in reflectance. It is an indicator of rapid fluctuations, not a pure aliasing measure.

Over 833,064 valid triples the 95th percentile of the absolute second difference went from 5.37 to 5.22 code levels. The 99th went from 10.25 to 10.04. Median roof brightness changed from 142 to 176. This measures a single building and view path. Other sun angles can still produce strong glints.
