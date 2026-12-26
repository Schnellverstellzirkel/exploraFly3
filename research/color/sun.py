"""Physical control cases for matched terrain. No photographs are accessed."""
import argparse
from math import asin, atan, atan2, cos, degrees, hypot, radians, sin, tan

# Inverse EPSG:25832 at the surveyed camera eyes. See README for the grid
# coordinates. Azimuth is in engine grid axes. The final entries are the
# reference light and weather at the start of this study.
SITES = {
    "olden": (61.77079044, 6.80546865, 193., 51., 0.),
    "vatn": (61.98086970, 6.90136894, 245., 49., .4),
    "tafjord": (62.11347829, 7.56200280, 220., 47., .4),
}
LIMIT = 23.44


def grid(view):
    lat, lon, *_ = SITES[view]
    # Spherical grid convergence at UTM 32N's central meridian.
    phi = radians(lat)
    gamma = atan(tan(radians(lon - 9.)) * sin(phi))
    return phi, gamma


def direction(view, declination, hour_angle):
    lat, gamma = grid(view)
    dec, h = radians(declination), radians(hour_angle)
    east = -cos(dec) * sin(h)
    north = cos(lat) * sin(dec) - sin(lat) * cos(dec) * cos(h)
    up = sin(lat) * sin(dec) + cos(lat) * cos(dec) * cos(h)
    return degrees(atan2(east, north) - gamma) % 360, degrees(asin(up))


def bounds(view, azimuth, elevation):
    phi, gamma = grid(view)
    az, el = radians(azimuth) + gamma, radians(elevation)
    a, b = sin(phi), cos(phi) * cos(az)
    implied = asin(a * sin(el) + b * cos(el))
    highest = asin(sin(radians(LIMIT)) / hypot(a, b)) - atan2(b, a)
    return degrees(implied), degrees(highest)


def nearest(view, azimuth, elevation):
    """Project a requested unit vector to Earth's feasible declinations."""
    phi, gamma = grid(view)
    az, el = radians(azimuth) + gamma, radians(elevation)
    east, north, up = sin(az)*cos(el), cos(az)*cos(el), sin(el)
    dec = asin(north*cos(phi) + up*sin(phi))
    # Keep the direction of the equatorial projection (hour angle).
    hour = atan2(-east, up*cos(phi) - north*sin(phi))
    return direction(view, max(-LIMIT, min(degrees(dec), LIMIT)), degrees(hour))


def controls(view, mode):
    _, _, ref_az, ref_el, cloud = SITES[view]
    yield ref_az, ref_el, cloud, 0
    if mode == "sun":
        _, highest = bounds(view, ref_az, ref_el)
        yield ref_az, highest, cloud, 0
        # The same two solar tracks for each view. Half-hour spacing.
        for declination in (18., LIMIT):
            for i in range(-9, 10):
                azi, alt = direction(view, declination, i*7.5)
                assert abs(bounds(view, azi, alt)[0] - declination) < 1.e-6
                yield azi, alt, cloud, 0
    elif mode == "nearest":
        azi, alt = nearest(view, ref_az, ref_el)
        yield azi, alt, cloud, 0
        yield azi, alt, 0., 0
    elif mode == "cloud":
        # Reference, clear sky and widely spaced advection phases.
        yield ref_az, ref_el, 0., 0
        for i in range(-8, 9):
            if i:
                yield ref_az, ref_el, .4, 600*i


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("region", nargs="?", choices=SITES)
    p.add_argument("--cases", choices=["cloud", "sun", "nearest"], default="sun")
    args = p.parse_args()
    if args.region:
        for record in controls(args.region, args.cases):
            print(*(f"{v:.8f}" for v in record))
    else:
        for view, (_, _, az, el, _) in SITES.items():
            implied, maximum = bounds(view, az, el)
            a, e = nearest(view, az, el)
            print(f"{view:8} {az:.0f}°/{el:.0f}°   convergence {degrees(grid(view)[1]):.2f}°  "
                  f"declination {implied:.2f}°  upper elevation {maximum:.2f}°  "
                  f"nearest {a:.4f}°/{e:.4f}°")
