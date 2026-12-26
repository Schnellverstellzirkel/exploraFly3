#include "rotorview.hpp"
#include <array>
#include <cstring>
#include <stdexcept>

namespace fly {
namespace {
// One column per swept radius. The first row contains the axial and angular
// extrema in metres and radians. Other rows span that column's axial extent.
#include "rotorview.inc"
constexpr int columns = rotorColumns, levels = rotorLevels, slopes = levels;
static_assert(rotorColumns % rotorTiles == 0 && rotorLevels % 2 == 1);
static_assert(float(wyvern::frontRotor) == rotorFront && float(wyvern::rearRotor) == rotorRear);
constexpr double extent = 2.;
constexpr uint32_t vertices = 12 * 16;

struct Sample {
    double y, theta;
    V3 n;

    Sample interpolate(const Sample &b, double f) const {
        return {std::lerp(y, b.y, f), std::lerp(theta, b.theta, f), n + (b.n - n) * f};
    }
};

struct EdgePoint {
    V3 p, n;
    double r;
    uint32_t index;

    // Intersect an actual mesh edge with a coaxial cylinder. Linear
    // interpolation in polar coordinates warps the thick blade socket.
    Sample at(const EdgePoint &b, double radius) const {
        V3 d = b.p - p;
        double A = d.x * d.x + d.z * d.z;
        double B = p.x * d.x + p.z * d.z;
        double C = (radius - r) * (radius + r);
        double root = std::sqrt(std::max(0., B * B + A * C));
        double t = B >= 0. ? C / std::max(root + B, 1.e-18) : (root - B) / std::max(A, 1.e-18);
        t = std::clamp(t, 0., 1.);
        V3 x = p + d * t;
        V3 h = unit(n + (b.n - n) * t);
        return {x.y - wyvern::frontRotor,
                std::atan2(x.x, x.z),
                {(h.x * x.z - h.z * x.x) / radius, h.y, (h.x * x.x + h.z * x.z) / radius}};
    }
};

struct Range {
    double low{1}, high{-1};
    V3 nLow{}, nHigh{};

    void add(Sample p) {
        if (p.theta < low) {
            low = p.theta;
            nLow = p.n;
        }
        if (p.theta > high) {
            high = p.theta;
            nHigh = p.n;
        }
    }
};

struct Support {
    double low{1}, high{-1}, yLow{}, yHigh{};

    void add(double theta, double y) {
        if (theta < low) {
            low = theta;
            yLow = y;
        }
        if (theta > high) {
            high = theta;
            yHigh = y;
        }
    }
};

struct Column {
    double yLow{1}, yHigh{-1};
    Range angles;
    std::array<Range, levels> slices;
    std::array<Support, slopes> projected;

    void add(Sample p, double r) {
        yLow = std::min(yLow, p.y);
        yHigh = std::max(yHigh, p.y);
        angles.add(p);
        double slope = p.y / r;
        for (int i = 0; i < slopes; ++i) {
            projected[i].add(p.theta - slope * (4. * i / (slopes - 1) - 2.), p.y);
        }
    }

    // Sample the mesh section along the shaft. Connected contours give an
    // interval of solid blade at each height. Root sockets may overlap it.
    void segment(Sample a, Sample b) {
        if (b.y < a.y) {
            std::swap(a, b);
        }
        double scale = (levels - 1) / std::max(yHigh - yLow, 1.e-9);
        int start = std::max(0, int(std::ceil((a.y - yLow) * scale - 1.e-6)));
        int end = std::min(levels - 1, int((b.y - yLow) * scale + 1.e-6));
        for (int i = start; i <= end; i++) {
            double t = std::clamp((i / scale + yLow - a.y) / std::max(b.y - a.y, 1.e-9), 0., 1.);
            slices[i].add(a.interpolate(b, t));
        }
    }
};

using Pixel = std::array<int16_t, 4>;

Pixel pixel(double a, double b, double c, double d) {
    auto q = [](double t) {
        return int16_t(std::clamp(t, -1., 1.) * 32767. + std::copysign(.5, t));
    };
    return {q(a), q(b), q(c), q(d)};
}

// Linearize the spinner's radius over the short interval occupied by the
// blade socket. Its closed surface truncates long, nearly tangential rays.
Pixel spinnerCones(const wyvern::Model &mesh) {
    struct Station {
        double y;
        double left{-1e6}, right{1.e6}, lo{}, hi{};

        void add(double coordinate, double r2) {
            if (coordinate <= y && coordinate >= left) {
                lo = coordinate == left ? std::max(lo, r2) : r2;
                left = coordinate;
            }
            if (coordinate >= y && coordinate <= right) {
                hi = coordinate == right ? std::max(hi, r2) : r2;
                right = coordinate;
            }
        }

        double radius() const {
            return std::lerp(std::sqrt(lo), std::sqrt(hi),
                             (y - left) / std::max(1.e-12, right - left));
        }
    };

    constexpr double front = wyvern::frontRotor, rear = wyvern::rearRotor;
    Station stations[4] = {{front - .125}, {front + .125}, {rear - .125}, {rear + .125}};
    for (auto &v : mesh.vertices) {
        if (v.point.w != float(wyvern::spinner)) {
            continue;
        }
        double r2 = v.point.x * v.point.x + v.point.z * v.point.z;
        for (auto &station : stations) {
            station.add(v.point.y, r2);
        }
    }
    double a = stations[0].radius(), b = stations[1].radius();
    double c = stations[2].radius(), d = stations[3].radius();
    return pixel(.5 * (a + b), 4. * (b - a), .5 * (c + d), 4. * (d - c));
}

struct Face {
    int first, last;
    EdgePoint p[3];
};

struct EdgeCache {
    uint32_t a{}, b{};
    int column{};
    Sample result{};
};

constexpr int cacheSize = 256;

struct Segment {
    Sample a, b;
};

struct Visible {
    double lo = 1., hi = -1.;
    V3 na{}, nb{};

    void add(Sample s) {
        if (s.y < lo) {
            lo = s.y;
            na = s.n;
        }
        if (s.y > hi) {
            hi = s.y;
            nb = s.n;
        }
    }
};

// Parameterize each projected silhouette from edge to edge. Intersect
// actual blade contours at fixed projected angles and store the nearest
// normal from each side. This avoids an ill-conditioned inverse at the
// sharply curved leading edge when the ray almost grazes a face.
void surfaceField(std::vector<Pixel> &lut, int k, const Column &column,
                  const std::vector<Segment> &hits, double r) {
    if (k % rotorTiles || r < .49) {
        return;
    }
    for (int j = 0; j < rotorSlopes; ++j) {
        double b = 4. * j / (rotorSlopes - 1) - 2.;
        auto limits = column.projected[2 * j];
        double scale = rotorFaceHeight / std::max(1.e-10, limits.high - limits.low);

        std::array<Visible, rotorFaceHeight> samples;
        for (const auto &hit : hits) {
            auto a = hit.a, c = hit.b;
            double low = (a.theta - b * a.y / r - limits.low) * scale - .5;
            double high = (c.theta - b * c.y / r - limits.low) * scale - .5;
            if (high < low) {
                std::swap(low, high);
                std::swap(a, c);
            }
            int first = std::max(0, int(std::ceil(low))),
                last = std::min(rotorFaceHeight - 1, int(std::floor(high)));
            for (int i = first; i <= last; ++i) {
                double t = (i - low) / std::max(1.e-10, high - low);
                samples[i].add(a.interpolate(c, t));
            }
        }
        // The projected tangent (1,-b) and radial normal components
        // determine the third component up to the known facing sign.
        double norm = 1. / std::sqrt(1. + b * b);
        int start = (rotorFaceStart + rotorFaceHeight * (j / rotorTiles)) * columns +
                    (j % rotorTiles) * rotorFaceWidth + k / rotorTiles;
        for (int i = 0; i < rotorFaceHeight; ++i) {
            auto a = unit(samples[i].na), c = unit(samples[i].nb);
            lut[start + i * columns] =
                pixel((a.x - b * a.y) * norm, a.z, (c.x - b * c.y) * norm, c.z);
        }
    }
}

std::vector<Pixel> buildSections(const wyvern::Model &mesh, F4 &shape) {
    constexpr double density = (columns - 1) / extent;
    double tangent = 0., axial = 0., radius = 0.;
    std::vector<Face> faces;
    faces.reserve((mesh.endRotors - mesh.beginRotors) / 24);
    // The aft blades mirror the forward blades. Only the +Z front blade
    // enters the table, with both its foil and its root hardware.
    for (uint32_t i = mesh.beginRotors; i < mesh.endRotors; i += 3) {
        const auto &v = mesh.vertices[mesh.indices[i]];
        if (v.param.z != 1 || v.point.z <= std::abs(v.point.x)) {
            continue;
        }
        Face f;
        auto &p = f.p;
        for (int j = 0; j < 3; j++) {
            const auto &a = mesh.vertices[mesh.indices[i + j]];
            auto b = a.point.xyz();
            double r = std::sqrt(b.x * b.x + b.z * b.z);
            p[j] = {b, a.normal.xyz(), r, mesh.indices[i + j]};
            tangent = std::max(tangent, std::abs(b.x));
            axial = std::max(axial, std::abs(b.y - wyvern::frontRotor));
            radius = std::max(radius, r);
        }
        if (p[1].r < p[0].r) {
            std::swap(p[0], p[1]);
        }
        if (p[2].r < p[1].r) {
            std::swap(p[1], p[2]);
        }
        if (p[1].r < p[0].r) {
            std::swap(p[0], p[1]);
        }
        f.first = std::max(1, int(std::ceil(p[0].r * density)));
        f.last = std::min(columns - 1, int(p[2].r * density));
        if (f.last >= f.first) {
            faces.push_back(f);
        }
    }
    if (faces.empty()) {
        throw std::runtime_error("Missing Wyvern propeller geometry");
    }
    std::sort(faces.begin(), faces.end(), [](auto &a, auto &b) { return a.first < b.first; });
    std::vector<Pixel> lut(columns * rotorRows);
    std::vector<const Face *> active;
    std::vector<Segment> hits;
    active.reserve(96);
    hits.reserve(96);
    std::array<EdgeCache, cacheSize> recent{};
    auto next = faces.begin();
    // Sweep from shaft to tip. Keep just one column and its intersected
    // faces live to bound the double-precision scratch space.
    for (int k = 1; k < columns; k++) {
        while (next != faces.end() && next->first <= k) {
            active.push_back(&*next++);
        }
        std::erase_if(active, [&](auto f) { return f->last < k; });
        if (active.empty()) {
            continue;
        }
        double r = k / density;
        hits.clear();
        Column c;
        // Adjacent triangles share the same intersection. The key checks
        // both vertex indices and the column so collisions only cost work.
        auto cut = [&](const EdgePoint &p, const EdgePoint &q) {
            auto &item = recent[(p.index * 16u + q.index) % cacheSize];
            if (item.column != k || item.a != p.index || item.b != q.index) {
                item = {p.index, q.index, k, p.at(q, r)};
                c.add(item.result, r);
            }
            return item.result;
        };
        for (auto f : active) {
            const auto &p = f->p;
            auto a = cut(p[0], p[2]);
            auto b = r < p[1].r ? cut(p[0], p[1]) : cut(p[1], p[2]);
            hits.push_back({a, b});
        }
        for (const auto &h : hits) {
            c.segment(h.a, h.b);
        }
        surfaceField(lut, k, c, hits, r);
        lut[k] = pixel(c.yLow, c.yHigh, c.angles.low, c.angles.high);
        for (int j = 0; j < slopes; j++) {
            auto a = c.projected[j];
            lut[(1 + levels + j) * columns + k] = pixel(a.low, a.high, a.yLow, a.yHigh);
        }
        for (int j = 0; j < levels; j++) {
            auto a = c.slices[j];
            if (a.low > a.high) {
                a = c.angles;
            }
            lut[(1 + j) * columns + k] = pixel(a.low, a.high, a.nLow.y, a.nHigh.y);
            lut[(1 + levels + slopes + j) * columns + k] =
                pixel(a.nLow.x, a.nLow.z, a.nHigh.x, a.nHigh.z);
        }
    }
    lut[columns] = spinnerCones(mesh);
    // Expand by a millimetre for interpolation and clip precision.
    shape = pack({radius + .001, tangent + .001, axial + .001});
    return lut;
}
} // namespace

void RotorView::create(const Gpu &gpu, const wyvern::Model &mesh, Binding scene, const Image &sky,
                       const Image &shadow, const Image &map, const Image &cloudShade,
                       const Image &surround) {
    auto data = buildSections(mesh, shape);
    shadowHeight = map.extent.height;
    sections.upload(gpu, {columns, rotorRows}, VK_FORMAT_R16G16B16A16_SNORM, data.data(),
                    data.size() * sizeof(Pixel));
    auto blade = texture(sections, gpu.linear);
    Raster mode{VK_FORMAT_R16G16B16A16_SFLOAT};
    mode.writeDepth = false;
    mode.blend = true;
    colour.graphics(gpu, "rotorview.vert", "rotorview.frag", mode,
                    {scene, blade, texture(sky, gpu.linear), texture(shadow, gpu.repeat),
                     texture(map, gpu.nearest),
                     texture(cloudShade.view ? cloudShade : shadow, gpu.repeat),
                     slot(8, texture(surround.view ? surround : sky, gpu.linear))},
                    128);
    caster.graphics(gpu, "rotorview.vert", "rotorview-cast.frag", {.depth = map.format},
                    {scene, blade}, 128);
}

// The rotor pass reuses the control and instrument slots of the aircraft
// push block for the physical bounds and pixel footprint. No frame uploads.
static void render(const Pass &pass, VkCommandBuffer cmd, uint32_t frame, const void *parameters,
                   F4 shape, uint32_t height) {
    std::array<F4, 8> state;
    std::memcpy(state.data(), parameters, sizeof(state));
    state[4] = shape;
    state[6] = {rotorFront, rotorRear, rotorTipPaint, 1.f / height};
    pass.bind(cmd, frame, state.data());
    vkCmdDraw(cmd, vertices, 2, 0, 0);
}

void RotorView::draw(VkCommandBuffer cmd, uint32_t frame, const void *parameters,
                     uint32_t height) const {
    render(colour, cmd, frame, parameters, shape, height);
}

void RotorView::cast(VkCommandBuffer cmd, uint32_t frame, const void *parameters) const {
    render(caster, cmd, frame, parameters, shape, shadowHeight);
}
} // namespace fly
