# A pilot seen at two scales

An orbital camera may place a single eye across a few dozen pixels. In a normal
rear mirror the whole face can be smaller than that. The glint, lid, brow and
head outline still have to move *together* when the viewer turns. There is no
mirror portrait image. The pilot contributes geometry in the curved reflection
pass.

## Rebuilding the neutral head

Use the [Blender Studio human base meshes](https://mirror.blender.org/demo/asset-bundles/human-base-meshes/human-base-meshes-bundle-v1.4.1.zip)
v1.4.1, SHA-256 `811f43accbb31a88266d932f8f5563b2d13586fca0ba2693aad1f5fe582b3515`.
Unpack outside the source tree. With Blender 5.3.1 and NumPy 2.5.3, the following
round trip in the unpacked directory reproduces the public payload byte for byte.
`repo` is the project directory.

```bash
blender -b --factory-startup --disable-autoexec human_base_meshes_bundle.blend \
    --python-exit-code 1 --python "$repo/research/pilot/export_head.py"
python3 "$repo/research/pilot/portrait.py" public.efp
cmp public.efp "$repo/assets/aviator.efp"
```

[Strands2Cards](https://kenji-tojo.github.io/publications/strns2cards/) and
[real-time strand clustering](https://sites.cs.ucsb.edu/~lingqi/publications/paper_egsr25_hairlod.pdf)
both address the cost of representing every hair. Here the scalp and beard each
have a continuous opaque core. Over that core sit clumps and isolated fine locks.
The atlas-free geometry has a silhouette from every azimuth and goes through the
same shadow and light transport machinery as the fuselage. This coarser model
does not attempt fibre-level multiple scattering.

The reference scaffold fixes triangle identity and root barycentrics. A new fit
moves the follicles and their transported frames with the skin. Stems retain
triangular cross sections bounded by the local segment spacing. This ensures
consistent winding on tight bends. A separate semirigid throat joins the
sternum and the skull. The oblique neck cut and closed lower jaw let the chin
pass over the clavicle. Globe placement co-moves with each tarsal plate,
which prevents the eyelid and the optical surface changing order under a fit.
Following [Animal Logic's eye refraction study](https://animallogic.com/wp-content/uploads/2024/08/Eye_Refraction_Siggraph_Submission_.pdf),
the wet glint sits outside the coloured iris. We use a single Snell step
and a plane inside the globe. This approximation becomes less accurate at
grazing angles.

## Local fits

`build(path, q, **style)` takes a shape on the same scaffold as the stock mesh,
in the portrait coordinate system, and optional material parameters. The
stock operation uses the raw neutral scaffold. As in
[Monocular Facial Appearance Capture in the Wild](https://openaccess.thecvf.com/content/ICCV2025/papers/Xu_Monocular_Facial_Appearance_Capture_in_the_Wild_ICCV_2025_paper.pdf)
and [DANTE-W](https://arxiv.org/abs/2606.30677), a fitted appearance should
separate illumination from intrinsic colour. A direct photograph would carry
its original light around with the pilot.

`EFHEAD01` starts with eight ASCII bytes, then little-endian uint32 vertex
and triangle counts. Six int16 components per vertex give an eye-relative
point in 10 µm units and an outward SNORM normal, in aircraft coordinates.
Three bytes carry square-root linear reflectance, followed by the material
or cervical binding. Triplets of uint16 indices end the file. The loader
requires the stock topology and vertex roles so that a fitted head can
share its neutral per-vertex irradiance cache. Static indirect lighting is
therefore approximate under a large change in shape. Direct light,
reflection and silhouette follow the actual geometry.

The runtime checks `$XDG_DATA_HOME/explorafly3/pilot.efp` (by default
`~/.local/share/explorafly3/pilot.efp`). `FLY_PILOT=/path/to/model.efp`
takes precedence. `FLY_PILOT=default` forces the public asset. Only the
renderer loads this override, after the common light cache lookup.
Flight and camera traces contain motion, so a replay uses the current
local pilot. Screen and film captures include visible reflections.

## Clear wearable and its shadow

The reference is the [RW4006, size 50](https://www.ray-ban.com/uk/electronics/0RW4006-RAY-BAN%20%7C%20META%20WAYFARER%20-%20GEN%201-Black/8056597982788)
with a 22 mm bridge. I measured the lens opening and outside curve separately
in [the frontal product view](https://assets.opsm.com/is/image/OPSM/8056597982788__STD__shad__fr.png?imwidth=2000).
Paired curves leave material at the camera corner. The two temples bend
around the sampled ear supports at load time. The shared anchor for the
left camera and its visible housing is 69 mm left, 21 mm forward and 7 mm
above the neutral eye centre. Fit, thickness, hinge depth and coating are
estimates. The lens shader models reflection and attenuation at both
interfaces with the canopy's optical sheet function. The lower hemisphere
uses an approximate dark cabin. The clear lenses have no corrective power.

The full-craft 1536-square light map spans 15.75 m. Its 10.25 mm cells
regularly miss a rim. [Filtering depth comparisons](https://developer.nvidia.com/gpugems/gpugems/part-ii-lighting-and-shadows/chapter-11-shadow-map-antialiasing)
cannot recover a missing caster. The pilot now remains in the sun pass
even when hidden at the eye. A second rigid light grid samples 1.10 mm
in the cockpit or 0.405 mm around the head in exterior close-ups. The latter
fades in when a main-map texel reaches one vertical pixel near the pilot.
Only the weight depends on viewing distance and focal length. Both
projections keep the whole aircraft depth range, including the rotors.

To inspect the reflected pose, run `PILOT_GLASSES=1 build/pilot-shot ./ mirror`
after building the pilot lab. Compare the direct and reflected views with
`build/pilot-motion` and check the cache with
`build/pack-aircraftlight assets/aircraftlight.efa --check` after geometry edits.
