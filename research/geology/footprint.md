# Which surveyed slopes fit inside a pixel?

Consider west and east faces of the same rib. The stored lattice is
horizontal. With a steep face seen from below, one screen direction can
cover only a metre of the lattice even at 5.5 km range. At an oblique
angle its neighbour can cover tens of metres. The previous material
transition depended on distance, resolution and lens angle. It retired
both slopes together.

[Ray cones](https://jcgt.org/published/0010/01/01/) motivate projecting
through the tangent. [PBRT's EWA discussion](https://www.pbr-book.org/4ed/Textures_and_Materials/Image_Texture)
shows why retaining both axes matters. Here we have two estimates of a
gradient and a sparse, compressed
[height lattice](bands.md). We cannot assume a filterable colour image or
even the same 3D basis after [cliff displacement](../outcrop/transport.md).

## Response

Let v be the unit sightline, f the camera forward, n the coarse unit
normal and H the operation that keeps east and north. A change in the
image plane lies in the span of the right and up vectors E. The
differential of the hit in horizontal coordinates is proportional to

```
J = H (I − v nᵀ / dot(v,n)) E
E Eᵀ = I − f fᵀ
```

[The shader](../../shaders/joint_facet.glsl) expands the three entries of
J Jᵀ directly. Use the axial distance, so a lens corner sees the same
display pitch as the centre at the same axial depth. Limit the reciprocal
at |dot(v,n)| = .18 where the plane is a poor predictor of visibility.
Let p be the beam diameter in metres at normal incidence. The squared
span matrix C is J Jᵀ times dot(f,v)² max(0,p² − .5²). The half metre
floor accounts for a footprint small compared with the 2.5 m B-spline.

A single radial attenuation is insufficient. For a fine derivative in
direction d, a larger projected span along d should erase more of its
signal. Averaging the first-order attenuation over directions gives

```
2 mean[ d dᵀ (dᵀ C d) ] = (trace(C) I + 2 C) / 4.
```

This suggests a positive inverse with a trace term and a directional
term. We reduced the trace penalty after testing the steep faces. These
are empirical length scales in metres. They trade aliasing against the
low pass already present in the two survey estimates.

```
A = I + C / 120 + max(0, trace(C) / 480 − 1/40) I
G = (1 − smoothstep(8,15,p)) inverse(A)
```

Use G on the difference of the *gradients*. For measured fine normal m,
the unnormalised result is

```
n m.z + ( G ( m.xy n.z − n.xy m.z ), 0 )
```

This preserves both endpoints and avoids two large quotients. The trace
of G divided by two carries confidence to the lighting stage. Use that
scalar alone if either vertical component is below .02. Below half a
metre the shader directly returns the fine estimate. At 15 m the support
ends, bounding compressed page traffic. The same code serves main,
reflected and rear terrain. Joint deformation transports the resulting
normal to the visible surface.

## Check with a separate raster

Run from the root with working Vulkan and the Python dependencies from
[the survey notes](README.md). The first run downloads DTM data from
[Kartverket](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The
game and assessment use the same source at different sample spacing.
Native quality and acquisition dates vary. See [attribution](../../assets/SOURCES.md).

```sh
make -f Makefile -f research/color/lab.mk build/color-probe
EF3_OUTCROP=8 python3 research/geology/footprint.py .cache/footprint --render
```

[The calculation](footprint.py) reconstructs each ray from the actual
pixel centre, orientation, field of view and Vulkan distance. It
integrates the gradient of a separate 0.5 m export over an independent
pixel parallelogram. Start on a smoothed tangent, integrate at 5 × 5,
then update that tangent and integrate at 9 × 9. Exclude grazing and
displaced hits, snow, stands, low elevations, partial survey coverage
and raster margins. On full coverage the former scalar interpolation
can be recovered exactly up to floating point roundoff. No RGB from
a photo is a slope reference.

| View | Samples | Scalar median / p90 ° | Projected median / p90 ° |
|---|---:|---:|---:|
| Geiranger off axis | 6,623 | 9.21 / 19.58 | 5.82 / 13.63 |
| Same face centred | 9,167 | 6.79 / 14.99 | 6.28 / 14.48 |
| Hoven | 1,185 | 3.99 / 12.11 | 3.52 / 10.37 |
| Knoll | 3,328 | 12.89 / 22.21 | 10.45 / 19.83 |
| Strand | 5,633 | 8.54 / 19.70 | 5.01 / 12.57 |
| Esk | 339 | 5.52 / 12.34 | 3.01 / 7.24 |
| Overlook | 75 | 12.73 / 21.47 | 6.70 / 14.27 |

The last four are transfer views. Overlook has little weight. A scalar
using the arithmetic mean of projected axis lengths improved Geiranger
but degraded Hoven in the broader 1,491-pixel test (median 4.19° to
5.79°). The directional estimate scored 3.66° on those same pixels.
The raw fine estimate is competitive at these ranges. It loses at coarse
support. At a simulated 11.6 m median pitch near Hoven the fine median
was 5.6°, the broad 2.9° and the two-axis transfer 2.66°.

### Cost and stability

The first two-axis trial on a Radeon 780M used 126 vector registers for
terrain, unchanged, with 77 more static instructions. In two reversed
1080p runs the distant land pass went from 2.80–2.85 to 3.02–3.06 ms.
Near timings overlapped or varied with the clock. The extra range can
access pages beyond the resident window. No new descriptor, texture,
buffer or dispatch is required.

At the original 2194 × 758 and 92 m/s cross-flight, the 16-sample
[optics check](../optics/quality.cpp) reported a change of 3.781 to
3.797 display Y′ RMSE relative to each surface's own spatial average.
Edge RMSE moved 6.769 to 6.750 and temporal difference RMSE 4.650 to
4.657. At 640 × 360 centred on the distant face, temporal difference
RMSE rose from 2.092 to 2.150. Increased structure has a real sampling
cost. These checks cover shading support. They cannot validate missing
geometry, vegetation distribution or the physical accuracy of the
source survey.
