# A flight computer for a fast aircraft

The [XCSoar navigation chapter](https://download.xcsoar.org/releases/7.43/XCSoar-manual.pdf#page=43) informed the moving relief, variable ground track and short flight history. The visual design, mesh and code are original. No navigation software, airspace data, online tile service or flight planning dependency ships with the game. Like [multidirectional relief cartography](https://pubs.usgs.gov/imap/i2206/i2206_pamphlet.pdf), it adds cross illumination to describe slopes facing away from the principal light.

The map samples the same ten-metre survey and resident inland-water mask as the flight renderer. It omits geometric microrelief, buildings and traffic. A 512² RGBA8 tile has a constant north-up orientation, 20 m samples and a 10.24 km extent. The 3.6 km wide view rotates over it in a separate two-triangle batch. The furthest visible corner is under 3 km from the aircraft. A 1.2 km guard on each axis leaves spare texture for the footprint filter. Recentring in integral texel steps gives overlapping samples the same world location. The cache is local to the renderer. The camera, zoom, eye position and bank never enter its key.

The track recorder stores sixteen horizontal displacements at 125 m of arc length, skips zero-length observations and disconnects across rewinds, missing fixes and jumps. The aircraft symbol uses body orientation independently of velocity. The map can keep moving in a sideslip. The display is inside the bezel in the depth pipeline, is lit in scene space, and participates in the same focus and exposure path as the gauges. The trail is built from live observations and starts afresh on a seek.

Rebuild the directional visibility data after any change to the mount with `make build/pack-aircraftlight && build/pack-aircraftlight assets/aircraftlight.efa`. Check the corners and the existing gauge sightlines with `make build/cockpit && build/cockpit`. To inspect both views use

```sh
make -f Makefile -f research/aircraftlight/lab.mk build/aircraftlight-pilot
build/aircraftlight-pilot /tmp/wyvern- panel chart
```

Holding N temporarily targets the physical centre of the LCD. The solver iterates the actual glasses entrance pupil around the neck pivot to find an aim direction. The [measured head response](../rhythm/GLANCES.md) controls the turn, and the wheel's logarithmic zoom domain controls magnification. Flight and replay use their usual camera and pilot samples.

Reproduce an eight-second glance in a bank with

```sh
make -f Makefile -f research/engine/lab.mk build/chart-flight build/fly
build/chart-flight /tmp/chart.eft
build/fly --single --replay /tmp/chart.eft --film /tmp/chart.mp4 --size 1920x1080 --seconds 8 --fps 60
```
