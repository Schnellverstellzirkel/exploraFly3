# exploraFly3

A free-flight game about a swift, birdlike glider, wind and striking landscapes.

## Step 1.1 · Express two points in an empty 3D world

**Can we tell two points a millimetre apart, even 100 km from the origin?**
This is a numerical experiment. There is no movement, aircraft, terrain or
renderer in this step.

- Give both points coordinates in the same frame and units.
- Subtract one point from the other to get a displacement.
- Compare that result with the known displacement after changing the origin.
- Measure the precision lost and the bytes needed for each representation.

### Working hypothesis

An empty world needs a convention for describing locations. It costs no
storage per kilometre. A point has a position in a frame. Subtracting two
points in that frame gives a displacement.

```text
Point<F>     = (x, y, z) in metres, relative to frame F
Delta<F>     = (dx, dy, dz) in metres, along the axes of F
Point<F> − Point<F>  → Delta<F>
Point<F> + Delta<F>  → Point<F>
```

For the first comparison, keep individual world positions in three 64-bit
floats. Subtract them before converting the displacement to a smaller type.
At 100 km, rounding both points first erased the gap in 87.2% of the tested
placements. Changing the origin after rounding cannot recover the lost bits.

For large collections of stored points, [the 12-byte reader](scan.md)
beat three doubles on this laptop while returning the same positions as the
original decoder. At 2,097,152 scattered points it delivered 1.56–1.62×
the throughput with double output. At 4,096 scattered points doubles won.

[Evidence and tests](README.md) ·
[The 12-byte error bound](bound.md) ·
[CPU results and exactness checks](scan.md)

The engine language, geometry representation, world size and shape remain
open. The C++ programs in the research folder are standalone numerical probes.
