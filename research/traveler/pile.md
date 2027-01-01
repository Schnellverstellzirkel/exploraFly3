# The moving shadow on the glare shield

The later [cut and binding study](fringe.md) tests the lower viewing
angles, separates the optical response from fibre coverage, and reports
the revised sunlight and stud measurements.

Watch five frames of [the original arrival](https://youtu.be/SvJ_o_QdmI0?t=136)
starting at 136.467 s. At native resolution, crop 302 × 176 from (1115,870).
The edge binding varies in width and stays tied to the cloth. Tufts catch
the sun across its whole face, then lose most contrast as the blade passes.
The previous render showed a smooth field punctuated by bright lint.

[Velinov and Hullin](https://light.cs.uni-bonn.de/papers/Velinov-InteractiveAppearance-VMV2016.pdf)
show the directional response of brushed pile. The [multi-scale yarn
model by Khattar et al.](https://www.sciopen.com/article/10.26599/CVM.2025.9450440)
separates fibre and bundle scales. The Traveler approximates that separation
procedurally. Integrate along five heights across 3.16 mm, with 3 mm tuft
spacing and a finer, continuously interpolated nap. Attenuate each band
by its projected footprint. The resolved part of the tuft height contributes
a negative gradient projected into the actual tangent plane. The pile depth
and relief are estimates from the appearance, without a fabric sample.

Split the [Charlie lobe](../cockpit/README.md) into hemispherical fill and
direct response. Scale the underlying material by relative projected
area, regularized by a slope variance of .018 at grazing incidence. The
[blade](sunlight.md) blocks direct light on the base, pile and raised
threads. The same geometry and lighting apply from other seats and with
the camera effects off.

## Moving samples

Use the [sunlight survey](sunlight.py) to follow triangles in the 930
frames. Sample native limited-range Y′ and its absolute change four
pixels above, below, left and right, capped at 35 codes per difference.
Detail is Y′ minus the mean of eight neighbours. Measure the absolute
change of that detail at the same surface sample one frame earlier. It
includes parallax, shutter integration, occluders, compression and any
misregistration. Classify lit and shadowed samples from the pilot
recording and predicted blade footprint, holding that selection fixed
for each render. Omit development bursts beginning at 120, 129, 135
and 139 s, each three seconds long, and adjacent boundary samples.

Held-out values compare the pilot, revision `850d18f`, and the same base
with the felt changes. All values are code units.

| Samples | Mean Y′ | Vertical / horizontal detail at 4 px | Mean change in detail |
| --- | --- | --- | --- |
| 154,875 lit | 130.56 / 126.71 / 126.87 | 7.55,5.41 / 4.37,2.98 / 7.70,5.37 | 1.04 / .91 / 1.01 |
| 1,447 shaded | 73.17 / 92.33 / 73.38 | 6.22,3.24 / 6.72,3.73 / 7.18,4.74 | 1.32 / 1.69 / 2.63 |

The shaded sample error fell from 20.36 to 10.05, while lit sample error
rose from 8.92 to 9.34. Individual tufts are unregistered. The worst
changes in shaded detail occur where the receiver and its cable obscure
the surveyed surface. The script also reports the central 20 cm about
the shaft plane to expose that limitation.
In that central strip, across the full landing, shaded detail changed by
1.13 / 1.07 / 1.70. The abrupt loss of texture in the rendered shadow
still exceeds what we see in the recording.

Over the whole image RGB MAE rose from 9.643 to 9.652. Temporal Y error
fell from 4.060 to 4.055. PSNR stayed at 23.75 dB. On a Radeon 780M,
average time in the cabin pass changed from .314 to .327 ms with glasses
and .317 to .329 ms in the clean view. Each pair averages two runs in
A–B–B–A order with 96 warm-up and 96 measured frames. The other
aircraft's solid and glazing shaders compiled to identical SPIR-V.

Follow the [export steps](sunlight.md#reproduce) for both builds, then run

```sh
python3 -m research.traveler.pile pilot.mp4 before.mp4 after.mp4
build/traveler-timing 1920 520 96 1
build/traveler-timing 1920 520 96 0
```
