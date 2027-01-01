# The crossing road and taxiway shoulders

The [later taxiway and drainage study](fillets.md) revisits aggregate
exposure and wheel wear after the [fence shadows](wire_light.md).

The road crossing the Runway 12 approach is nearly dark across the middle
of the [pilot's view](https://youtu.be/SvJ_o_QdmI0?t=118) and sends a
narrow reflection back from the sunward bend. The simulation instead had
a broad pale shoulder there. The adjacent sealed taxiway was slightly
too dim. All measurements below use full-size 1920 × 1080 frames.

## Material evidence

The [2024 four-band survey](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip/items/tx_m_2909908_nw_14_060_20240820)
and [fitted routes](roads.md) distinguish the ordinary local streets from
the arterial. Sample at 1 m intervals along the centreline and 0.5 m
across it, within 1.5 m of centre. Restrict the comparison to the
approach outside the fence. The western bend and middle of the local
street have median luma near 145 and 161 levels. The highway centre is
near 186, including some pale marking. Absolute reflectance cannot be
read directly from those processed survey values.

[Herold and Roberts](https://doi.org/10.1016/j.trc.2007.07.001) describe
the surface changes as aggregate emerges from asphalt.
[Field and airborne spectroscopy](https://www.mdpi.com/2072-4292/6/4/2765)
also shows why brightness alone is ambiguous. Use the existing visible
and vegetation estimates together. Within the hard-surface class,
light rock and vegetation breaking through the surface reduce the chance
of continuous binder. A bounded variation of exposed stone raises the
diffuse response and cuts the contribution from polished binder. The
corresponding signal is already filtered over the ground footprint.

The service entrance no longer gets a full taxiway reflection. On the
road itself use the survey's road class. For local streets use 0.155
diffuse albedo with a small area of exposed smooth binder. For the
arterial use 0.261 and a broad dielectric lobe. These are effective
radiance estimates from this site. The road classes do not label a
specific construction mix or age. Individual repairs and wet patches
remain unresolved.

## Integrating the sky

Use height-correlated Smith masking with the existing GGX distribution
and Fresnel approximation. Retain the highway roughness of 0.512. A
0.244 trial with 75% binder overshot the bright part of the bend by more
than 35 levels. At 0.145 and 15% the shoulders of the peak were too dark.
Use 0.185 and 19.5% for the local road. The same code handles elevated
bridge decks and roads on terrain.

Fold the symmetric sky integral at azimuth π, so the Gauss-Legendre
nodes cluster around the narrow forward peak. A full-turn order 128 rule
underestimated hemispherical reflectance at grazing incidence by about
0.064. With folding, orders 96 and 256 agree to five decimals there.
[asphalt.py](asphalt.py) fits powers of one minus view cosine to 81
directions at order 128. Check the 80 intermediate directions at order
192. Maximum absolute error before the area multiplier is 0.00204
for local roads and 0.00226 for the broad lobe. Run the integral from
`research/traveler` with `python -c 'from asphalt import sky_fit; sky_fit()'`.

## Native comparison

Use the [geometry labels and error definitions](gaps.md), keeping the
same label file from `99bca96` across comparisons to `13dbff4`. Measure
over 930 frames with the three publisher graphics excluded. Independently
check the [390 reserved frames](veil.md). These are different times on
the same landing. Use the same camera, air and exposure system for each
pair. No windshield or runway material change is included here.

| Support | Mean absolute RGB error, previous → revised | Temporal luma error |
| --- | ---: | ---: |
| Full film | 6.7201 → 6.7002 | 3.1246 → 3.1191 |
| Full film land | 8.7613 → 8.6344 | 4.0584 → 4.0427 |
| Reserved frames | 6.3501 → 6.3276 | 3.1572 → 3.1539 |
| Reserved land | 7.5979 → 7.5079 | 3.5867 → 3.5849 |

Temporal error uses the current sample's material and requires valid
support in both frames. Land PSNR improves from 26.344 to 26.497 dB.
There is a tradeoff on the bright shoulders. Whole-film land luma
variation inside 4 × 4 pixel cells falls from 2.107 to 2.055 against
observed 2.825. In the reserved frames it rises from 1.534 to 1.568
against 2.474. Some of the original high contrast came from glints on
unsealed surfaces. The shoulder and actual glint widths still differ
from the pilot's recording.

At 1920 × 1080 on a Radeon 780M the mean airport pass in these captures
measured 3.556 and 3.578 ms. The GPU frame median including readback was
12.153 and 12.138 ms, p99 15.666 and 16.063 ms. A comparison this close
does not establish a speed change. The shader uses existing material
fields and one existing road-class tag. No new map, allocation or pass.

A second test takes control of the airframe at the start of the approach.
At 240 Hz it applies a right roll input for 0.6 s, the opposite input
after a pause, a throttle increase and then slight back pressure. Turn the
view through ±27° and pitch it down by up to 11°. After seven seconds the
eye is about 33 m left of centre and 173 m before the threshold. Both
sensor modes reached the same pose. Additional free views inspected the
crossing from both sides at 4 and 12 m, both runway edges at 3 and 6 m,
and the junctions from 210 m above ground. Both tests passed Vulkan
validation. Shadows from the wire mesh remain absent in this comparison.
