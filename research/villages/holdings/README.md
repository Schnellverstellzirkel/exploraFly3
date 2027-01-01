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
0.245 m. Correlated interpolated cells cannot measure site recall. Connected
roofs, flat buildings, vegetation and changed sites remain limitations.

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
