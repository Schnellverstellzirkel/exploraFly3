# Finite shutter on the Wyvern S.4

The two shafts drive four blades each. A constant-speed unit near 1,200 rpm
moves one blade 60° during a 1/120 s exposure, but only 2.85° during 396 μs.
The same game frame time can correspond to either photograph. All exposure
times below come from the simulated camera, centred on the integrated shaft
phases. The rotor draw does not derive shutter duration from frame rate.

## Technique selection

[Cook, Porter and Carpenter](https://graphics.pixar.com/library/DistributedRayTracing/paper.pdf)
describe the visibility and illumination samples a physical shutter requires.
The [higher-order rasterization analysis](https://fileadmin.cs.lth.se/graphics/research/papers/2013/highorder/)
shows why straight paths between shutter endpoints fail for fast rotation.
[Shkurko et al.](https://www.cemyuksel.com/research/papers/time_interval_ray_tracing_for_motion_blur.pdf)
carry intervals of ray visibility through occlusion. Their
[helicopter rotor examples](https://www.cemyuksel.com/research/papers/time_interval_ray_tracing_for_motion_blur-supplemental.pdf)
are especially relevant. [Fast Analytical Motion Blur with Transparency](https://research.chalmers.se/publication/523523/file/523523_Fulltext.pdf)
computes and resolves moving triangle intervals on the GPU. The more general
[SIGGRAPH 2025 reservoir splatting work](https://research.nvidia.com/labs/rtr/publication/liu2025splatting/)
supports splatting path samples at several exposure times. This raster engine
has neither path reservoirs nor spare per-pixel lists, and the propellers have
more structure than a general deforming object.

The design here uses the exact circular trajectory. Viewed in a rotating
blade's cylindrical frame, a point has fixed radius and axial coordinate.
Its angle decreases linearly in time. A section through the original 3D
triangles gives a range of offsets in azimuth, including sweep, thickness
and the root socket. Transforming the range by the local ray azimuth gives
a periodic interval of possible times. The geometry is approximated only
while sampling the section and finding its projected angular extrema.
The time integral of each resulting interval uses a closed form.

## Coupled exposure

Measure angular time on the front rotor with zero at the centre of exposure.
The period P is π/2 and the shutter width is |rpm| π Δt / 30. A stationary
surface point at angle θ, in a row of handedness s, receives the same blade
every period. Its signed crossing angle is s(θ − φ) − g, where φ is that
row's centre phase and g its local positive-handed blade offset. For a band
of width w starting at a, the primitive at angle t is

    u = t − a
    F(t) = floor(u / P) w + min(w, u mod P)

The covered fraction is [F(T/2) − F(−T/2)] / T. When the rows overlap at a
pixel, their visibilities are correlated. Rotate the near interval into
the far interval's period. Its intersection has at most two parts. The far
draw uses (far − both) / (1 − near), letting ordinary back-to-front blending
produce the correct visible far duration and remaining background fraction.
The depth channel in HDR remains intact for camera reprojection.

For shadows the two rows share a shutter sample at each light-map texel.
The stratum stays fixed in light space as the aircraft moves, and the normal
aircraft PCF resolves it. This is a fixed-budget application of the
[stochastic transparency principle](https://research.nvidia.com/publication/2011-08_stochastic-transparency).
[Conservative fragment depth](https://docs.vulkan.org/guide/latest/depth.html)
permits testing a swept volume against existing opaque surfaces before
refining its depth with a ray intersection.
