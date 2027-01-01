# Keeping the cliff surface at high zoom

A camera looking along the fjord at 3.8° vertical field of view requested
527,378 visible strips at 1080p. Every strip already had the coarsest
subdivision level. The previous 18 MiB buffer held 262,144 strips, so the
entire view reverted to ordinary terrain. Reducing the subdivision level
would have saved no space.

## Encoding the camera mesh

The [strip partition](PARTITION.md) already determines each vertex by an
edge and a rational parameter. Inspired by the reuse of edges and vertices
in [AMD’s meshlet compression study](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-meshlet_compression/)
and [Real-time meshlet decompression](https://www.sciencedirect.com/science/article/pii/S0097849325001335),
we store connectivity separately from the vertex attributes. Each strip can
be read independently by an ordinary indexed vertex shader. This matters
because adjacent triangles can go into different subdivision bins.

* [Compute](../../shaders/strips.comp) stores the 17 × 17 nodes of each
  participating patch once. Each node keeps the four original floats,
  including the morphed position, height and joint weight.
* Each visible triangle uses two 32-bit words. The first identifies its
  square, the three corners in traversal order, winding, advancing chain
  and active right edge. The second holds one byte each for the two
  division counts and the two current knot indices. The existing limit
  of 196 on the sum of edge counts makes those bytes sufficient.
* [The vertex shader](../../shaders/strips.glsl) reconstructs the two
  current knots and advances one chain for the third. At B, the endpoint
  of AB is also knot zero of BC. A promoted edge can reverse the right
  chain. Evaluate interior knots from the low end in both passes and
  preserve exact endpoints. Subdivision, edge snapping, displacement,
  distance morph and the [collision mesh](../../engine/contact.cliff.mesh.hpp)
  are unchanged.

For the 527,378-strip view with 483 participating patches this changes the
payload written from 27,423,656 to 6,452,416 bytes. These counts exclude
atomics and cache effects. Decoding costs extra arithmetic on every
diced vertex, so we measured the full terrain pass.

## Bounds and fallback

[The stream](../../engine/outcrops.cpp) retains its 18 MiB payload and adds
16 bytes to the header. The seven indirect commands and the final link count
keep their original offsets. There are no new descriptors, device features
or draw calls.

Levels 2 through 5 reserve 262,144, 65,536, 65,536 and 4,096 records.
A level `k` strip produces `4^k` triangles, so each bin can hold its
entire share under the four-million-triangle limit. Level 4 has additional
space for the [fixed mesh scan](oracle.py). After these bins and the patch
nodes, levels 0 and 1 share `1,961,984 − 578 × participating patches`
records. They grow from opposite ends. Reserve from a common count before
claiming a bin index so even an overloaded draw cannot race on payload
stores. A camera with more than 3,394 participating patches exceeds the
node budget alone. The maximum measured here was 952.

Each shadow page has a single level. Its triangles go directly into the
same storage, with one atomic reservation each, the original 262,144-strip
limit and no vertex reconstruction. On overflow, [the final dispatch](../../shaders/strips_end.comp)
clears all six detailed draw counts and leaves the complete ordinary terrain
draw in place. As before, in that case rendered geometry can differ from
collision.

## Measurements

These tests isolate the layout change from later culling changes. Both
builds used `a189bff` selection with a maximum optical density of 4096,
the same Olden and Fjord data and default pitch 8. The comparison for
zoom raised the original `capacity` and shader `maxStrips` together to
1,310,720, giving a 90 MiB reference that can render all requested links.
The scan and shadow controls used the stock 18 MiB reference.

On Radeon 780M with RADV, run reference, revised, revised, reference.
Average the two runs per version. Times are GPU milliseconds. The zoom
sweep took the median after three warmups at each camera, with 17 samples
at 1080p and nine at 2160p.

| Terrain or shadow measurement | Reference | Revised |
| --- | ---: | ---: |
| 1080p, Hoven 3.8° | 2.510 | 2.375 |
| 1080p, crag 2.4° | 1.927 | 1.691 |
| 1080p, crag 3.8° | 2.127 | 1.707 |
| 1080p, crag 4.7° | 1.739 | 1.435 |
| Mean of those four | 2.076 | 1.802 |
| 2160p, 15 views recovered from overflow | 5.893 | 5.024 |
| 2160p, crag 7.6°, 1,192,490 strips | 6.013 | 4.751 |
| Ten ordinary scan stations, 35 samples each | 1.162 | 1.168 |
| Five light paths, first refresh | 6.823 | 6.425 |
| Five light paths, warmed per frame | 0.01014 | 0.00970 |

The ordinary scan is essentially flat. Some high-subdivision views cost
more, including Hoven at 1.5° and 1080p, up 3.1%. These timings cover
terrain or lighting alone and are specific to this GPU.

The stock stream fell back on 4 of 80 draws at 1080p and 16 of 95 at
2160p. The revision fell back on zero and one respectively. At 2160p
crag 1.5° requested 5,006,753 triangles for 126,233 strips, exceeding
the triangle cap even with the 90 MiB reference. In the 7.6° view there
were still 219,238 free records in the shared low bins.

## Checks

Use the outcrop lab targets and repeat in separate builds with matching
assets. The zoom probe uses five sites and ten fields of view. It runs
each at density limit 2048 and repeats at 4096 when demand exceeds 2048.

```sh
make -f Makefile -f research/outcrop/lab.mk build/outcrop-scan build/ridge-cost build/ridge-pass
SCAN_SAMPLES=35 build/outcrop-scan /tmp/walls.d32
python3 research/outcrop/oracle.py build/outcrop-scan /tmp/fine.d32
python3 research/outcrop/shape.py /tmp/fine.d32 /tmp/walls.d32
build/ridge-cost 96 1.5
```

With the telephoto lab target, run `build/telephoto 1080 17` and
`build/telephoto 2160 9`. For versions of that probe with paired
horizon culling, use the first set of columns with culling disabled.
Compare strip, triangle and fallback counts.
A local untimed readback also compared CRC32C and a 64-bit sum of the
full native depth buffer. All 175 checks and counters matched the enlarged
reference. Eight full 1080p buffers at Hoven and crag also matched byte for
byte. Artificially limiting camera storage to 700,000 records forced five
overflows in the 30 higher-demand 1080p draws. Every buffer matched the
expected full-detail or whole-draw fallback control.

An enumeration of all 415,106 allowed post-promotion division triples
matched ordered knot identities for 60,449,667 triangles in each of the
three possible edge orientations. The ten scan buffers matched byte
for byte at pitch 8, 2 and 64, and through the rear and reflection paths.
The level 4 comparison had zero holes and point-to-plane errors of 10.65,
56.16 and 89.80 mm at p50, p95 and p99. All 1,688,832 pairs in the
[grazing shadow replay](PARTITION.md#verification) matched byte for byte.
Vulkan validation passed on the 2160p sweep, scan and receiver replay.
