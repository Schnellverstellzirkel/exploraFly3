#include "airfield_survey.hpp"
#include "approach_track.hpp"
#include "read_pack.hpp"
#include "traveler.hpp"
#include <cstdio>
#include <stdexcept>

using namespace fly;

namespace {
using vec3 = V3;
#include "../../shaders/traveler.inc"
#include "../../shaders/traveler_pane.inc"
#include "../../shaders/traveler_shaft.inc"

// Every 4x4 group of native pixels has an owner. Give the boundary
// on either side of the projected airframe its own label.
constexpr int scale = 4, width = 1920 / scale, height = 1080 / scale;
constexpr int count = width * height;
enum Label : uint8_t {
    Sky,
    Horizon,
    Land,
    Runway,
    Prop,
    PropEdge,
    Seal,
    Pad,
    Liner,
    Cowl,
    Pile,
    Compass,
    Deck,
    PanelFace,
    Latch,
    Lip,
    Bolt,
    EnamelEdge,
    RevealPart,
    Port,
    Labels
};
Label material(int p) {
    if (p == Gasket || p == RolledEdge)
        return Seal;
    if (p == Headliner || p == PadStitch || p == PadPiping || p == RoofPad)
        return Pad;
    if (p == Fastener)
        return Bolt;
    if (p == Reveal)
        return RevealPart;
    if (p <= Harness || p == CanopyPost)
        return Liner;
    if (p == CowlGasket)
        return EnamelEdge;
    if (p == Cowling)
        return Cowl;
    if (p == PanelLip)
        return Lip;
    if (p == Felt || p == DeckSlide)
        return Pile;
    if (p >= CompassCase && p <= CompassFace)
        return Compass;
    if (p >= ReceiverSide && p <= ReceiverPad)
        return Deck;
    if (p >= TopCover && p <= Indicator)
        return Latch;
    return PanelFace;
}

struct MaskRaster {
    std::array<uint8_t, count> tag{};
    std::array<float, count> depth{};

    // Inverse depth is affine over each projected triangle.
    void draw(V3 a, V3 b, V3 c, Label id) {
        int l = std::max(0, int(std::ceil(std::min({a.x, b.x, c.x}))));
        int t = std::max(0, int(std::ceil(std::min({a.y, b.y, c.y}))));
        int r = std::min(width - 1, int(std::floor(std::max({a.x, b.x, c.x}))));
        int bottom = std::min(height - 1, int(std::floor(std::max({a.y, b.y, c.y}))));
        if (l > r || t > bottom)
            return;
        b -= a;
        c -= a;
        double det = b.x * c.y - c.x * b.y;
        if (std::abs(det) < 1.e-10)
            return;
        for (int y = t; y <= bottom; ++y)
            for (int x = l; x <= r; ++x) {
                double u = ((x - a.x) * c.y - (y - a.y) * c.x) / det;
                double v = ((y - a.y) * b.x - (x - a.x) * b.y) / det;
                if (u < 0. || v < 0. || u + v > 1.)
                    continue;
                int k = y * width + x;
                double d = a.z + b.z * u + c.z * v;
                if (d > depth[k]) {
                    depth[k] = float(d);
                    tag[k] = id;
                }
            }
    }

    void interior(const traveler::Geometry &mesh, const ApproachView &view) {
        auto const &cam = view.camera;
        std::vector<V3> eye;
        eye.reserve(mesh.vertices.size());
        for (auto v : mesh.vertices)
            eye.push_back(cam.axes.local(view.cabin.axes.world(v.point.xyz()) +
                                         (view.cabin.centre - cam.eye)));
        for (size_t i = 0; i < mesh.indices.size(); i += 3) {
            V3 poly[4];
            unsigned n = 0;
            auto append = [&](V3 p) {
                poly[n++] = {(960. + 1575. * p.x / p.y) / scale - .5,
                             (540. - 1575. * p.z / p.y) / scale - .5, 1. / p.y};
            };
            auto a = eye[mesh.indices[i + 2]];
            for (size_t j = 0; j < 3; j++) {
                auto b = eye[mesh.indices[i + j]];
                if ((a.y >= cam.nearPlane) != (b.y >= cam.nearPlane))
                    append(a + (b - a) * ((cam.nearPlane - a.y) / (b.y - a.y)));
                if (b.y >= cam.nearPlane)
                    append(b);
                a = b;
            }
            auto id = material(int(mesh.vertices[mesh.indices[i]].point.w));
            for (unsigned j = 2; j < n; ++j)
                draw(poly[0], poly[j - 1], poly[j], id);
        }
    }

    // Follow the measured sensor scan and pitched chord in blade.glsl.
    // Isolate the interior from the sweep and a small optical margin.
    int propeller(const ApproachView &v, V3 slope, V3 eye) {
        auto ray = v.cabin.axes.local(v.camera.axes.world(slope));
        double den = dot(ray, axis);
        if (den <= .001)
            return -1;
        V3 p = eye - hub;
        p -= ray * (dot(p, axis) / den);
        double rr = norm2(p);
        if (rr > (radius + .02) * (radius + .02))
            return -1;
        double r = std::sqrt(rr);
        // The track stores radians per full frame. Convert to radians
        // per focal length before applying the curved scan, as in Approach.
        double sweepX = v.sweepX * (1575. / 1920.);
        double sweepY = v.sweepY * (1575. / 1080.);
        // Equisolid radius 2 sin(theta / 2) divided by tan(theta).
        double secant = std::sqrt(norm2(slope));
        double gain = std::sqrt(2. / (secant * (secant + 1.)));
        double angle = v.phase + (sweepX * slope.x - sweepY * slope.z) * gain;
        auto up = cross(right, axis);
        V3 tangent = right * std::cos(angle) - up * std::sin(angle);
        if (dot(p, cross(tangent, axis)) < 0.)
            tangent = -tangent;
        double a = std::abs(dot(p, tangent) - (centreSlope + centreBend * (r - .72)) * (r - .72));
        double tip = std::clamp((r - tipStart) / (radius - tipStart), 0., 1.);
        double u = std::max(0., (r - bladeBreak) / (radius - bladeBreak));
        double pitch = bladeLead / (std::max(double(pitchRoot), r) + pitchShift);
        double chord = (wideChord - taper * u * u) *
                       (1. - pitch * std::clamp(dot(ray, tangent) / den, -1., 1.)) *
                       std::sqrt(1. - tip * tip);
        // Freeze the nominal gate so labels are independent of metering.
        double margin = .5 * .00031 * v.radiansPerSecond * r + .012;
        if (a > .5 * chord + margin)
            return -1;
        return a + margin < .5 * chord && r < radius - .016 ? Prop : PropEdge;
    }

    void exterior(const ApproachView &v, const HeightSurvey &ground) {
        auto const &cam = v.camera;
        auto eye = v.cabin.axes.local(cam.eye - v.cabin.centre);
        double here = ground.sample(0.f, float(std::clamp(cam.eye.y, 0., 1829.)));
        std::array<uint8_t, count> out;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                int k = y * width + x;
                int nearest = 6;
                uint8_t id = tag[k];
                for (int j = std::max(0, y - 2); j <= std::min(height - 1, y + 2); ++j)
                    for (int i = std::max(0, x - 2); i <= std::min(width - 1, x + 2); ++i) {
                        int d = (j - y) * (j - y) + (i - x) * (i - x);
                        auto other = tag[j * width + i];
                        if (d < nearest && bool(other) != bool(tag[k])) {
                            nearest = d;
                            id = std::max(other, tag[k]);
                        }
                    }
                if (id) {
                    out[k] = id + (nearest < 6 ? Labels : 0);
                    continue;
                }
                V3 p{((x + .5) * scale - 960.) / 1575., 1., (540. - (y + .5) * scale) / 1575.};
                int blade = propeller(v, p, eye);
                if (blade >= 0) {
                    out[k] = uint8_t(blade);
                    continue;
                }
                V3 d = cam.axes.world(p);
                V3 ray = v.cabin.axes.local(d);
                // Same port return as approach_optics.glsl.
                if (ray.x < -.14) {
                    V3 bend = portCorner + .004 * portRight + .009 * portUp;
                    V3 hit = eye + ray * (dot(bend - eye, portNormal) /
                                          std::max(.10, dot(ray, portNormal)));
                    if (std::max(dot({-1., -.46, .72}, hit),
                                 dot({-.77450, -.62701, -.08374}, hit)) > .005) {
                        out[k] = Port;
                        continue;
                    }
                }
                // Reserve a horizon band for structures, distant trees
                // and relief. Use unnormalised slope in camera units.
                out[k] = d.z > .055 ? Sky : d.z > -.033 ? Horizon : Land;
                if (d.z >= 0.)
                    continue;
                // Intersect the runway's longitudinal grade, refining
                // against surveyed heights to account for the flare.
                double z = here;
                for (int it = 0; it < 4; ++it) {
                    double t = (z - cam.eye.z) / d.z;
                    double b = cam.eye.y + t * d.y;
                    double a = cam.eye.x + t * d.x;
                    if (t <= 0. || b > 2200. || b < -80. || std::abs(a) > 70.)
                        break;
                    if (it == 3 && b >= 0. && b < 1829. && std::abs(a) < 15.24)
                        out[k] = Runway;
                    z = ground.sample(0.f, float(std::clamp(b, 0., 1829.)));
                }
            }
        tag = out;
    }
};
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2)
        throw std::runtime_error("usage: survey-gaps classes.bin");
    ApproachTrack track;
    auto mesh = traveler::interior();
    auto raw = readPack("assets/kerrville.ground.zst", AirfieldSurvey::bytes, true);
    AirfieldSurvey land(raw);
    auto file = std::fopen(argv[1], "wb");
    if (!file)
        throw std::runtime_error("Cannot open class map");
    for (int k = 0; k < track.samples; ++k) {
        auto view = track.sample(double(k) / track.hz);
        MaskRaster buffer;
        buffer.interior(mesh, view);
        buffer.exterior(view, land.local());
        if (std::fwrite(buffer.tag.data(), 1, count, file) != count)
            throw std::runtime_error("Short write");
    }
    return std::fclose(file) != 0;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
