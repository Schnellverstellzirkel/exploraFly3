#include "detect.hpp"
#include <numbers>

namespace treetops {
Input::Input() {
    const char *names[] = {"assets/olden.efh"};
    field.load(names, 1);
    colour.read(field);
}

namespace {
constexpr int pad = 32, side = block + 2 * pad;
constexpr int ring[] = {-side - 1, -side, -side + 1, -1, 1, side - 1, side, side + 1};

struct Pixel {
    float ground, height, filtered;
    float cost = 1e5f;
    int owner = -1;

    float absolute() const { return ground + height; }
};

struct Peak {
    float x, y, top, height, prior;
    float area{}, edge{};
};

float square(float v) {
    return v * v;
}

float radius(float h) {
    return .6f + .08f * h;
} // Pitkänen et al., Finnish boreal stand.

float offset(float a, float b, float c) {
    float curvature = 2 * b - a - c;
    return curvature > 1e-4f ? std::clamp(.5f * (c - a) / curvature, -.5f, .5f) : 0;
}

float interpolate(const Pixel *p, float x, float y) {
    int u = x > 0 ? 1 : -1, v = y > 0 ? side : -side;
    float a = std::abs(x), b = std::abs(y);
    auto row = [&](int i) { return p[i].ground + a * (p[i + u].ground - p[i].ground); };
    return row(0) + b * (row(v) - row(0));
}

float grade2(const Pixel *p) {
    return (square(p[2].ground - p[-2].ground) + square(p[2 * side].ground - p[-2 * side].ground)) *
           .0625f;
}

// A held surface sample is replaced only from the four measured cardinal neighbours.
// None of those neighbours can be withheld on the same staggered lattice.
float surface(const source::Canopy &c, int x, int y, bool holdout) {
    constexpr int n = source::N;
    int i = x + y * n;
    if (!holdout || !withheld(x, y)) {
        return c.cover[i];
    }
    if (x == 0 || y == 0 || x == n - 1 || y == n - 1) {
        return 0;
    }
    float a = c.cover[i - 1], b = c.cover[i + 1], d = c.cover[i - n], e = c.cover[i + n];
    return .25f * (a + b + d + e);
}

// Count broad, smooth patches by testing opposed second differences in the
// absolute surface, independent of the direction of the roof ridge.
bool flat(const Pixel *p) {
    int planes = 0;
    for (int y = -2; y <= 2; y++) {
        for (int x = -2; x <= 2; x++) {
            auto q = p + x + y * side;
            if (q->height < 2) {
                continue;
            }
            float z = 2 * q->absolute();
            auto bend = [&](int s) { return std::abs(q[s].absolute() + q[-s].absolute() - z); };
            planes += bend(1) < .22f && bend(side) < .22f && bend(side + 1) < .33f &&
                      bend(side - 1) < .33f;
        }
    }
    return planes >= 4;
}

bool supported(const Pixel *p, float h) {
    int support = 0;
    for (int k : ring) {
        support += p[k].height >= .35f * h && p[k].absolute() >= p->absolute() - .6f * h;
    }
    return support >= 3;
}

// At a strict summit the highest measurement can miss the tip of a
// pointed crown. Compare a cone with a paraboloid on the same supported
// ring. Accept the sharper reconstruction only on low-residual evidence.
float summit(const Pixel *p, float dx, float dy, float fallback) {
    struct Fit {
        float mean, residual;
    };

    float n = 0, r = 0, r2 = 0, r4 = 0, z = 0, z2 = 0, zr = 0, zr2 = 0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const auto &q = p[x + y * side];
            float v = q.absolute() - p->absolute();
            if (v > 0) {
                return fallback;
            }
            if (q.height < 1 || v < -.65f * p->height) {
                continue;
            }
            float d2 = square(x - dx) + square(y - dy), d = std::sqrt(d2);
            n += 1;
            r += d;
            r2 += d2;
            r4 += d2 * d2;
            z += v;
            z2 += v * v;
            zr += v * d;
            zr2 += v * d2;
        }
    }
    if (n < 5) {
        return fallback;
    }
    float total = n * z2 - z * z;
    auto fit = [&](float a, float aa, float az) {
        float cross = n * az - a * z, slope = cross / std::max(.0001f, n * aa - a * a);
        return Fit{(z - slope * a) / n, total - slope * cross};
    };
    auto cone = fit(r, r2, zr), dome = fit(r2, r4, zr2);
    if (cone.residual < .15f * total && cone.residual < .9f * dome.residual) {
        return std::max(fallback, std::min(.2f * p->height, cone.mean));
    }
    return fallback;
}

void segment(std::vector<Pixel> &raster, std::vector<Peak> &peaks) {
    // Height-constrained, weighted Voronoi cells. Restrict the search to
    // plausible radii, and prefer surface heights near each crown's top.
    for (size_t i = 0; i < peaks.size(); ++i) {
        auto &t = peaks[i];
        float maxR = std::min(6.f, 1.8f * t.prior + .4f);
        int x0 = int(t.x - maxR), x1 = int(t.x + maxR), y0 = int(t.y - maxR), y1 = int(t.y + maxR);
        for (int y = std::max(y0, 0); y <= std::min(y1, side - 1); ++y) {
            for (int x = std::max(x0, 0); x <= std::min(x1, side - 1); ++x) {
                auto &p = raster[x + y * side];
                if (p.height < 2) {
                    continue;
                }
                float r2 = square(x - t.x) + square(y - t.y);
                if (r2 > square(maxR)) {
                    continue;
                }
                float dz = p.absolute() - t.top;
                if (dz < -.85f * t.height || dz > .15f * t.height + 1) {
                    continue;
                }
                float cost = r2 / square(t.prior) + square(dz / (.6f * t.height + 1));
                if (cost < p.cost) {
                    p.cost = cost;
                    p.owner = int(i);
                }
            }
        }
    }
    for (int y = 1; y < side - 1; y++) {
        for (int x = 1; x < side - 1; x++) {
            auto &p = raster[x + y * side];
            if (p.owner < 0) {
                continue;
            }
            auto &t = peaks[p.owner];
            float area = source::smooth(2, 5, p.height);
            t.area += area;
            int other = 0;
            for (int k : ring) {
                int id = (&p)[k].owner;
                other += id >= 0 && id != p.owner;
            }
            t.edge += area * other * .125f;
        }
    }
}
} // namespace

std::vector<Crown> detect(const Input &data, int x0, int y0, Method method, bool holdout) {
    constexpr int n = source::N;
    const auto &c = data.map;
    std::vector<Pixel> raster(side * side);
    auto coord = [](int origin, int v) { return std::clamp(origin + v - pad, 0, n - 1); };
    for (int y = 0; y < side; y++) {
        for (int x = 0; x < side; x++) {
            int a = coord(x0, x), b = coord(y0, y);
            auto &p = raster[x + y * side];
            p.ground = c.ground[a + b * n];
            p.height = surface(c, a, b, holdout);
        }
    }
    std::vector<Peak> peaks;
    peaks.reserve(5000);
    if (method == Method::envelope) {
        // Keep an absolute DSM local maximum ahead of a similarly high
        // shoulder. Signed ring differences cancel a locally planar tilt. A
        // shoulder is important when an upslope crown hides a lower maximum.
        struct Candidate {
            float score;
            int cell;
        };

        std::vector<Candidate> candidates;
        for (int y = 6; y < side - 6; y++) {
            for (int x = 6; x < side - 6; x++) {
                int a = x0 + x - pad, b = y0 + y - pad;
                auto p = raster.data() + x + y * side;
                float h = p->height;
                if (a < 3 || a >= n - 3 || b < 3 || b >= n - 3 || h < 3.5f || h > 40.f ||
                    p->ground < sea || p->ground > sea + 1000) {
                    continue;
                }
                if (grade2(p) > square(1.75f) || data.ndvi(a, b) < .45f || !supported(p, h)) {
                    continue;
                }
                float center = p->absolute(), near = 0, far = 0;
                int higher = 0;
                for (int k : ring) {
                    near += p[k].absolute();
                    far += p[2 * k].absolute();
                    higher += p[k].absolute() > center;
                }
                float lap = center - near * .125f, shoulder = center - far * .125f;
                if (higher > 4 || lap < -.10f * h) {
                    continue;
                }
                float score = h + 1.4f * lap + .5f * shoulder + (higher == 0 ? h : 0);
                candidates.push_back({score, x + y * side});
            }
        }
        std::sort(candidates.begin(), candidates.end(), [](auto a, auto b) {
            return a.score != b.score ? a.score > b.score : a.cell < b.cell;
        });
        for (auto item : candidates) {
            int i = item.cell, x = i % side, y = i / side;
            auto p = raster.data() + i;
            if (p->owner >= 0 || flat(p)) {
                continue;
            }
            int a = x0 + x - pad, b = y0 + y - pad;
            float top = p->absolute();
            // Damped parabolic subpixel fit. A linear ramp must never move
            // the inferred top beyond the cell that supplied its evidence.
            auto refine = [&](int k) {
                float gradient = p[k].absolute() - p[-k].absolute(),
                      curvature = 2 * top - p[k].absolute() - p[-k].absolute();
                return .5f * gradient / std::sqrt(.25f + square(gradient) + square(curvature));
            };
            auto bin = [](float d) {
                return (std::clamp(int(8 + d * 16), 0, 15) + .5f) / 16 - .5f;
            };
            float dx = bin(refine(1)), dy = bin(refine(side));
            float correction = .25f * (dx * (p[1].absolute() - p[-1].absolute()) +
                                       dy * (p[side].absolute() - p[-side].absolute()));
            top += summit(p, dx, dy, std::min(.075f * p->height, correction));
            float base = interpolate(p, dx, dy);
            float h = top - base, ground = base - sea;
            if (h < 3.5f || h > 40.f || h > std::max(8.f, 65.f - .065f * ground)) {
                continue;
            }
            float floor = data.field.elevation(west + a + .5f + dx, south + b + .5f + dy);
            if (floor <= 0 || std::abs(floor - ground) > 4) {
                continue;
            }
            // Variable-width suppression based on both candidates' expected
            // radii. Use the same physical scale in dense and open stands.
            constexpr float spacing = .6f;
            float r = radius(h);
            float guard = 1.75f * r;
            int limit = int(std::ceil(std::max(.8f + spacing * (r + radius(40)), guard) + .5f));
            for (int v = std::max(-limit, -y); v <= std::min(limit, side - y - 1); ++v) {
                for (int u = std::max(-limit, -x); u <= std::min(limit, side - x - 1); ++u) {
                    auto &q = p[v * side + u];
                    float dist2 = square(u - dx) + square(v - dy);
                    float interval = .8f + spacing * (r + radius(q.height));
                    // A lower sample still inside the shoulder of a dominant crown
                    // should not spawn another tree on its descending flank.
                    if (top - q.absolute() > .15f * h) {
                        interval = std::max(interval, guard);
                    }
                    if (dist2 < square(interval)) {
                        q.owner = 1;
                    }
                }
            }
            peaks.push_back({x + dx, y + dy, top, h, r});
        }
        for (auto &p : raster) {
            p.owner = -1;
        }
    } else {
        bool fixed = method == Method::fixed;
        bool normalized = fixed || method == Method::variable;
        for (int y = 1; y < side - 1; y++) {
            for (int x = 1; x < side - 1; x++) {
                auto p = raster.data() + x + y * side;
                if (normalized) {
                    p->filtered = p->height;
                    continue;
                }
                // Filter elevations before subtracting terrain to avoid downhill
                // displacement of broad tops. The 3x3 blur uses the outer product
                // of [a,1,a], with stronger smoothing in taller stands.
                float a = .20f + .26f * source::smooth(4, 24, p->height);
                auto row = [&](int d) {
                    return p[d].absolute() + a * (p[d - 1].absolute() + p[d + 1].absolute());
                };
                p->filtered = (row(0) + a * (row(side) + row(-side))) / square(1 + 2 * a);
            }
        }
        for (int y = 6; y < side - 6; y++) {
            for (int x = 6; x < side - 6; x++) {
                int a = x0 + x - pad, b = y0 + y - pad;
                if (a < 2 || a >= n - 2 || b < 2 || b >= n - 2) {
                    continue;
                }
                const Pixel *p = raster.data() + x + y * side;
                if (p->height < 3 || p->ground < sea || p->ground > sea + 1000) {
                    continue;
                }
                bool maximum = true;
                for (int k : ring) {
                    if (p[k].filtered > p->filtered || (k < 0 && p[k].filtered == p->filtered)) {
                        maximum = false;
                        break;
                    }
                }
                if (!maximum) {
                    continue;
                }
                float r = fixed ? 2.f : std::max(1.5f, 1.1f * radius(p->height));
                int d = int(r);
                for (int v = -d; maximum && v <= d; ++v) {
                    for (int u = -d; u <= d; ++u) {
                        if ((fixed || u * u + v * v <= r * r) &&
                            p[u + v * side].filtered > p->filtered) {
                            maximum = false;
                            break;
                        }
                    }
                }
                if (!maximum || grade2(p) > square(1.75f) || data.ndvi(a, b) < .45f ||
                    !supported(p, p->height) || flat(p)) {
                    continue;
                }
                float dx = 0, dy = 0;
                if (!fixed) {
                    dx = offset(p[-1].filtered, p->filtered, p[1].filtered);
                    dy = offset(p[-side].filtered, p->filtered, p[side].filtered);
                }
                float top = p->absolute();
                if (!normalized) {
                    for (int k : ring) {
                        top = std::max(top, p[k].absolute());
                    }
                }
                float base = interpolate(p, dx, dy);
                float h = top - base, ground = base - sea;
                if (h < 3.5f || h > 40.f || h > std::max(8.f, 65.f - .065f * ground)) {
                    continue;
                }
                float floor = data.field.elevation(west + a + .5f + dx, south + b + .5f + dy);
                if (floor <= 0 || std::abs(floor - ground) > 4) {
                    continue;
                }
                peaks.push_back({x + dx, y + dy, top, h, radius(h)});
            }
        }
    }
    bool fitted =
        method == Method::segmented || method == Method::variable || method == Method::envelope;
    if (fitted) {
        segment(raster, peaks);
    }
    std::vector<Crown> out;
    out.reserve(peaks.size());
    for (auto &t : peaks) {
        float x = x0 + t.x - pad + .5f, y = y0 + t.y - pad + .5f;
        if (!(x >= x0 && x < x0 + block && y >= y0 && y < y0 + block)) {
            continue;
        }
        float r = t.prior;
        if (fitted) {
            if (t.area < 1) {
                continue;
            }
            float disk = std::sqrt(t.area / std::numbers::pi_v<float>);
            // Adjacent segments share projected area in crowded stands.
            // Isolated outlines receive no such correction.
            float overlap = 1.f + 1.3f * t.edge / t.area;
            r = std::clamp(.3f * t.prior + .7f * disk * overlap, .55f, 1.8f * t.prior);
        }
        out.push_back({uint16_t(x * 16), uint16_t(y * 16), uint8_t(t.height * 6 + .5f),
                       uint8_t(std::clamp(int(r * 32 + .5f), 1, 255))});
    }
    return out;
}
} // namespace treetops
