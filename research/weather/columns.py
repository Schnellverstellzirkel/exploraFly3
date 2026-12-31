"""Numerical checks for the profile and angular approximations in sky.glsl."""
from math import cos, exp, fsum, pi, radians, sqrt

RADIUS, HEIGHT = 6371., .43


def smooth(a, b, x):
    s = min(1., max(0., (x - a) / (b - a)))
    return s * s * (3 - 2 * s)


def phase(mu, g, alpha):
    q = (1 - g) ** 2 + 2 * g * (1 - mu)
    return ((1 - g * g) / (4 * pi * q ** 1.5)
            * (1 + alpha * mu * mu) / (1 + alpha * (1 + 2 * g * g) / 3))


def boosted(mu):
    forward = smooth(.32, .92, mu) * (1 - .32 * smooth(.95, .998, mu))
    shoulder = max(0., (mu - .35) / .65)
    return (phase(mu, .80, 1) * (1 + 1.05 * forward)
            + .045 * shoulder ** 2 * (1 - .45 * smooth(.94, .998, mu)))


def droplets(mu):
    d = 5.5
    g = exp(-.0990567 / (d - 1.67154))
    gd = exp(-2.20679 / (d + 3.91029) - .428934)
    alpha = exp(3.62489 - 8.29288 / (d + 5.52825))
    weight = exp(-.599085 / (d - .641583) - .665888)
    return (1 - weight) * phase(mu, g, 0) + weight * phase(mu, gd, alpha)


def area(p, n=16384):
    # mu = 1 - 2u² places more samples at the peak.
    return (8 * pi / n) * fsum(u * p(1 - 2 * u * u)
                                for u in ((i + .5) / n for i in range(n)))


def half(h, mu):
    x = mu * sqrt(RADIUS / (2 * HEIGHT))
    a, b = 2 / sqrt(pi), 8 / pi - 2
    erfcx = (1 + x * (a + x * b)) / (1 + x * (2 * a + x * (2 + x * b * sqrt(pi))))
    return sqrt(.5 * pi * HEIGHT * RADIUS) * exp(-h / HEIGHT) * erfcx


def marine(h, mu):
    r = RADIUS + h
    k = sqrt(h * (RADIUS + r)) / r
    outgoing = half(h, abs(mu))
    if mu >= 0:
        return outgoing
    if mu < -k:
        s = sqrt((mu * mu - k * k) / (1 - k * k))
        return max(0., half(0., s) - outgoing)
    tangent = max(0., h - r * mu * mu / (1 + sqrt(1 - mu * mu)))
    return max(0., 2 * half(tangent, 0.) - outgoing)


def reference(h, mu, steps=4096):
    r = RADIUS + h
    k = sqrt(h * (RADIUS + r)) / r
    # Ground intersection or a chord exiting at 20 km (46 scale heights).
    if mu < -k:
        end = r * k * k / (-mu + sqrt(mu * mu - k * k))
    else:
        end = sqrt((r * mu) ** 2 + (20 - h) * (RADIUS + 20 + r)) - r * mu
    dt = end / steps
    return dt * fsum(exp((RADIUS - sqrt(r * r + t * (2 * r * mu + t))) / HEIGHT)
                     for t in ((i + .5) * dt for i in range(steps)))


if __name__ == "__main__":
    print(f"Phase areas, boosted {area(boosted):.6f}, wet {area(droplets):.6f}")
    assert abs(area(droplets) - 1) < 1e-5
    for theta in (0, 5, 15, 30, 45, 60, 90, 180):
        u = cos(radians(theta))
        print(f"{theta:3d}° P_old {boosted(u):.5f} P_wet {droplets(u):.5f}")
    errors = []
    for h in (.002, .09, .5, 1.5, 3., 6., 9.):
        k = sqrt(h * (2 * RADIUS + h)) / (RADIUS + h)
        rays = [-k + delta for delta in (-.01, -.001, -.00001, 0., .00001, .001, .01)]
        for mu in rays + [j / 128 for j in range(-128, 129)]:
            approx, expected = marine(h, mu), reference(h, mu)
            errors.append(abs(exp(-.007 * approx) - exp(-.007 * expected)))
    print(f"{len(errors)} rays, marine T MAE {sum(errors) / len(errors):.6f}, peak {max(errors):.6f}")
    assert max(errors) < .005
