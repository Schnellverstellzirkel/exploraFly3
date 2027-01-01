# Land use and settlements in Stryn and Stranda

The two Norwegian islands use location and broad use from the public
[Matrikkelen building point register](https://kartkatalog.geonorge.no/metadata/uuid/24d7e9d1-87f6-45a0-b38e-3447f8d7f9a1),
[N50 Kartdata](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac)
land parcels and [Høydedata](https://kartkatalog.geonorge.no/no/metadata/91bd03b1-54b5-4393-9fd0-3c927b4bb608)
surface and bare-earth heights. © Kartverket via Geonorge,
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), accessed
2027-01-01. ExploraFly3 classifies and rasterizes areas, infers simplified
buildings and quantizes both in local coordinates. Coverage is partial.
Architecture, materials, access and landscaping are interpretations for
flight. Unsuitable for navigation, site planning or property information.
No endorsement is implied. Keep these credits with derivatives.

## Reproduce the input

From the repository root with curl, zstd, C++20 and Python 3.10+ with
NumPy, tifffile and Deflate support, use a cache with 330 MB free.

```sh
lab=research/villages/holdings
make -f Makefile -f "$lab/lab.mk" build/holdings-fit
python3 "$lab/fetch.py"
python3 "$lab/survey.py"
python3 "$lab/pack.py"
cmp .cache/zoning/holdings.efz assets/holdings.efz
python3 "$lab/survey.py" --fold 0
```

The fetcher requests only missing files, sequentially. The two municipal
N50 and MatrikkelenBygning2026 SOSI archive pairs have SHA-256 checks in
`fetch.py`. Each `windows.txt` line specifies west, south, east and north
in EPSG 25832 metres and the respective DTM and DOM SHA-256 checks on
north-first, little-endian float32 rows. Validate the registration before
reversing rows. Live feeds can change. If an input changes, use the matching
cache snapshot to reproduce the original. For a deliberate revision inspect
any archive changes, rerun `survey.py --capture "$lab/windows.txt"`, compare
the new manifest in `.cache/zoning/` and check fits before replacing it.
The shipped file is 365,117 bytes with SHA-256
`e053f847a1f4475a8da396e338e1a368d5d0869a48627bd0a588f84aa2e49fe8`.

## What is measured

The municipal extracts contain 14,727 distinct eligible position and use
tuples. Only [TB, MB and FA statuses](https://register.geonorge.no/sosi-kodelister/fkb/bygning/5.0/bygningsstatus)
and [building families](https://www.ssb.no/a/metadata/codelist/datadok/2086734/no)
representable by small gables are candidates. A representative point can
be offset from the roof. It gives neither a footprint nor an assurance that
the structure still exists. We discard every identifier, address and other
attribute. We keep only local coordinates, visual family, a variation seed
and, where supported, a fitted shape.

The fixed 48 pairs of 1 m windows cover 38.90 million samples per layer.
They target concentrations of potentially buildable registered points,
with a margin for solver traces. The search recursively split candidate
bounding boxes at large area savings and prioritized point count divided
by area plus one square kilometre. Only points at least 32 m inside a window
are measured. Overlapping windows admit each point once. The existing
Oldedalen core reconstruction retains priority.

The shared dominant-gable solver fits absolute surface heights. Above-ground
height is a separate support test. Unsupported or conflicting fits are
discarded. Of 3,461 points measured, 2,923 pass before quantization and
gameplay constraints. Of 208,057 interior samples, 191,174 are over 1.4 m
above ground and within 0.65 m of the fitted surface. With one in five
cells withheld from search and selection (fold 0), 37,988 of 41,647 held
interior samples pass the same test and mean absolute height error is
0.245 m. Repeating with folds 0–4 gives 91.12–91.21% agreement and
0.245–0.248 m mean absolute error. Refit for each fold. The accepted
buildings and their interior samples vary between folds. Correlated
interpolated cells cannot measure site recall. Connected roofs, flat
buildings, vegetation and changed sites remain limitations.

The N50 raster uses even-odd intersection of compound rings, including holes,
at 8 m cell centres. Its classes in increasing priority are cultivated land,
built-up area, reserved uses (wetland, cemetery, sports, golf, airfield and
ski terrain), industrial area and mineral extraction. These generalized
cartographic uses are unsuitable for cadastral boundaries.

`holdings.efz` contains one checksummed zstd frame. Its little-endian header
holds `EFZ1` then the span and site counts (uint32 each) for Geiranger and
Olden. Each island has row-sorted disjoint runs (uint16 row, west inclusive,
east exclusive and class), then 16-byte EFB roof records. A zero length
denotes an unmeasured point with all shape fields zero. The two island
windows overlap geographically. A building may therefore appear once on
each island. Municipal coverage ends before some island edges.

## Placing buildings

[Émilien et al.](https://perso.liris.cnrs.fr/egalin/Articles/2012-villages.pdf)
describe how terrain, access and nearby buildings interact in a village.
Recent [semantic and structural layout research](https://arxiv.org/abs/2509.23804)
and [RoBus](https://www.mdpi.com/2073-431X/15/8/488) treat land use and
the road graph together. For these real valleys we can use measured
constraints directly. A road through a gravel pit carries no evidence of
a farm.

1. Accept an eligible measured gable at its fitted position before trying
   other points. A failed measurement excludes the point. Keep the existing
   Oldedalen core and check every additional footprint against the land
   raster, water, mapped roads, surveys and other accepted buildings.
2. Elsewhere, borrow the dimensions of a local example of the same family.
   Keep the registered centre and choose frontage from the nearest lane
   and terrain gradient. A dwelling can reverse its entrance. On constrained
   ground test one other sample if it has less area. Enforce the same
   road, slope, eave, stair and foundation checks. A boathouse may retreat
   up to 3 m from a measured centre or 6 m from an unmeasured one to
   account for the simplified bank.
3. Derive drives, service details, planted trees and field nuclei around
   accepted buildings. Reserve room for entrances. Limit pasture fences
   to mapped cultivated land near occupied sites. Public road delineators
   and stone guards remain independent. Industry and extraction uses
   exclude settlement detail. Specialized industrial structures would
   require separate assets.

## Forest contact

With the original survey tiles, test the actual settlement and crown
generators together, including mapped lakes, registered drives and planted
trees. The small clearance test exercises CPU and GPU distance agreement.

```sh
make -f Makefile -f research/villages/holdings/lab.mk build/holdings-check \
  build/villages build/crowns-pages build/villages-clearance
build/holdings-check
build/villages
build/crowns-pages
tools/validate build/villages-clearance
```

Trees formerly required at least 45% of their radius to stand outside any
structure. To prevent a crown clipping an eave, reserve another 55% at roofs
and entrances. Driveways and low objects permit overhang. The maximum coded
radius is 255/32 m, within the 8 m lookup halo. The independent check
compares circles with the decoded oriented eave rectangles. It allows
4 mm for the quantized clearance lookup. A crown circle is a nominal plan
envelope. It cannot certify every moving needle during wind gusts.

## Validation

At Sandnes the [wide aerial](https://www.norgeibilder.no/?wkid=25832&is3d=false&xmin=385233.3203125&xmax=386026.6796875&ymin=6852603.37890625&ymax=6853211.62109375)
and [yard detail](https://www.norgeibilder.no/?wkid=25832&is3d=false&xmin=385437.66015625&xmax=385834.33984375&ymin=6852638.439453125&ymax=6852942.560546875)
show open ground on both sides of the road. Comparison only. No aerial
pixels enter the game. The white house and red barn in 56196c0, 118a3ce
and 11d003b came from road-based growth, along with another home and a
store. Shoreline placement supplied the red boathouse. The only eligible
register point in the local 400 × 660 m check window, (6200,7580) to
(6600,8240), failed roof support. Within that window five roofs, four
field nuclei and 16 planted trees become zero. The public road retains
21 snow poles. Check at 940 × 553 around (140,237), (278,245) and
(218,446) in the following render.

```sh
make -s -j2 build/look
build/look .cache/zoning/site.png 6834.83131 5677.19712 642.43768 -9.84566 -15.65442 -2.56694 193.1 51.4 5.74508 940 168 9.35 553 assets/olden.efh
```

Instrument the full layout with mapped lakes. Count registered positions
by nearest eligible point before and after the change from 11d003b.
Exclude only the pre-existing 120 core roofs for this distance check.
Distance measures fidelity to the source used for placement. It cannot
establish independent accuracy.

| Island | All roofs | Additional fitted + inferred | Median point distance | Within 15 m | Clearance table |
| --- | ---: | ---: | ---: | ---: | ---: |
| Geiranger | 653 → 1,507 | 912 + 595 | 79.7 → 0.7 m | 32 → 1,507 | 983,912 bytes |
| Olden | 681 → 1,267 | 804 + 343 | 75.5 → 1.1 m | 19 → 1,147 | 759,216 bytes |

The full layout checks 1,775 crown pages near roofs, with 774,973 trees
and 32,017 pairs within 12 m of the eaves. No crown envelope penetrated a
roof by over 4 mm. Minimum root flare margins were 1.018 and 0.989 m.
These counts use the vegetation tiles of 11d003b. CPU layout medians over
six runs with survey data resident, measured up to GPU upload, changed
from 323 to 255 ms for Geiranger and 286 to 204 ms for Olden.

In the [Oldevatnet preview](https://norwayabove.com/clips/98373def-1ca5-4d65-8275-70173f04222a),
follow the 692 × 287 crop from (72,113) at 5–8 s in the 1280 × 720
version. Grouped roofs sit beside a shared curved access lane and leave
most pasture open. The nearby banks also have retaining walls and
terracing beyond what our terrain represents. Compare this arrangement
with a pass over a reconstructed farm, then revisit the gravel yard.
These are different flights, lighting and vegetation seasons.

Capture the middle 960 × 540 of 1920 × 1080 frames. Advance at 24 Hz
for 24 frames after six warm-up frames. Positions use island metres,
angles use degrees, sun azimuth 193.1, elevation 51.4 and exposure 9.35.
On a shared Radeon 780M, compare medians of the Vulkan villages stage
and complete frame. The former includes roadsides and bridge geometry.

| Flight | Start, velocity in m/s | Yaw, pitch, vertical field | Villages ms | Frame ms |
| --- | --- | --- | ---: | ---: |
| Farm | (4770,−2684,103), (31,27,2) | 29, −29, 46 | 0.121 → 0.089 | 8.73 → 9.14 |
| Sandnes | (6178,7780,117), (38,18,2) | 61, −26, 50 | 0.042 → 0.017 | 14.12 → 14.14 |

Over 23 frame pairs, track 400 Shi–Tomasi corners per pair with 23 × 23
pyramidal Lucas–Kanade windows. With a 0.75 px forward–backward threshold,
9,180 and 9,198 of 9,200 tracks passed. Their 95th percentile return errors
were 0.020 and 0.019 px respectively. These tracks favour textured surfaces
and can miss shimmers on thin objects. Overall times vary under load.
