#include "dwarf_birch.hpp"
#include <stdexcept>

namespace fly::branches::detail {
namespace {
struct Ink {
    uint8_t r = 128, g = 128, b = 128, a = 0;
};

using Tile = std::vector<Ink>;

uint8_t channel(double x) {
    return uint8_t(std::clamp(x + .5, 0., 255.));
}

Ink pigment(double brightness, double warm = 0) {
    double l = brightness * 127.5;
    return {channel(l * (1. + warm)), channel(l), channel(l * (1. - .54 * warm)), 255};
}

void over(Ink &dst, Ink ink, double alpha) {
    if (alpha >= 1.) {
        dst = ink;
    } else if (alpha > 0) {
        double a = alpha * 255;
        double b = dst.a * (1. - alpha);
        double t = a / (a + b);
        auto blend = [=](int l, int r) { return uint8_t(l + t * (r - l) + .5); };
        dst = {blend(dst.r, ink.r), blend(dst.g, ink.g), blend(dst.b, ink.b), channel(a + b)};
    }
}

// Normalized tile coordinates, origin on the stem at its attachment.
inline V3 pixel(V3 p) {
    return p * extent + V3{tileSize * .5 - .5, edge - .5};
}

template <class Paint> void rectangle(Tile &tile, V3 p, V3 end, double r, Paint paint) {
    int x0 = std::max(0, int(std::min(p.x, end.x) - r));
    int y0 = std::max(0, int(std::min(p.y, end.y) - r));
    int x1 = std::min(tileSize - 1, int(std::max(p.x, end.x) + r));
    int y1 = std::min(tileSize - 1, int(std::max(p.y, end.y) + r));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            paint(tile[y * tileSize + x], V3{x - p.x, y - p.y});
        }
    }
}

void line(Tile &tile, V3 start, V3 end, double radius, double taper, Ink ink) {
    V3 p = pixel(start), d = pixel(end) - p;
    double inv = 1. / std::max(1.e-10, norm2(d));
    rectangle(tile, p, p + d, radius + .5, [&](Ink &dst, V3 v) {
        double t = std::clamp(dot(v, d) * inv, 0., 1.);
        double size = radius * (1. - taper * t);
        double dist2 = norm2(v - t * d);
        if (dist2 < (size + .5) * (size + .5)) {
            over(dst, ink, std::min(2. * size, size + .5 - std::sqrt(dist2)));
        }
    });
}

void leaf(Tile &tile, V3 start, V3 end, double width, double light, double warm, bool rounded) {
    V3 p = pixel(start), d = pixel(end) - p;
    double inv = 1. / length(d);
    V3 side = cross(zenith, d) * inv;
    double radius = width * .5 * extent;
    rectangle(tile, p, p + d, radius + .5, [&](Ink &dst, V3 v) {
        double t = dot(v, d) * inv * inv;
        if (t <= 0. || t >= 1.) {
            return;
        }
        // Toothed triangular birch, or a more elliptical hardwood blade.
        double x = dot(side, v);
        double edgeRadius = radius * std::min(std::sqrt(4.5 * t), 1.28 * (1. - t));
        if (rounded) {
            edgeRadius = radius * std::sqrt(4. * t * (1. - t));
        }
        double tooth = 7. * t + .1 * x;
        double distance =
            edgeRadius - std::abs(x) - (rounded ? .16 : .7) * (tooth - std::floor(tooth));
        if (distance <= -.5) {
            return;
        }
        double vein = std::max(0., .8 - std::abs(x));
        double shade = 1. + .17 * vein + (x < 0 ? -.103 : .103);
        over(dst, pigment(light * shade, warm), .5 + distance);
    });
}

void foliage(Tile &tile, Species s, V3 a, V3 b, double gain, Random &rnd, bool hillCountry) {
    V3 dir = unit(b - a), side = cross(zenith, dir);
    if (s == birch || (hillCountry && s == pine)) {
        int count = 4 + int(22 * length(b - a));
        for (int j = 0; j < count; ++j) {
            double t = (j + rnd()) / count;
            double sign = j % 2 ? -1. : 1.;
            V3 base = a + t * (b - a);
            V3 d = unit(dir * (.38 + rnd()) + side * sign);
            V3 tap = base + .026 * d;
            line(tile, base, tap, .47, .28, pigment(.74, .55));
            double len = .074 + .055 * rnd();
            double width = len * (.42 + .47 * rnd());
            if (hillCountry) {
                width *= s == pine ? .66 : .83;
            }
            double light = gain * (.77 + .58 * rnd());
            double warm = .24 * rnd.signedUnit();
            leaf(tile, tap, tap + d * len, width, light, warm, hillCountry);
        }
        return;
    }
    // Project individual needles. Pine grows them in pairs, longer and
    // further towards the tip. Dimensions use a nominal 40 cm spray.
    bool paired = s == pine;
    int count = int((paired ? 310. : 570.) * length(b - a));
    for (int j = 0; j < count; ++j) {
        double t = (j + rnd()) / count;
        V3 base = a + t * (b - a);
        double reach = (paired ? .097 : .040) * (.78 + .45 * rnd());
        double depth = rnd.signedUnit();
        double inclination = (paired ? .74 : .53) + .21 * rnd.signedUnit();
        double spread = std::sqrt((1. - depth * depth) * (1. - inclination * inclination));
        spread *= rnd() < .5 ? 1. : -1.;
        for (int k = 0; k <= int(paired); ++k) {
            double light = gain * (.69 + .65 * rnd()) * (.83 + .34 * t);
            V3 tip = base + reach * (dir * inclination + side * (spread + .13 * rnd.signedUnit()));
            line(tile, base, tip, paired ? .52 : .44, .45, pigment(light, .09 * depth));
        }
    }
}

// Reduce the same opaque leaf surfaces that are instanced at close range.
// Per-subsample depth resolves both leaf order and holes in a spray. Keep
// the result independent of the lighting direction used for one flight.
template <bool directions = false> void projectShoot(Tile &tile, const Spray &plant) {
    constexpr int n = 2 * tileSize;

    struct Sample {
        float z = -1.e6f;
        Ink color{};
    };

    std::vector<Sample> samples(n * n);
    auto point = [](const BladePoint &v) {
        V3 q = v.projection();
        V3 p = pixel({q.x / Spray::width, q.y / Spray::lengthMM});
        return V3{2. * p.x + .5, 2. * p.y + .5, v.p.z};
    };
    for (size_t k = 0; k < plant.indices.size(); k += 3) {
        const auto &v = plant.vertices[plant.indices[k]];
        V3 a = point(v), b = point(plant.vertices[plant.indices[k + 1]]),
           c = point(plant.vertices[plant.indices[k + 2]]);
        auto low = [](double i, double j, double l) {
            return std::max(0, int(std::ceil(std::min({i, j, l}))));
        };
        auto high = [](double i, double j, double l) {
            return std::min(n - 1, int(std::floor(std::max({i, j, l}))));
        };
        int x0 = low(a.x, b.x, c.x), x1 = high(a.x, b.x, c.x);
        int y0 = low(a.y, b.y, c.y), y1 = high(a.y, b.y, c.y);
        V3 u = b - a, w = c - a;
        double det = u.x * w.y - u.y * w.x;
        if (std::abs(det) < 1.e-10) {
            continue;
        }
        Ink color = pigment(std::abs(v.light), v.warm);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                double l = ((x - a.x) * w.y - (y - a.y) * w.x) / det;
                double m = ((y - a.y) * u.x - (x - a.x) * u.y) / det;
                if (l < 0. || m < 0. || l + m > 1.) {
                    continue;
                }
                double z = a.z + l * u.z + m * w.z;
                Sample &p = samples[y * n + x];
                if (z > p.z) {
                    if constexpr (directions) {
                        // Fold onto the viewed hemisphere. Lambert's equal-area
                        // disc reaches the rim only for edge-on leaves.
                        auto n0 = v.normal;
                        auto n1 = plant.vertices[plant.indices[k + 1]].normal;
                        auto n2 = plant.vertices[plant.indices[k + 2]].normal;
                        auto axis = unit(n0 + l * (n1 - n0) + m * (n2 - n0), zenith);
                        double weight =
                            std::copysign(127.5 / std::sqrt(1. + std::abs(axis.z)), axis.z);
                        p = {float(z),
                             {channel(127.5 + weight * axis.x), channel(127.5 + weight * axis.y),
                              channel(v.light > 0. ? v.light * 127.5 : 37.), 255}};
                    } else {
                        p = {float(z), color};
                    }
                }
            }
        }
    }
    for (int y = 0; y < tileSize; y++) {
        for (int x = 0; x < tileSize; x++) {
            unsigned sum = 0, r = 0, g = 0, b = 0;
            for (int i : {0, 1, n, n + 1}) {
                Ink c = samples[(2 * y) * n + 2 * x + i].color;
                if (c.a) {
                    sum++;
                    r += c.r;
                    g += c.g;
                    b += c.b;
                }
            }
            if (sum) {
                tile[y * tileSize + x] = {
                    uint8_t((r + sum / 2) / sum), uint8_t((g + sum / 2) / sum),
                    uint8_t((b + sum / 2) / sum), uint8_t((sum * 255 + 2) / 4)};
            }
        }
    }
}

void terminal(Tile &tile, Species s, int which, bool hillCountry) {
    if (!hillCountry) {
        Spray plant;
        plant.grow(s, which);
        projectShoot(tile, plant);
        return;
    }
    Random rnd{0x74f3003u + uint32_t(spray(s, which)) * 0x126ad1u};
    Ink wood = pigment(.64, .79);
    V3 tip{.016 * rnd.signedUnit(), s == spruce ? .95 : .87};
    line(tile, {}, tip, 2.2, .82, wood);
    int count = s == spruce ? 14 : 9;
    for (int j = 0; j < count; ++j) {
        double f = j / double(count);
        double t = .058 + .67 * f + .04 * rnd.signedUnit();
        V3 start = t * tip;
        double x = (s == spruce ? .43 : .348) * (1. - .59 * f * f) * (.73 + .33 * rnd());
        double y = t + (.29 - .119 * f) * (.82 + .44 * rnd());
        V3 end{j % 2 ? x : -x, y};
        double gain = (.82 + .35 * f) * (1. + .12 * rnd.signedUnit());
        line(tile, start, end, 1.24, .69, wood);
        if (s == spruce) {
            for (double u : {.39, .70}) {
                V3 branch = start + (end - start) * u;
                V3 bud = branch + .125 * unit(north + .24 * unit(end - start));
                line(tile, branch, bud, .71, .61, wood);
                foliage(tile, s, branch, bud, gain, rnd, hillCountry);
            }
        }
        foliage(tile, s, start + (s == pine && !hillCountry ? .32 : .04) * (end - start), end, gain,
                rnd, hillCountry);
    }
    foliage(tile, s, tip * .66, tip, 1.14, rnd, hillCountry);
}

// Orthographically project one lower-order spray into its parent. The
// smaller branch's attachment, orientation and extent are shared with
// the geometric version. This is a startup bake, never a camera billboard.
void stamp(Tile &tile, const Tile &src, Offshoot o) {
    V3 p = pixel({0., o.start}), axis = pixel({o.x, o.y}) - p;
    V3 up = axis / norm2(axis), side = cross(unit(axis), zenith);
    rectangle(tile, p, p + axis, o.width * extent * .5, [&](Ink &dst, V3 v) {
        double u = dot(side, v) / o.width;
        double t = dot(up, v);
        if (std::abs(u) >= extent * .5 || t < 0. || t >= 1.) {
            return;
        }
        int x = int(u + tileSize * .5), y = int(t * extent + edge);
        Ink srcPixel = src[y * tileSize + x];
        over(dst, srcPixel, srcPixel.a / 255.);
    });
}

uint32_t mixBits(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

// Wrap on integer cell boundaries so trunk strips join at the back seam.
double noise(double x, double y, int nx, int ny) {
    x *= nx;
    y *= ny;
    int i = int(std::floor(x)), j = int(std::floor(y));
    auto at = [=](int a, int b) {
        return double(mixBits((uint32_t(a) & (nx - 1)) + (uint32_t(b) & (ny - 1)) * 257u));
    };
    x -= i;
    y -= j;
    double a = at(i, j) * (1 - x) + at(i + 1, j) * x;
    double b = at(i, j + 1) * (1 - x) + at(i + 1, j + 1) * x;
    return (a * (1 - y) + b * y) * (1. / 2147483648.) - 1.;
}

void stem(Tile &tile, int species) {
    for (int j = 0; j < tileSize; ++j) {
        for (int i = 0; i < tileSize; ++i) {
            double u = (i - edge + .5) / extent, v = (j - edge + .5) / extent;
            double grain = noise(u, v, 128, 128), broad = noise(u, v, 8, 4);
            double x = u + .015 * broad + .005 * noise(u, v, 16, 16);
            double y = v + .005 * broad + .003 * grain;
            double scale = noise(x, y, 16, 8), fine = noise(x, y, 64, 32);
            double value, warmth;
            if (species == birch) {
                double lenticel = noise(x, y, 16, 128);
                double black = std::clamp((lenticel - .42 + .24 * broad) * 5., 0., 1.);
                double patches = std::clamp(-5. * (scale + .55 + .17 * fine), 0., 1.);
                value = 1.08 + .10 * grain + .14 * lenticel - .82 * std::max(black, patches);
                warmth = .045 * fine;
            } else {
                double groove = std::max(0., 1. - 8. * std::abs(scale + .12 * fine));
                double flakes = std::max(0., 1. - 9. * std::abs(fine + .16 * grain));
                value = 1.17 + .29 * scale + .28 * fine + .24 * grain - .76 * groove - .41 * flakes;
                warmth = (species == pine ? .22 : .103) * broad;
            }
            tile[j * tileSize + i] = pigment(value, warmth);
        }
    }
}

int halfResolution(Tile &tile, int n, int height) {
    // Alpha-weighted color filtering prevents the empty area brightening
    // or darkening the branch. Always reduce the unmodified coverage.
    for (int y = 0; y < height; y += 2) {
        for (int x = 0; x < n; x += 2) {
            int p = y * n + x;
            int r = 0, g = 0, b = 0, a = 0;
            for (int k : {p, p + 1, p + n, p + n + 1}) {
                Ink c = tile[k];
                r += c.r * c.a;
                g += c.g * c.a;
                b += c.b * c.a;
                a += c.a;
            }
            Ink p2;
            if (a) {
                p2 = {uint8_t((r + a / 2) / a), uint8_t((g + a / 2) / a), uint8_t((b + a / 2) / a),
                      uint8_t((a + 2) / 4)};
            }
            tile[(y / 2) * (n / 2) + x / 2] = p2;
        }
    }
    return n / 2;
}

double quantile(const Tile &tile, int n, int height, double cover) {
    // Invert the bilinear alpha distribution once instead of repeatedly
    // rethresholding. Four quarter-texel samples per cell, integer weights.
    int counts[4081]{};
    int steps = n <= 16 ? 8 : 2;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < n; ++x) {
            int i = y * n + x;
            int a = tile[i].a, b = x + 1 < n ? tile[i + 1].a : 0;
            int c = y + 1 < height ? tile[i + n].a : 0;
            int d = y + 1 < height && x + 1 < n ? tile[i + n + 1].a : 0;
            if (steps == 2) {
                counts[a * 9 + b * 3 + c * 3 + d]++;
                counts[b * 9 + a * 3 + d * 3 + c]++;
                counts[c * 9 + d * 3 + a * 3 + b]++;
                counts[d * 9 + c * 3 + b * 3 + a]++;
            } else {
                for (int v = 1; v < 16; v += 2) {
                    int left = (16 - v) * a + v * c, right = (16 - v) * b + v * d;
                    for (int u = 1; u < 16; u += 2) {
                        counts[((16 - u) * left + u * right + 8) >> 4]++;
                    }
                }
            }
        }
    }
    int want = int(steps * steps * n * height * cover + .5);
    int threshold = 4080;
    while (threshold && (want -= counts[threshold]) > 0) {
        --threshold;
    }
    return std::clamp(threshold / 16., 8., 247.);
}

// Along one row of a bilinear texture we can find the outermost passing
// fragment by intersecting the outer texel pair with the threshold. A
// filtered value between rows/mips is bounded by the union of their masks.
void contour(const Tile &tile, int n, int y, const uint8_t alpha[256], Mask &mask) {
    auto row = tile.data() + n * y;
    double width = 0.;
    for (int sign : {-1, 1}) {
        int x = sign > 0 ? n - 1 : 0;
        int outer = 0;
        for (int i = 0; i < n / 2; ++i, x -= sign) {
            int a = alpha[row[x].a];
            if (a >= 128) {
                double offset = (a - 127.5) / (a - outer);
                width = std::max(width, n * .5 - .5 - i + offset);
                break;
            }
            outer = a;
        }
    }
    if (width <= 0.) {
        return;
    }
    double active = n * (double(extent) / tileSize);
    double bound = std::min(.5, width / active + .002);
    mask.half = std::max(mask.half, bound);
    // A six-vertex patch uses two trapezoids. One extra row of support
    // encloses interpolation, including anisotropic branch projections.
    double dist = std::min(.5, (std::abs(y + .5 - n * .5) + 1.) / active);
    double &end = y < n / 2 ? mask.root : mask.tip;
    end = std::max(end, .5 - (.5 - bound) / (2. * dist));
}

Mask exportTile(Library &lib, Tile &tile, int id) {
    Mask mask{};
    // RMS distance from the tile centre, weighted by foliage occupancy.
    // These are also suitable sampling points for the two-sided light bake.
    double area = 0.;
    for (int y = 0; y < tileSize; ++y) {
        double dy = y + .5 - tileSize * .5;
        for (int x = 0; x < tileSize; ++x) {
            double dx = x + .5 - tileSize * .5;
            double alpha = tile[y * tileSize + x].a;
            area += alpha;
            mask.probeWidth += alpha * dx * dx;
            mask.probeLength += alpha * dy * dy;
        }
    }
    mask.probeWidth = std::sqrt(mask.probeWidth / area) / extent;
    mask.probeLength = 2. * std::sqrt(mask.probeLength / area) / extent;
    area /= 255. * tileSize * tileSize;
    int offset = 0, n = tileSize;
    for (int mip = 0; mip < Library::mips; ++mip) {
        int width = Library::width >> mip;
        double pivot = id >= 12 && id < 15 ? 127.5 : quantile(tile, n, n, area);
        // Keep the transfer affine, so it commutes with bilinear filtering.
        double scale = 127.5 / std::max(pivot, 255. - pivot);
        uint8_t alpha[256];
        for (int i = 0; i < 256; ++i) {
            alpha[i] = channel(127.5 + (i - pivot) * scale);
        }
        for (int y = 0; y < n; ++y) {
            if (id < 12) {
                contour(tile, n, y, alpha, mask);
            }
            int out = 4 * (offset + ((id >> 2) * n + y) * width + (id & 3) * n);
            for (int x = 0; x < n; ++x) {
                Ink c = tile[y * n + x];
                lib.atlas[out++] = c.r;
                lib.atlas[out++] = c.g;
                lib.atlas[out++] = c.b;
                lib.atlas[out++] = alpha[c.a];
            }
        }
        offset += width * width;
        if (mip + 1 < Library::mips) {
            n = halfResolution(tile, n, n);
        }
    }
    mask.coverage = id >= 12 ? 1. : area * (tileSize * tileSize) / (extent * extent);
    return mask;
}
} // namespace

TuftMap::TuftMap() {
    int size = 0;
    for (int i = 0; i < mips; ++i) {
        size += 4 * (width >> i) * (height >> i);
    }
    pixels.resize(size);
}

void TuftMap::reduce(Spray &spray, Species species, Spray &near, Spray &far) {
    const bool paired = species == pine;
    Tile tile;
    for (auto twig : spray.twigs) {
        near.stem(twig.a, twig.b, twig.root, twig.tip);
        if (twig.first == twig.end) {
            far.stem(twig.a, twig.b, twig.root, twig.tip);
            continue;
        }
        V3 axis = unit(twig.b - twig.a);
        V3 u = unit(cross(axis, zenith)), v = cross(axis, u);
        // A section meets the twig along its entire axis. Project parallel
        // to the atlas Z axis so that both levels share their XY silhouette.
        // Store each strand's missing depth to recover it at the next level.
        V3 along = cross(zenith, u);
        double run = dot(axis, along);
        for (int k : {-1, 1, 0}) {
            auto &lod = k ? near : far;
            const int w = k ? 128 : 64, h = paired ? 3 * w / 4 : w / 4;
            tile.resize(w * h);
            V3 side = u + (.86 * k) * zenith;
            auto include = [&](const BladePoint &p) {
                return !k || (dot(u, p.radial) * dot(v, p.radial) < 0.) == (k > 0);
            };
            double start = 0., reach = 0., radius = 0.;
            for (size_t j = twig.first; j < twig.end; ++j) {
                auto &q = spray.vertices[j];
                if (include(q)) {
                    V3 p = q.projection() - twig.a;
                    double t = dot(along, p) / run, x = dot(u, p);
                    if (k) {
                        q.lift = p.z - t * axis.z - x * side.z;
                    }
                    start = std::min(start, t);
                    reach = std::max(reach, t);
                    radius = std::max(radius, std::abs(x));
                }
            }
            start -= 1.;
            reach += 1. - start;
            radius += 1.;
            double sx = (w - 4.) / (reach * run), sy = (h - 4.) / (2. * radius);
            auto texel = [&](V3 p) {
                return V3{1.5 + sx * (dot(along, p - twig.a) - run * start),
                          .5 * (h - 1) + sy * dot(u, p - twig.a)};
            };
            std::fill(tile.begin(), tile.end(), Ink{});
            for (size_t j = twig.first; j < twig.end; j += paired ? 6 : 4) {
                if (!include(spray.vertices[j])) {
                    continue;
                }
                for (size_t l = j; l < j + (paired ? 4 : 2); l += 2) {
                    const auto &a = spray.vertices[l], &b = spray.vertices[l + 2];
                    V3 p = texel(a.p), q = texel(b.p), d = q - p;
                    double inv = 1. / std::max(1.e-10, norm2(d));
                    // Transverse projection of a circle into this texel grid.
                    double scale = std::hypot(sx * d.y, sy * d.x) * std::sqrt(inv);
                    double margin = -scale * std::min(a.side, b.side) + .5;
                    int x0 = std::max(0, int(std::min(p.x, q.x) - margin));
                    int y0 = std::max(0, int(std::min(p.y, q.y) - margin));
                    int x1 = std::min(w - 1, int(std::max(p.x, q.x) + margin));
                    int y1 = std::min(h - 1, int(std::max(p.y, q.y) + margin));
                    // Tangents point toward the bud. Two transverse
                    // components suffice, leaving blue for pigment.
                    Ink ink{channel(127.5 * (1. + dot(b.normal, u))),
                            channel(127.5 * (1. + dot(b.normal, v))),
                            channel(127.5 * a.light), 255};
                    for (int y = y0; y <= y1; ++y) {
                        for (int x = x0; x <= x1; ++x) {
                            V3 delta{x - p.x, y - p.y};
                            double t = std::clamp(dot(delta, d) * inv, 0., 1.);
                            double r = -scale * std::lerp(a.side, b.side, t);
                            double alpha = std::min(2. * r, .5 + r - length(delta - t * d));
                            if (alpha <= 0.) {
                                continue;
                            }
                            over(tile[y * w + x], ink, alpha);
                        }
                    }
                }
            }
            constexpr int edges[]{0, spruceHeight, fullHeight, farSpruce, height};
            int band = species + (k ? 0 : 2);
            int index = count[band]++;
            int x0 = (index % (width / w)) * w;
            int y0 = (index / (width / w)) * h + edges[band];
            if (y0 + h > edges[band + 1]) {
                throw std::runtime_error("Terminal tuft atlas full");
            }
            int area = 0;
            for (auto &p : tile) {
                area += p.a;
            }
            double cover = area / (255. * w * h);
            int offset = 0;
            for (int level = 0; level < mips; ++level) {
                int nx = w >> level, ny = h >> level, stride = width >> level;
                // Sheets of one tuft share an axis. Their independently
                // filtered masks overlap more at lower resolutions. Match
                // the union back to the full sprig's projected cover.
                double target = cover * (k ? 1. + (level + .25) * (paired ? .060 : .137)
                                           : paired ? .95 : .914);
                double pivot = quantile(tile, nx, ny, target);
                double gain = 127.5 / std::max(pivot, 255. - pivot);
                for (int y = 0; y < ny; ++y) {
                    int dst = 4 * (offset + ((y0 >> level) + y) * stride + (x0 >> level));
                    for (int x = 0; x < nx; ++x) {
                        auto c = tile[y * nx + x];
                        pixels[dst++] = c.r;
                        pixels[dst++] = c.g;
                        pixels[dst++] = c.b;
                        pixels[dst++] = channel(127.5 + gain * (c.a - pivot));
                    }
                }
                offset += stride * (height >> level);
                if (level + 1 < mips) {
                    halfResolution(tile, nx, ny);
                }
            }
            unsigned first = unsigned(lod.vertices.size());
            for (double t : {0., 1.}) {
                for (double x : {-1., 1.}) {
                    V3 p = twig.a + (start + t * reach) * axis + x * radius * side;
                    double tx = (x0 + 2 + t * (w - 4)) / width;
                    double ty = (y0 + .5 * h + x * (.5 * h - 2)) / height;
                    lod.vertices.push_back({p, axis, 1., 0., tx, ty, {}, x * radius * side.z});
                }
            }
            lod.join(first, first + 1, first + 2);
            lod.join(first + 2, first + 1, first + 3);
        }
    }
}

Cover makeAtlas(Library &lib, Habitat habitat) {
    int bytes = 0;
    for (int i = 0; i < Library::mips; ++i) {
        bytes += 4 * (Library::width * Library::width >> (2 * i));
    }
    lib.atlas.resize(bytes);
    Cover coverage{};
    std::array<Tile, 4> row;
    for (auto &tile : row) {
        tile.resize(tileSize * tileSize);
    }
    for (auto s : {spruce, pine, birch}) {
        for (auto &tile : row) {
            std::fill(tile.begin(), tile.end(), Ink{});
        }
        terminal(row[0], s, 0, habitat == Habitat::hillCountry);
        terminal(row[1], s, 1, habitat == Habitat::hillCountry);
        for (int col : {2, 3}) {
            line(row[col], {}, {0., .92}, col == 2 ? 1.82 : 2.1, .84, pigment(.72, .9));
        }
        for (auto o : sprigs(s)) {
            stamp(row[2], row[o.tile & 3], o);
        }
        for (auto o : fans(s)) {
            stamp(row[3], row[2], o);
        }
        for (int k = 0; k < 4; ++k) {
            coverage[spray(s, k)] = exportTile(lib, row[k], spray(s, k));
        }
        stem(row[0], habitat == Habitat::hillCountry && s == birch ? pine : s);
        coverage[bark(s)] = exportTile(lib, row[0], bark(s));
    }
    if (habitat != Habitat::hillCountry) {
        std::fill(row[0].begin(), row[0].end(), Ink{});
        projectShoot<true>(row[0], dwarfBirch());
        exportTile(lib, row[0], 15);
    }
    return coverage;
}
} // namespace fly::branches::detail
