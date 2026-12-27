# Adaptive views of a measured surface

A fixed terrain mesh submits 899,639 triangles per frame on average over
this flight. Fewer than 36,000 belong to pages with nearest depth under
500 m. More distant shapes still determine the horizon, so a distance
cutoff would lose visible content.

[Concurrent binary trees](https://arxiv.org/abs/2407.02215) allow a large
GPU workload to change subdivision continuously. [Independent heightfield
tessellation](https://www.mdpi.com/3042-6308/2/3/12) also motivates
eliminating per-view neighbour exchanges. For a finite, surveyed site the
triangles and the contacts are known before launch. We can precompute
different reductions of those exact triangles, reuse all the positions
and put independent bounds on the effect of each choice.

1. Build the [contact mesh](README.md#one-surface-for-sight-and-contact)
   once. Keep the same triangles for collisions, solar visibility and
   positions of all objects. Preserve all page boundaries and all
   [interface samples](roads.md#physical-contacts) in every view.
2. Traverse the dyadic hierarchy a second time. Skip midpoints absent
   from the contact mesh. When two child triangles become their parent,
   the displacement is affine within each child. Its magnitude is zero
   at the parent corners and largest at the removed midpoint. Add this
   magnitude to the larger child bound. Both sides of the split edge
   contribute to the maximum before it is consumed one level higher.
3. For each page retain up to three alternate index ranges. Drop a range
   if it saves less than 20% of the previous index cost. Keep transition
   fans between nested surveys at full resolution.
4. Let f be the focal length in pixels. Under a vertical displacement h,
   the projected distance is bounded by

       f |h| (length(right.z,up.z) + |forward.z| maxSlope) / closestDepth

   Here maxSlope is the distance from the optical axis to the farthest
   image corner in tangent coordinates. Include lens jitter and roll.
   closestDepth is the minimum over the entire patch box. A patch
   crossing the eye plane always uses the full surface. Choose a range
   under 0.32 pixels and merge contiguous draws. Narrower lenses and
   larger framebuffers spend more triangles automatically.

## Checks and limitations

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-progressive build/traveler-timing
build/survey-progressive
build/traveler-timing 1920 0 930 1
```

The test reconstructs every coarse triangle plane at every original
vertex in its domain and checks the signed footprint and directed edge
multiset of each of the 2,529 choices. The two surfaces are nested, so
the observed maxima at these vertices cover their continuous interiors.
At the nominal vertical field of view, 561,470 faces per frame remain.
At one sixth of the angular field, all 151,510 visible faces are retained.
At twice the field, 635,763 of 1,384,387 remain.

This is a displacement bound. A subpixel movement can still reveal a
different object or change an antialiased edge. The native 1920 × 1080
comparison across all fourteen recorded stills on the 780M measured
mean maximum-channel difference 0.0681/255. Four pixels out of 29,030,400
differed by more than 8/255 and the maximum was 10/255. This compares
two game renders. It does not measure agreement with the real flight.
The first implementation added 27,217,140 bytes of 32-bit indices and
roughly 100 ms of CPU work once at scene load.

Relative to a2b796e, the initial alternating A/B/B/A RTX 4060 Laptop
runs took 1.465/1.379/1.376/1.462 ms median per frame over 930 frames
at 1080p with glasses. Mean terrain cost was 0.192/0.116/0.117/0.195 ms.
Display, readback and encoding were excluded.

## One index stream for cameras and sunlight

The contact mesh uses global vertex identities. Intern consecutive
pages in an address range of at most 65,536 vertices. If an entire page
will not fit, restart its dictionary at the next available vertex.
This duplicates 21,851 boundary vertices across the full mesh and
allows all levels of that page to share the same 16-bit address space.
The indexed draw uses the dictionary base as its vertex offset. The
global sun pass draws only the original triangles. The sparse sun pass
addresses triangles individually by a 16-bit page and an offset within
that page. A table at the front of the same allocation maps those
references to the packed data. There is no 32-bit fallback copy on the GPU.

The packed vertex and index payload including the table is 38,185,824
bytes. Keeping global addresses for every reduction would use 66,244,372.
The single-level mesh alone used 39,027,232. These figures exclude CPU
working storage and allocation rounding. The progressive check compares
every drawn vertex with its original. All 29,030,400 rendered comparison
pixels matched the 32-bit variant exactly on the 780M. All 882,944
neighbouring solar apron samples matched within each tested GPU.

The first 32/16/16/32-bit sequence gave 1.399/1.399/1.411/1.418 ms
GPU median. The savings are in storage. There is no convincing timing
difference at this sample size. The packed version averages 75.9 draws
instead of 71.4.
