#include "plots_farms.hpp"
#include "plots_enclosures.hpp"
#include "contact.detail.hpp"
#include <bit>
#include <fstream>
#include <stdexcept>

namespace fly::plots {
namespace {
// Little endian. The count excludes the repeated point at ring closure.
// Each path goes counterclockwise from the latch post to the hinge post.
struct Header {
    uint32_t signature, version, rings, checksum;
};

struct Field {
    uint32_t source;
    uint16_t count, open;
};

struct Stake {
    uint16_t x, y;
};

static_assert(sizeof(Header) == 16 && sizeof(Field) == 8 && sizeof(Stake) == 4);
static_assert(std::endian::native == std::endian::little);

struct Ring {
    Field field;
    std::vector<Stake> path;
};

std::vector<Ring> readFarm(const char *path) {
    std::ifstream input(path, std::ios::binary);
    Header header{};
    if (!input.read(reinterpret_cast<char *>(&header), sizeof header) ||
        header.signature != 0x46504645u || header.version != 1 || !header.rings ||
        header.rings > 64) {
        throw std::runtime_error("Missing or invalid farm survey");
    }
    uint32_t fnv = 2166136261u;
    auto read = [&](auto *value, size_t count) {
        auto *bytes = reinterpret_cast<char *>(value);
        size_t length = sizeof(*value) * count;
        if (!input.read(bytes, length)) {
            throw std::runtime_error("Truncated farm survey");
        }
        for (size_t i = 0; i < length; ++i) {
            fnv = (fnv ^ uint8_t(bytes[i])) * 16777619u;
        }
    };
    std::vector<Ring> result(header.rings);
    size_t total = 0;
    for (auto &ring : result) {
        read(&ring.field, 1);
        auto n = ring.field.count;
        total += n;
        if (n < 4 || total > 16384 || ring.field.open > 1 || !ring.field.source) {
            throw std::runtime_error("Invalid pasture record");
        }
        ring.path.resize(n);
        read(ring.path.data(), n);
        for (int i = 0; i < n; ++i) {
            auto a = ring.path[i], b = ring.path[(i + 1) % n];
            double d = std::hypot(a.x - b.x, a.y - b.y) / 16.;
            bool opening = i + 1 == n;
            if (d < (opening ? 4.38 : 3.) || d > (opening ? 4.56 : 6.)) {
                throw std::runtime_error("Invalid pasture spacing");
            }
        }
    }
    if (fnv != header.checksum || input.peek() != std::char_traits<char>::eof()) {
        throw std::runtime_error("Damaged farm survey");
    }
    return result;
}

uint32_t mixBits(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

double component(uint32_t h, int bit) {
    return double((h >> bit) & 255) / 255. - .5;
}

struct Placement {
    Farms &farms;
    const Terrain &terrain;
    contact::VertexCache cache;
    Point origin;

    Placement(Farms &owner, const Terrain &field, const ContactLakes &lakes, Point centre)
        : farms(owner), terrain(field), cache(field, {&lakes}), origin(centre) {}

    double ground(Point p) const { return contact::ground(terrain, p, cache); }

    Point anchored(double x, double y) const {
        Point p = origin + V3{x, y, 0.};
        p.z = ground(p);
        return p;
    }

    void group(size_t first, Farms::Shape type) {
        size_t size = farms.objects.size();
        for (size_t i = first; i < size; i += 16) {
            size_t end = std::min(i + 16, size);
            Point base = farms.objects[i].anchor;
            V3 sum{};
            for (size_t j = i + 1; j < end; ++j) {
                sum += farms.objects[j].anchor - base;
            }
            Point centre = base + sum / double(end - i);
            double distance = 0;
            for (size_t j = i; j < end; ++j) {
                distance = std::max(distance, norm2(farms.objects[j].anchor - centre));
            }
            farms.bounds.push_back(
                {centre, std::sqrt(distance) + 10., {uint32_t(i), uint32_t(end - i)}, type});
        }
    }

    void pasture(const Ring &ring) {
        auto &out = farms.objects;
        const size_t first = out.size();
        std::vector<Point> poles;
        poles.reserve(ring.path.size());
        for (auto p : ring.path) {
            poles.push_back(anchored(2800. + p.x / 16., 1000. + p.y / 16.));
        }
        const auto hinge = poles.back(), latch = poles.front();
        auto direction = latch - hinge;
        direction.z = 0;
        double span = length(direction);
        direction = direction / span;
        double base = std::max(hinge.z, latch.z);
        for (int i = 1; i < 12; ++i) {
            base = std::max(base, ground(hinge + direction * (span * i / 12.)));
        }
        auto gateAxis = direction;
        if (ring.field.open) {
            gateAxis = cross(zenith, direction);
            for (int i = 1; i < 12; ++i) {
                base = std::max(base, ground(hinge + gateAxis * (span * i / 12.)));
            }
        }
        const size_t n = poles.size();
        for (size_t i = 0; i < n; ++i) {
            auto p = ring.path[i];
            uint32_t h = mixBits((uint32_t(p.x) | (uint32_t(p.y) << 16)) ^ ring.field.source);
            Point a = poles[i];
            bool end = i == 0 || i + 1 == n;
            V3 axisIn = a - poles[(i + n - 1) % n], axisOut = poles[(i + 1) % n] - a;
            axisIn.z = axisOut.z = 0.;
            axisIn = unit(axisIn);
            axisOut = unit(axisOut);
            bool corner = dot(axisIn, axisOut) < .92;
            auto u = i == 0 ? axisOut : i + 1 == n ? axisIn : unit(axisOut + axisIn);
            double radius = end ? .092 : (corner ? .064 : .041) + .005 * component(h, 0);
            double height =
                end ? base + 1.425 - a.z : (corner ? 1.245 : 1.168) + .074 * component(h, 8);
            uint32_t code = ((h & 65535u) << 8) | (corner ? 4u : 0u) | (end ? 8u : 0u);
            out.push_back({a, {float(u.x), float(u.y), float(radius), float(height)}, {}, code});
        }
        // Both strands are strung along the inside faces. Use exactly the
        // next post's attachment point, even when crossing a chunk boundary.
        auto attachment = [](const Farms::Object &o) {
            return o.anchor + V3{-o.axis.y, o.axis.x, 0} * (o.axis.z + .038);
        };
        for (size_t i = first; i + 1 < out.size(); ++i) {
            V3 delta = attachment(out[i + 1]) - attachment(out[i]);
            double sag = std::min(.026, .00078 * (delta.x * delta.x + delta.y * delta.y));
            out[i].link = pack(delta, sag);
        }
        group(first, Farms::post);
        Point pivot = hinge + direction * .125;
        pivot.z = base + .178;
        uint32_t code =
            Farms::gate | (ring.field.open ? 4u : 0u) | ((ring.field.source & 65535u) << 8);
        out.push_back({pivot,
                       {float(gateAxis.x), float(gateAxis.y), float(span - .25), 1.1f},
                       pack(direction),
                       code});
        group(out.size() - 1, Farms::gate);

        // A terminal or a change of more than 60 degrees carries at least
        // a full strand tension. Brace towards the load, with the foot of
        // the timber outside the electric wire, buried in the actual mesh.
        // On very short return runs leave space for the opposite brace.
        const auto start = out.size();
        auto loaded = [&](size_t i) {
            if (!i || i == n - 1) {
                return true;
            }
            auto a = poles[i] - poles[i - 1], b = poles[i + 1] - poles[i];
            a.z = b.z = 0.;
            return dot(unit(a), unit(b)) < .5;
        };
        auto brace = [&](size_t i, size_t j) {
            auto axis = poles[j] - poles[i];
            axis.z = 0.;
            double run = std::min(2.84, length(axis) * (loaded(j) ? .45 : .84));
            auto along = unit(axis);
            auto outside = cross(zenith, along) * (i < j ? -.11 : .11);
            Point top = poles[i] + zenith * ((i && i + 1 < n) ? 1.12 : 1.17);
            Point foot{};
            do {
                foot = poles[i] + along * run + outside;
                foot.z = ground(foot);
                run *= .8;
            } while (top.z - foot.z < .55 && run > .92);
            auto delta = top - foot;
            auto u = unit(V3{delta.x, delta.y, 0.});
            uint32_t id = (out[first + i].code & 0xffff00u) | Farms::brace;
            out.push_back({foot, {float(u.x), float(u.y), .038f, float(delta.z)}, pack(delta), id});
        };
        for (size_t i = 0; i < n; ++i) {
            if (!loaded(i)) {
                continue;
            }
            if (i) {
                brace(i, i - 1);
            }
            if (i + 1 < n) {
                brace(i, i + 1);
            }
        }
        group(start, Farms::brace);
    }

    void silage(BaleStack stack) {
        size_t first = farms.objects.size();
        V3 u{std::cos(stack.angle), std::sin(stack.angle), 0.}, v = cross(zenith, u);
        for (int j = 0; j < stack.rows; ++j) {
            for (int i = 0; i < stack.columns; ++i) {
                uint32_t seed = mixBits(uint32_t(stack.x * 16.) ^ uint32_t(stack.y * 16.) << 16 ^
                                        uint32_t(79 * j + i));
                double du = (i - .5 * (stack.columns - 1)) * interval + .038 * component(seed, 0);
                double dv = (j - .5 * (stack.rows - 1)) * interval + .046 * component(seed, 8);
                V3 offset = u * du + v * dv;
                Point p = anchored(stack.x + offset.x, stack.y + offset.y);
                // Fit a support plane to the four loaded contact points.
                // Bales stand on the broad end and settle slightly into turf.
                double a = ground(p - u * .56), b = ground(p + u * .56);
                double c = ground(p - v * .56), d = ground(p + v * .56);
                p.z = (a + b + c + d + 4. * p.z) * .125 - .015;
                double radius = .612 + .023 * component(seed, 16);
                double height = 1.228 + .051 * component(seed, 24);
                unsigned neighbours = unsigned(i > 0) | (unsigned(i + 1 < stack.columns) << 1) |
                                      (unsigned(j > 0) << 2) | (unsigned(j + 1 < stack.rows) << 3);
                uint32_t code = Farms::bale | (neighbours << 2) | ((seed & 65535u) << 8);
                farms.objects.push_back({p,
                                         {float(u.x), float(u.y), float(radius), float(height)},
                                         {float((b - a) / 1.12), float((d - c) / 1.12), 0, 0},
                                         code});
            }
        }
        group(first, Farms::bale);
    }
};
} // namespace

void Farms::place(const Terrain &field, const ContactLakes &lakes, const char *path) {
    objects.clear();
    bounds.clear();
    scratch.clear();
    if (!field.surveyPath.empty()) {
        return;
    }
    std::vector<Ring> rings;
    for (int y = 0; y < field.height / gridSide; ++y) {
        for (int x = 0; x < field.width / gridSide; ++x) {
            if (field.regions.at(x, y) != Region::olden) {
                continue;
            }
            if (rings.empty()) {
                rings = readFarm(path);
            }
            Point origin = field.origin + V3{(x + .5) * regionWidth, (y + .5) * regionWidth, 0};
            Placement site(*this, field, lakes, origin);
            size_t capacity = objects.size();
            for (auto &r : rings) {
                capacity += r.path.size() + r.path.size() / 4 + 1;
            }
            for (auto s : stacks) {
                capacity += s.columns * s.rows;
            }
            objects.reserve(capacity);
            for (auto &r : rings) {
                site.pasture(r);
            }
            for (auto s : stacks) {
                site.silage(s);
            }
        }
    }
    scratch.resize(objects.size());
}

uint32_t Farms::packVisible(const Camera &camera, VkExtent2D extent, Record *out) {
    if (bounds.empty()) {
        return 0;
    }
    auto lens = camera.lens(double(extent.width) / extent.height);
    double tx = lens.right.w * (1. + std::abs(lens.offset.x));
    double ty = lens.up.w * (1. + std::abs(lens.offset.y));
    double sx = std::sqrt(1. + tx * tx), sy = std::sqrt(1. + ty * ty);
    double mpp = 2. * lens.up.w / extent.height;
    uint32_t n = 0;
    visible.fill({});
    constexpr std::array<double, 4> limit{.39, .51, 1.08, .39};
    for (auto &g : bounds) {
        V3 d = g.centre - camera.eye;
        double far = limit[g.type] / mpp;
        double testDistance = far * std::sqrt(1. + tx * tx + ty * ty) + g.radius;
        if (norm2(d) > testDistance * testDistance) {
            continue;
        }
        d.z -= norm2(V3{d.x, d.y, 0}) * (.5 / 6371000.);
        double f = dot(d, camera.axes.forward);
        if (f + g.radius < camera.nearPlane || f > far + g.radius ||
            std::abs(dot(d, camera.axes.right)) > f * tx + sx * g.radius ||
            std::abs(dot(d, camera.axes.up)) > f * ty + sy * g.radius) {
            continue;
        }
        for (uint32_t i = g.objects.start; i < g.objects.start + g.objects.count; ++i) {
            auto &o = objects[i];
            d = o.anchor - camera.eye;
            f = dot(d, camera.axes.forward);
            if (f + 10. < camera.nearPlane || f > far ||
                std::abs(dot(d, camera.axes.right)) > f * tx + sx * 10. ||
                std::abs(dot(d, camera.axes.up)) > f * ty + sy * 10.) {
                continue;
            }
            double size = mpp * f;
            Batch b;
            if (g.type == post) {
                b = size > o.axis.z * 1.14 ? thinPost : size > .019 ? stake : wood;
            } else if (g.type == gate) {
                b = size > .027 ? thinGate : rail;
            } else if (g.type == brace) {
                b = size > .040 ? thinBrace : strut;
            } else {
                b = size > .065 ? roll : wrap;
            }
            scratch[n++] = {i, b};
            ++visible[b].count;
        }
    }
    uint32_t at = 0;
    std::array<uint32_t, bins> indices{};
    for (unsigned b = 0; b < bins; ++b) {
        indices[b] = visible[b].start = at;
        at += visible[b].count;
    }
    for (unsigned i = 0; i < n; ++i) {
        auto c = scratch[i];
        auto &o = objects[c.index];
        out[indices[c.batch]++] = {pack(o.anchor - camera.eye, o.code), o.axis, o.link};
    }
    return n;
}
} // namespace fly::plots
