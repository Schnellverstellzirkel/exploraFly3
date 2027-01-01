# Which patches can take root?

Near Hoven the previous ground cover went to zero almost everywhere on
a wall, then switched to nearly continuous cover on the first shelf. This
made the edge follow the low frequency normal. The remaining rock carried
the same mineral colours regardless of the greenness of the larger patch.

Cliff vegetation exploits [discontinuities with soil and water](https://www.frontiersin.org/journals/plant-science/articles/10.3389/fpls.2025.1535385/full).
For exposure to wind and radiation see the [Norwegian mountain transects](https://www.erdkunde.uni-bonn.de/article/view/2509).
The [lichen spectroscopy study](https://pure.johnshopkins.edu/en/publications/effects-of-lichens-on-the-reflectance-spectra-of-granitic-rock-su/)
also illustrates how much the optical return of a rock can change with
surface cover. The [review of reflectance in rugged terrain](https://www.mdpi.com/2072-4292/10/3/370)
explains why a pixel illuminated and observed from above cannot give the
albedo or species at each point on a cliff. Our coefficients are modelling
choices. They extrapolate from the existing surveys and the resolved
geometry.

## Construction

1. Estimate the **positive** vertical projection of the pieces within
   each facet. Let `u` be the host normal's vertical component and `l` its
   adjustment for shelter. Use
   `(l + sqrt(l² + .018 max(0, 1 − u²))) / 2`. This is a soft positive
   part with a tangent scale of about 0.13. It retains a small area of
   upward ledges on a wall and approaches the original projection as
   roughness vanishes. Fall to zero below a lip, and discount green
   returns from taller stands around the cliff.
2. Keep the fractional survey estimate for unresolved ground. For
   resolved rocks, rank positions by the existing mineral deposit field,
   the local upward tilt and the opening of the actual joint. Sheltered
   near-horizontal faces fill first. The same triplanar lookup supplies
   light, weathering and that rank. The compact mirrored filter at each
   end of the rank interval has exact empty and full endpoints.
   Rank is correlated with the input fraction, so intermediate display
   coverage need not match the survey fraction exactly.
3. At a steep site with both a green signal and a low visible return,
   allocate some of the missing light to darker, weathered patches on
   the rock. Use the remainder in the regional correction. A sheltered
   mat retains occlusion from the lip above it. Talus and snow keep
   their existing visibility estimates. There is no new data resource
   or camera-dependent colour table.

## A reproducible crop

[Oldedalen from Hoven by Ximonic, Simo Räsänen](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg)
is a 6497 × 2983 edited panorama. Use the original file locally. Its EXIF
position transformed to UTM 32N is about (385971, 6863287) metres. Start
there, include the Olden height offset, project the measured terrain and
fit a small perspective view against local detail. Here the crop starts at
(880, 739) and spans 720 × 620 native samples, with a fitted focal distance
of 15257 px. The image is a May photograph with extensive edits. The game
represents a different season. Snow, vegetation phenology, illumination,
lens and camera processing are independent sources of difference.

```sh
make -f Makefile -f research/color/lab.mk build/look build/color-probe
python3 research/geology/niches.py .cache/old-cliff --capture --photo "$PHOTO"
# After a change, classify using the unmodified host normals and snow selection.
python3 research/geology/niches.py .cache/new-cliff --capture --photo "$PHOTO" \
    --classify .cache/old-cliff.f32
```

The Python comparison needs NumPy, OpenCV and SciPy. It selects hits at
4.60–5.34 km with less than 10% snow. Apply the same selection to each
image. Y′ uses display codes. The fine column is the RMS deviation around
a Gaussian of sigma one pixel, after removing the mean. Cover is the
mean material fraction reported by Vulkan. At this height the standing
grass layer contributes very little.

| Area | Source | Y′ 10/50/90 | Fine | Cover |
|---|---|---|---:|---:|
| Wall, up < .35, 135935 px | May photo | 22 / 71 / 133 | 18.94 | |
| | 2316d65 | 53 / 99 / 154 | 15.49 | .05 |
| | This change | 46 / 80 / 138 | 15.02 | .12 |
| Shelf, .35 ≤ up < .78, 174564 px | May photo | 39 / 81 / 127 | 14.79 | |
| | 2316d65 | 59 / 100 / 173 | 13.58 | .51 |
| | This change | 60 / 100 / 173 | 15.35 | .51 |

The wall is less washed out. Its finest contrast still falls short, and
the shelf retains an excessive bright tail. These are diagnostics for
this exposure. There is no global brightness correction from this test.

## Other checks

The 320-case geology check reported −.00077 bias, .02567 RMS and
.01421 motion error. In the 1080p Geiranger wall pass on the Radeon 780M,
the centre pair in an ABBA run used 5.95 ms in the land pass at 500 m
against 5.70 ms outside, and 5.98 against 5.89 ms at 100 m. Individual
500 m timings ranged from 5.47 to 6.19 ms. At 5.5 km the same comparison
was 2.88 against 2.94 ms. These are shared-clock measurements, too noisy
to claim a speedup. The compiler still allocates 128 vector registers
with no spills for the direct terrain shader. Verify the full pipeline on
the target GPU separately.

Terrain adapted from [Kartverket and the other listed sources](../../assets/SOURCES.md).
