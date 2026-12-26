#include "villages.hpp"
#include "villages_footing.hpp"
#include "villages_clearance.hpp"
#include "plots_enclosures.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

namespace fly {
namespace {
using village::Roof;

struct alignas(16) Instance {
    F4 origin; // camera-relative base and packed footing
    uint32_t axis, dimension, finish, bounds;
};

static_assert(sizeof(Instance) == 32);

uint32_t snorm(double x) {
    return uint16_t(std::lround(32767 * x));
}

Villages::Building placeRoof(const Terrain &field, Point centre, Roof r, const ContactLakes *lakes,
                             std::vector<village::TreadCurve> &stairs) {
    Point p = centre + V3{r.east / 64., r.north / 64., 0};
    double angle = r.turn * (pi / 32768);
    uint32_t axis = snorm(std::cos(angle)) | (snorm(std::sin(angle)) << 16);
    V3 u{int16_t(axis) / 32767., int16_t(axis >> 16) / 32767., 0}, v = cross(zenith, u);
    double a = r.length * .125, b = r.width * .125, eave = r.eave / 16., rise = r.rise / 16.;
    auto foundation = village::footing(field, lakes, p, u, v, a, b, eave, r.use);
    p.z = foundation.anchor;
    auto support = foundation.pack();
    double skirt = village::Footing::unpack(support).skirt;
    // Maximal envelope includes the eaves, chimney cap and subgrade support.
    double height = std::max(skirt, eave + rise + 1.6);
    float radius = float(std::sqrt(a * a + b * b + height * height) + 2.);
    uint32_t shape = uint32_t(r.length) | (uint32_t(r.width) << 8) | (uint32_t(r.eave) << 16) |
                     (uint32_t(r.rise) << 24);
    uint32_t finish = uint32_t(r.use) | (uint32_t(r.variant) << 8);
    // Compact upper bounds on terrain residual in concentric shells. Sample
    // both possible triangulations on 2.5, 5 and 10 m sub-grids. These
    // are also bounds for the bilinear interpolation. An arbitrary
    // point in a sub-cell is within one sub-cell diagonal of all corners.
    auto enc = [](double t) { return int8_t(std::lround(127 * std::clamp(t, -1., 1.))); };
    V3 gradient = field.gradient(p.x, p.y, 15.);
    int8_t gx = enc(gradient.x), gy = enc(gradient.y);
    finish |= (uint32_t(uint8_t(gx)) << 16) | (uint32_t(uint8_t(gy)) << 24);
    constexpr std::array divisions{4, 4, 4, 2, 2, 1};
    constexpr double radii[]{10, 16, 24, 36, 52, 74};
    std::array<double, std::size(radii)> limit{}, error{};
    for (int k = 0; k < int(limit.size()); k++) {
        double extent = radii[k] + gridStep * 1.415 / divisions[k] + .07;
        limit[k] = extent * extent;
    }
    int ix = int((p.x - field.origin.x) / gridStep);
    int iy = int((p.y - field.origin.y) / gridStep);
    int step = int(std::ceil((std::hypot(a, b) + 80) / gridStep)) + 1;
    for (int y = std::max(0, iy - step); y < std::min(field.height - 1, iy + step + 2); ++y) {
        for (int x = std::max(0, ix - step); x < std::min(field.width - 1, ix + step + 2); ++x) {
            double x0 = field.origin.x - p.x + x * gridStep,
                   y0 = field.origin.y - p.y + y * gridStep;
            double east = std::abs(x0 * u.x + y0 * u.y) - a;
            double north = std::abs(x0 * v.x + y0 * v.y) - b;
            double delta = std::max(east, north);
            if (delta > radii[5] + gridStep * 1.415 + .1) {
                continue;
            }
            int samples = delta <= radii[2] + gridStep * 1.415 + .1   ? 4
                          : delta <= radii[4] + gridStep * 1.415 + .1 ? 2
                                                                      : 1;
            double sub = gridStep / samples;
            auto cell = field.values.data() + y * field.width + x;
            double z = altitude(cell[0]) - p.z;
            double zx = altitude(cell[1]) - p.z - z;
            double zy = altitude(cell[field.width]) - p.z - z;
            double zxy = altitude(cell[field.width + 1]) - p.z - z - zx - zy;
            for (int j = 0; j < samples; ++j) {
                for (int i = 0; i < samples; ++i) {
                    double dx = x0 + i * sub, dy = y0 + j * sub;
                    double du = std::max(0., std::abs(dx * u.x + dy * u.y) - a);
                    double dv = std::max(0., std::abs(dx * v.x + dy * v.y) - b);
                    double dist = du * du + dv * dv;
                    if (dist > limit.back()) {
                        continue;
                    }
                    double base = z + (zx * i + zy * j) / samples - (dx * gx + dy * gy) / 127.;
                    double e1 = base + zxy * (std::min(i, j) / double(samples));
                    double e2 = base + zxy * (std::max(0, i + j - samples) / double(samples));
                    double e = std::max(std::abs(e1), std::abs(e2));
                    int k = 0;
                    while (dist > limit[k]) {
                        ++k;
                    }
                    error[k] = std::max(e, error[k]);
                }
            }
        }
    }
    uint32_t bounds = 0;
    double padding = 0;
    for (int k = 0; k < int(error.size()); k++) {
        padding = std::max(padding, error[k]);
        auto encoded = uint32_t(std::min(31., std::ceil(3.5 * std::sqrt(padding))));
        bounds |= encoded << (5 * k);
    }
    auto extent = uint32_t(std::ceil(radius * 16));
    if (foundation.descent[0] > 0) {
        stairs.push_back(foundation.levels());
        extent |= uint32_t(stairs.size()) << 11;
    }
    return {p, extent, support, axis, shape, finish, bounds};
}

void read(const Terrain &field, unsigned i, unsigned j, std::vector<Villages::Building> &dest,
          std::vector<village::Enclosure> *boxes, const ContactLakes *lakes,
          std::vector<village::TreadCurve> &stairs) {
    Region id = field.regions.at(i, j);
    if (unsigned(id) >= filenames.size()) {
        return;
    }
    std::string path = "assets/" + std::string(filenames[unsigned(id)]);
    path.replace(path.size() - 3, 3, "efb");
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (id == Region::olden) {
            throw std::runtime_error("Missing " + path);
        }
        return;
    }
    village::Header h{};
    if (!in.read(reinterpret_cast<char *>(&h), sizeof h) || h.magic != village::Header{}.magic ||
        h.region != unsigned(id) || h.reserved || h.count > 65536) {
        throw std::runtime_error("Bad building data " + path);
    }
    Point centre = field.origin + V3{(i + .5) * regionWidth, (j + .5) * regionWidth, 0};
    dest.reserve(dest.size() + h.count);
    for (uint32_t k = 0; k < h.count; ++k) {
        Roof r{};
        if (!in.read(reinterpret_cast<char *>(&r), sizeof r) || !r.valid()) {
            throw std::runtime_error("Invalid roof " + path);
        }
        dest.push_back(placeRoof(field, centre, r, lakes, stairs));
        if (boxes) {
            village::enclose(*boxes, r, int(id));
        }
    }
    if (in.peek() != std::char_traits<char>::eof()) {
        throw std::runtime_error("Unexpected building data " + path);
    }
}

void populate(const Terrain &field, std::vector<Villages::Building> &roofs,
              std::vector<village::Enclosure> *boxes, const ContactLakes *lakes,
              std::vector<village::TreadCurve> &stairs) {
    roofs.clear();
    stairs.clear();
    if (!field.surveyPath.empty()) {
        return;
    }
    uint32_t loaded = 0;
    for (int y = 0; y < field.height / gridSide; ++y) {
        for (int x = 0; x < field.width / gridSide; ++x) {
            unsigned id = unsigned(field.regions.at(x, y));
            if (id >= filenames.size()) {
                continue;
            }
            auto bit = 1u << id;
            read(field, x, y, roofs, (loaded & bit) ? nullptr : boxes, lakes, stairs);
            loaded |= bit;
        }
    }
    if (boxes) {
        for (auto &q : plots::enclosures()) {
            if (unsigned(q.region) < filenames.size() && (loaded & (1u << q.region))) {
                boxes->push_back(q);
            }
        }
    }
}
} // namespace

void Villages::place(const Terrain &field, const ContactLakes *lakes) {
    populate(field, roofs, nullptr, lakes, stairs);
}

uint32_t Villages::packVisible(const Camera &camera, VkExtent2D size, void *destination,
                               double density, double clearanceSquared) {
    const auto lens = camera.lens(double(size.width) / size.height);
    const double tx = lens.right.w * (1. + std::abs(lens.offset.x));
    const double ty = lens.up.w * (1. + std::abs(lens.offset.y));
    const double sx = std::sqrt(1. + tx * tx), sy = std::sqrt(1. + ty * ty);
    const double metresPerPixel = 2. * lens.up.w / size.height;
    const auto capacity = uint32_t(roofs.size());
    auto cursor = static_cast<char *>(destination);
    uint32_t coarse = 0, fine = capacity;
    for (const auto &item : roofs) {
        V3 d = item.anchor - camera.eye;
        double horizontal = d.x * d.x + d.y * d.y;
        if (horizontal > 64000. * 64000.) {
            continue;
        }
        // First term of the camera tangent-frame drop. Error <.082 m out to
        // 64 km and covered by the sphere margin. Vertices use full dropAt().
        d.z -= horizontal * (.5 / 6371000.);
        double f = dot(d, camera.axes.forward);
        double envelope = item.radius() + (shadows ? 76. : 0.);
        if (f + envelope < camera.nearPlane ||
            std::abs(dot(d, camera.axes.right)) > f * tx + envelope * sx ||
            std::abs(dot(d, camera.axes.up)) > f * ty + envelope * sy) {
            continue;
        }
        bool close = (f - item.radius()) * metresPerPixel < .22;
        auto at = close ? --fine : coarse++;
        uint32_t support = item.support;
        if (close && item.profile()) {
            // Evaluate the terrain morph at the foot of the stairs using
            // the same horizontal distance and altitude floor as terrain.vert.
            double toe = double((item.dimension >> 8) & 255) * .125 + 2.442;
            double x = d.x + toe * (int16_t(item.axis >> 16) / 32767.);
            double y = d.y - toe * (int16_t(item.axis) / 32767.);
            double ratio =
                std::sqrt(std::max(clearanceSquared, x * x + y * y)) / (gridStep * .25 * density);
            support = village::Footing::blend(support, stairs[item.profile() - 1], ratio);
        }
        Instance value{pack(item.anchor - camera.eye, std::bit_cast<float>(support)), item.axis,
                       item.dimension, item.finish, item.bounds};
        std::memcpy(cursor + at * sizeof value, &value, sizeof value);
    }
    uint32_t extras = 0;
    for (size_t i = 0; i < extensions.size(); ++i) {
        auto &e = extensions[i];
        V3 d = e.anchor - camera.eye;
        double horizontal = d.x * d.x + d.y * d.y;
        e.visible = false;
        if (horizontal > 64000. * 64000.) {
            continue;
        }
        d.z -= horizontal * (.5 / 6371000.);
        double f = dot(d, camera.axes.forward);
        double envelope = e.radius + (shadows && e.dimension ? 76. : 0.);
        if ((e.maxPixelMetres > 0 && (f - envelope) * metresPerPixel > e.maxPixelMetres) ||
            f + envelope < camera.nearPlane ||
            std::abs(dot(d, camera.axes.right)) > f * tx + envelope * sx ||
            std::abs(dot(d, camera.axes.up)) > f * ty + envelope * sy) {
            continue;
        }
        e.visible = true;
        ++extras;
        Instance value{pack(e.anchor - camera.eye, e.centreZ), e.axis, e.dimension, 255u, e.offset};
        std::memcpy(cursor + (capacity + i) * sizeof value, &value, sizeof value);
    }
    batches[0] = {0, coarse};
    batches[1] = {fine, capacity - fine};
    return coarse + capacity - fine + extras;
}
} // namespace fly

namespace fly {
namespace {
// Local position = (A*x, B*y, H*wall + R*rise) + offset. Negative wall
// anchors the cut to the foundation. The loft seam follows the actual roof.
struct Node {
    float x, y, h, r, dx, dy, dz;

    Node by(float m, float n, float z) const { return {x, y, h, r, dx + m, dy + n, dz + z}; }
};

struct Packed {
    uint32_t rule, scale, xy;
    float dz;
};

static_assert(sizeof(Packed) == 16);

enum Face : unsigned {
    side,
    gable,
    tiles,
    soffit,
    fascia,
    brick,
    cap,
    gutter,
    timber,
    footing,
    external,
    boards
};

enum Part : unsigned { full, hearth, porch, landing, firstTread };

enum Normal : unsigned { px, nx, py, ny, pz, nz, upY, downY, underY, underMinusY };

struct Pattern {
    std::vector<Packed> corners;
    std::vector<uint16_t> indices;
    Part part = full;
    bool detail{};

    static uint32_t weight(float x) { return uint8_t(std::lround(127 * x)); }

    uint16_t corner(Node p, Normal n, Face mat) {
        if (corners.size() >= 65535) {
            throw std::runtime_error("Building template too large");
        }
        uint32_t rule =
            unsigned(mat) | (unsigned(n) << 4) | (unsigned(part) << 8) | (unsigned(detail) << 12);
        uint32_t scale =
            weight(p.x) | (weight(p.y) << 8) | (weight(p.h) << 16) | (weight(p.r) << 24);
        uint32_t xy = snorm(p.dx * .125f) | (snorm(p.dy * .125f) << 16);
        corners.push_back({rule, scale, xy, p.dz});
        return uint16_t(corners.size() - 1);
    }

    void tri(Face mat, Normal n, Node a, Node b, Node c) {
        indices.push_back(corner(a, n, mat));
        indices.push_back(corner(b, n, mat));
        indices.push_back(corner(c, n, mat));
    }

    void quad(Face mat, Normal n, Node a, Node b, Node c, Node d) {
        auto i = corner(a, n, mat), j = corner(b, n, mat), k = corner(c, n, mat),
             l = corner(d, n, mat);
        indices.insert(indices.end(), {i, j, k, i, k, l});
    }

    // Axis aligned volumes have two opposite corners. No bottom on shapes
    // whose bases are buried in the terrain or roof.
    void box(Face mat, Node lo, Node hi, bool bottom = true) {
        auto cornerAt = [&](int i, int j, int k) {
            const auto &x = i ? hi : lo;
            const auto &y = j ? hi : lo;
            const auto &z = k ? hi : lo;
            return Node{x.x, y.y, z.h, z.r, x.dx, y.dy, z.dz};
        };
        auto a = cornerAt(0, 0, 0), b = cornerAt(1, 0, 0), c = cornerAt(1, 1, 0),
             d = cornerAt(0, 1, 0);
        auto e = cornerAt(0, 0, 1), f = cornerAt(1, 0, 1), g = cornerAt(1, 1, 1),
             h = cornerAt(0, 1, 1);
        quad(mat, ny, a, b, f, e);
        quad(mat, px, b, c, g, f);
        quad(mat, py, c, d, h, g);
        quad(mat, nx, d, a, e, h);
        quad(mat, pz, e, f, g, h);
        if (bottom) {
            quad(mat, nz, d, c, b, a);
        }
    }

    Villages::Extension extend(const village::Structure &mesh) {
        if (mesh.vertices.empty() || mesh.vertices.size() > 65536 || mesh.indices.empty() ||
            mesh.indices.size() % 3 || mesh.indices.size() > UINT32_MAX - indices.size()) {
            throw std::runtime_error("Bad settlement extension");
        }
        auto vertexOffset = int32_t(corners.size());
        auto start = uint32_t(indices.size());
        double radius = 0;
        auto pigment = [](double v) {
            if (!(v >= 0 && v <= 1)) {
                throw std::runtime_error("Bad settlement colour");
            }
            return uint32_t(std::lround(255 * std::sqrt(v)));
        };
        for (auto &x : mesh.vertices) {
            V3 p = x.position, n = unit(x.normal, zenith);
            if (!(std::abs(p.x) <= 64 && std::abs(p.y) <= 64 && std::abs(p.z) <= 512) ||
                x.material > village::Surface::wood ||
                !(norm2(x.normal) > .001 && norm2(x.normal) < 10.)) {
                throw std::runtime_error("Bad settlement vertex");
            }
            radius = std::max(radius, norm2(p));
            uint32_t rule = 10u | (unsigned(x.material) << 4) | (weight(n.x) << 8) |
                            (weight(n.y) << 16) | (weight(n.z) << 24);
            uint32_t position = snorm(p.x / 64.) | (snorm(p.y / 64.) << 16);
            uint32_t dye = pigment(x.linear.x) | (pigment(x.linear.y) << 8) |
                           (pigment(x.linear.z) << 16) | (pigment(x.occlusion) << 24);
            corners.push_back({rule, position, dye, float(p.z)});
        }
        for (auto i : mesh.indices) {
            if (i >= mesh.vertices.size()) {
                throw std::runtime_error("Bad settlement triangle");
            }
            indices.push_back(i);
        }
        Villages::Extension extension{mesh.origin,
                                      float(std::sqrt(radius) + .25),
                                      vertexOffset,
                                      {start, uint32_t(mesh.indices.size())}};
        auto &deck = mesh.deck;
        extension.maxPixelMetres = mesh.maxPixelMetres;
        if (deck.halfLength > 0) {
            if (!(deck.halfLength <= 31.875 && deck.halfWidth > 0 && deck.halfWidth <= 31.875 &&
                  deck.thickness > 0 && deck.thickness <= 15.9375 && std::isfinite(deck.angle) &&
                  std::abs(deck.centre.x) <= 64 && std::abs(deck.centre.y) <= 64 &&
                  std::abs(deck.centre.z) <= 512)) {
                throw std::runtime_error("Bad settlement shadow box");
            }
            extension.axis = snorm(std::cos(deck.angle)) | (snorm(std::sin(deck.angle)) << 16);
            extension.dimension = uint32_t(std::lround(8 * deck.halfLength)) |
                                  (uint32_t(std::lround(8 * deck.halfWidth)) << 8) |
                                  (uint32_t(std::lround(16 * deck.thickness)) << 16);
            extension.offset = snorm(deck.centre.x / 64.) | (snorm(deck.centre.y / 64.) << 16);
            extension.centreZ = float(deck.centre.z);
        }
        return extension;
    }

    void mass() {
        constexpr float inset = .29f;
        auto inner = [](float x, float y, float h = 1.f) {
            return Node{x, y, h, 0, -inset * x, -inset * y, 0};
        };
        for (float s : {-1.f, 1.f}) {
            quad(side, s > 0 ? py : ny, inner(s, s, -1), inner(-s, s, -1), inner(-s, s),
                 inner(s, s));
            auto n = s > 0 ? px : nx;
            quad(gable, n, inner(s, -s, -1), inner(s, s, -1), inner(s, s), inner(s, -s));
            tri(gable, n, inner(s, -s), inner(s, s), inner(s, 0));
            Node a{-s, s, 1, 0}, b{s, s, 1, 0}, c{s, 0, 1, 1}, d{-s, 0, 1, 1};
            quad(tiles, s > 0 ? upY : downY, b, a, d, c);
            auto lower = [](Node p) { return p.by(0, 0, -.17f); };
            quad(soffit, s > 0 ? underY : underMinusY, lower(a), lower(b), lower(c), lower(d));
            quad(fascia, s > 0 ? py : ny, lower(b), lower(a), a, b);
            quad(fascia, n, lower(c), lower(b), b, c);
            quad(fascia, s > 0 ? nx : px, lower(a), lower(d), d, a);
        }
        part = hearth;
        Node chimney{.36f, .12f, 1, 1};
        box(brick, chimney.by(-.25f, -.21f, -1.7f), chimney.by(.25f, .21f, .9f), false);
        part = full;
    }

    void mouldings() {
        detail = true;
        part = hearth;
        Node chimney{.36f, .12f, 1, 1};
        box(cap, chimney.by(-.31f, -.27f, .87f), chimney.by(.31f, .27f, .985f));
        box(cap, chimney.by(-.13f, -.13f, .98f), chimney.by(.13f, .13f, 1.14f), false);
        part = full;
        box(cap, {-1, 0, 1, 1, 0, -.083f, -.085f}, {1, 0, 1, 1, 0, .083f, .054f}, false);
        for (float s : {-1.f, 1.f}) {
            Node left{-1, s, 1, 0}, right{1, s, 1, 0};
            box(gutter, left.by(.025f, .045f * s - .065f, -.185f),
                right.by(-.025f, .045f * s + .065f, -.08f));
            Node pipe{s, s, 1, 0, -.55f * s, -.22f * s, 0};
            Node low = pipe;
            low.h = -1;
            box(gutter, low.by(-.042f, -.045f, 0), pipe.by(.042f, .045f, -.14f), false);
            box(gutter, pipe.by(-.042f, std::min(.27f * s, 0.f) - .045f, -.19f),
                pipe.by(.042f, std::max(.27f * s, 0.f) + .045f, -.11f));
        }
        part = porch;
        Node door{0, -1, 0, 0};
        box(timber, door.by(-1.36f, -1.06f, 2.29f), door.by(1.36f, .32f, 2.45f));
        box(cap, door.by(-1.43f, -1.1f, 2.45f), door.by(1.43f, .34f, 2.52f));
        for (float s : {-1.f, 1.f}) {
            box(timber, door.by(s * 1.14f - .065f, -.93f, .14f),
                door.by(s * 1.14f + .065f, -.8f, 2.31f), false);
        }
        part = landing;
        Node low = door;
        low.h = -1;
        box(footing, low.by(-1.21f, -.995f, 0), door.by(1.21f, .33f, .055f), false);
        box(boards, door.by(-1.28f, -1.05f, .046f), door.by(1.28f, .33f, .175f));
        // A part index selects the tread. The terminal tread lies on
        // the measured crossfall and the intermediate ones tilt gradually.
        for (unsigned i = 0; i < 8; i++) {
            part = Part(unsigned(firstTread) + i);
            auto left = low.by(-.715f, -1, 0), right = low.by(.715f, -1, 0);
            auto a = door.by(-.715f, -1, 0), b = door.by(.715f, -1, 0);
            auto c = b.by(0, 1, 0), d = a.by(0, 1, 0);
            quad(footing, pz, a, b, c, d);
            quad(footing, ny, left, right, b, a);
            quad(footing, px, right, right.by(0, 1, 0), c, b);
            quad(footing, nx, left.by(0, 1, 0), left, a, d);
        }
        part = landing;
        for (float sign : {-1.f, 1.f}) {
            float x = 1.14f * sign;
            box(timber, door.by(x - .058f, -.947f, .973f), door.by(x + .058f, .34f, 1.05f));
            box(timber, door.by(x - .041f, -.91f, .252f), door.by(x + .041f, .34f, .33f), false);
            for (int j = 0; j < 5; ++j) {
                float y = -.866f + .23f * j;
                float r = j ? .031f : .064f;
                box(timber, door.by(x - r, y - r, j ? .327f : .172f), door.by(x + r, y + r, .975f),
                    false);
            }
        }
        part = full;
    }
};
} // namespace

void Villages::create(const Gpu &gpu, const Terrain &field, Binding scene, const Image &shadow,
                      const Image &cloudShade, const Image &scatter, const Image &through,
                      std::span<const village::Structure> structures, const Image *cloudLayer,
                      const ContactLakes *lakes) {
    {
        std::vector<village::Enclosure> boxes;
        populate(field, roofs, &boxes, lakes, stairs);
        auto table = village::makeClearance(boxes);
        cover.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, table.data(),
                     table.size() * sizeof(uint32_t));
    }
    if (roofs.empty() && structures.empty()) {
        return;
    }
    Pattern pattern;
    pattern.mass();
    ranges[0] = {0, uint32_t(pattern.indices.size())};
    pattern.mouldings();
    ranges[1] = {0, uint32_t(pattern.indices.size())};
    // Eight vertices of the light's receiver volume. The shader expands its
    // horizontal bounds by the projected length of the solar ray.
    pattern.indices.insert(pattern.indices.end(),
                           {2, 3, 1, 2, 1, 0, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                            1, 3, 7, 1, 7, 5, 3, 2, 6, 3, 6, 7, 2, 0, 4, 2, 4, 6});
    for (auto &extra : structures) {
        extensions.push_back(pattern.extend(extra));
    }
    if (pattern.indices.size() % 2) {
        pattern.indices.push_back(0);
    }
    indexOffset = pattern.corners.size() * sizeof(Packed);
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    pattern.corners.data(), indexOffset, pattern.indices.data(),
                    pattern.indices.size() * sizeof(uint16_t));
    VkDeviceSize alignment = gpu.properties.limits.minStorageBufferOffsetAlignment;
    stride =
        ((roofs.size() + extensions.size()) * sizeof(Instance) + alignment - 1) & ~(alignment - 1);
    instances.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto mesh = storage(geometry);
    mesh.buffer.range = indexOffset;
    point = gpu.nearest;
    useCloudLayer = cloudLayer != nullptr;
    Binding clouds = slot(7, texture(cloudLayer ? *cloudLayer : cloudShade, gpu.linear));
    shade.graphics(
        gpu, "villages_shadow.vert", "villages_shadow.frag",
        {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_UNDEFINED, VK_CULL_MODE_FRONT_BIT, false, true},
        {scene, texture(shadow, point), storage(instances, stride), texture(shadow, gpu.repeat),
         texture(cloudShade, gpu.repeat), texture(scatter, gpu.linear), clouds},
        sizeof(F4));
    surface.graphics(gpu, "villages.vert", "villages.frag", {VK_FORMAT_R16G16B16A16_SFLOAT},
                     {scene, mesh, storage(instances, stride), texture(shadow, gpu.repeat),
                      texture(cloudShade, gpu.repeat), texture(scatter, gpu.linear),
                      texture(through, gpu.linear), clouds},
                     sizeof(F4));
}

uint32_t Villages::draw(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                        Image &depth, double density, double clearanceSquared) {
    if (roofs.empty() && extensions.empty()) {
        return 0;
    }
    auto size = hdr.extent;
    auto visible = packVisible(camera, size, static_cast<char *>(instances.ptr) + frame * stride,
                               density, clearanceSquared);
    if (!visible) {
        return 0;
    }
    F4 pixel{1.f / size.width, 1.f / size.height,
             float(2. * std::tan(camera.verticalFov * .5) / size.height), float(useCloudLayer)};
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
    if (shadows) {
        if (receivers[frame] != depth.view) {
            VkDescriptorImageInfo target{point, depth.view, sampled.layout};
            VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstSet = shade.sets[frame];
            write.dstBinding = 1;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo = &target;
            vkUpdateDescriptorSets(shade.device, 1, &write, 0, nullptr);
            receivers[frame] = depth.view;
        }
        if (depth.use.layout != sampled.layout) {
            depth.transition(cmd, sampled);
        }
        beginDrawing(cmd, &hdr, nullptr, false);
        shade.bind(cmd, frame, &pixel);
        for (auto &batch : batches) {
            if (batch.count) {
                vkCmdDrawIndexed(cmd, 36, batch.count, ranges[1].count, 0, batch.offset);
            }
        }
        for (size_t i = 0; i < extensions.size(); ++i) {
            auto &e = extensions[i];
            if (e.visible && e.dimension) {
                vkCmdDrawIndexed(cmd, 36, 1, ranges[1].count, 0, uint32_t(roofs.size() + i));
            }
        }
        vkCmdEndRendering(cmd);
    }
    beginDrawing(cmd, &hdr, &depth, false);
    surface.bind(cmd, frame, &pixel);
    for (int lod = levels - 1; lod >= 0; --lod) {
        if (auto count = batches[lod].count) {
            vkCmdDrawIndexed(cmd, ranges[lod].count, count, ranges[lod].start, 0,
                             batches[lod].offset);
        }
    }
    for (size_t i = 0; i < extensions.size(); ++i) {
        auto &e = extensions[i];
        if (e.visible) {
            vkCmdDrawIndexed(cmd, e.indices.count, 1, e.indices.start, e.firstVertex,
                             uint32_t(roofs.size() + i));
        }
    }
    vkCmdEndRendering(cmd);
    return visible;
}
} // namespace fly
