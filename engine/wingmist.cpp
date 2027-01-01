#include "wingmist.hpp"
#include "foil.hpp"
#include "renderer.hpp"
#include "sweep.hpp"
#include "wing.hpp"
#include <cstring>

namespace fly {
namespace vapor {
namespace {
constexpr double interval = .008;
constexpr double lifetime = Wake::limit * interval;

// Smooth spatial humidity variations shared across all stations, at
// scales larger than the cloud texture resolved during integration.
double cell(V3 p) {
    auto x = int64_t(std::floor(p.x)), y = int64_t(std::floor(p.y)), z = int64_t(std::floor(p.z));
    double u = ramp(0., 1., p.x - x), v = ramp(0., 1., p.y - y), w = ramp(0., 1., p.z - z);
    auto at = [](int64_t i, int64_t j, int64_t k) {
        uint32_t h =
            uint32_t(i) * 0x9e3779b9u + uint32_t(j) * 0x86d516e5u + uint32_t(k) * 0x6a09e667u;
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        h *= 0x846ca68bu;
        return (h ^ (h >> 16)) * (2. / 4294967296.) - 1.;
    };
    auto row = [&](int64_t j, int64_t k) { return std::lerp(at(x, j, k), at(x + 1, j, k), u); };
    return std::lerp(std::lerp(row(y, z), row(y + 1, z), v),
                     std::lerp(row(y, z + 1), row(y + 1, z + 1), v), w);
}

// Cloud base gives an estimate of lifting condensation level. Vary that
// deficit in air coordinates shared by both wings. Nothing is integrated
// from t * aircraftSpeed, which would slide when the aircraft accelerates.
struct Moisture {
    V3 parcel;
    double deficit;
    V3 stretch;

    double margin(V3 offset, double cooling) const {
        V3 p = parcel + offset;
        return cooling - deficit + 1.80 * cell(p / 23.) + 1.05 * cell(p / 8.5) +
               .48 * cell(p / 3.2);
    }
};

// Liquid water per kelvin of supersaturation near 280 K, capped for
// short residence over the chord. Approximate 2.5 um droplets.
double extinction(double margin) {
    constexpr double crossSection = (3. * 2.1) / (4. * 1000. * 2.5e-6);
    return crossSection * .00043 * std::clamp(margin, 0., 2.4);
}

V3 surface(double x, double chord, double side, double boost) {
    auto s = wyvern::wingSection(x);
    double height = side * wyvern::halfThickness(chord, s.thickness) +
                    4. * s.camber * chord * (1. - chord) + (.30 - chord) * std::tan(s.incidence);
    return wyvern::sweptPoint({x, s.leading - s.chord() * chord, s.level + s.chord() * height},
                              boost);
}

// Station load follows an elliptical span distribution, normalized to
// the wing's lift. Support follows the actual section, twist and sweep.
int sheet(const AirView &craft, const Moisture &air, Point eye, double side, double span,
          double loadDrop, double dynamicDrop, double gain, Volume *out) {
    int count = 0;
    for (double station : {1.65, 2.52, 3.42, 4.31, 5.19, 5.98}) {
        double x = span * station;
        auto foil = wyvern::wingSection(x);
        double r = 2. * x / Wyvern::span;
        double lift =
            4. * Wyvern::area / (pi * Wyvern::span * foil.chord()) * std::sqrt(1. - r * r);
        V3 leading = craft.axes.world(surface(x, .23, side, craft.boost));
        double cooling = .655 * lift * loadDrop + dynamicDrop;
        double margin = air.margin(leading, cooling);
        double sigma = gain * extinction(margin);
        if (sigma < .0005) {
            continue;
        }
        // A chord-scale pressure mode decays away from the surface as
        // exp(-pi*z/chord). Estimate where cooling falls below the
        // local dew spread. A thin skin can grow into a detached lobe.
        double spread = std::max(.52, cooling - margin);
        double wet = std::clamp(std::log(cooling / spread) / pi, 0., .80);
        double chord = .225 + .48 * wet;
        V3 a = surface(x - .08, chord, side, craft.boost);
        V3 b = surface(x + .08, chord, side, craft.boost);
        V3 along = unit(b - a);
        V3 forward = unit(surface(x, chord - .06, side, craft.boost) -
                          surface(x, chord + .06, side, craft.boost));
        V3 normal = unit(cross(along, forward), zenith);
        forward = cross(normal, along);
        double height = .065 + .58 * foil.chord() * wet;
        V3 centre = surface(x, chord, side, craft.boost) + normal * (side * .68 * height);
        double reach = foil.chord() * (.21 + .63 * wet);
        out[count++] = {pack((craft.centre - eye) + craft.axes.world(centre), sigma),
                        pack(craft.axes.world(along) * (.99 + .71 * wet), air.stretch.x),
                        pack(craft.axes.world(forward) * reach, air.stretch.y),
                        pack(craft.axes.world(normal) * height, air.stretch.z)};
    }
    return count;
}

void shed(Wake &w, Parcel p) {
    if (p.extinction <= .0005) {
        return;
    }
    w.count = std::min(w.count + 1, Wake::limit);
    std::move_backward(w.parcels.begin(), w.parcels.begin() + w.count - 1,
                       w.parcels.begin() + w.count);
    w.parcels.front() = p;
}

// Keep a fixed duration of history even through the rapid acceleration
// under exploration boost. A parcel stores the velocity of the source
// at release, so a detached core does not turn with the aircraft.
void advance(Wake &w, Parcel tip, const AirView &craft, bool reset, bool pending) {
    double mark = std::floor(tip.birth / interval);
    auto &old = w.previous;
    double dt = tip.birth - old.birth;
    if (reset) {
        w.count = 0;
        // A seek or first view has no path history. Estimate the short
        // missing arc from the current velocity and normal acceleration.
        if (tip.extinction > 0.) {
            V3 acceleration = (craft.axes.up * craft.load - zenith) * gravity;
            for (int i = Wake::limit - 1; i >= 0; --i) {
                auto p = tip;
                p.birth = (mark - i) * interval;
                double age = tip.birth - p.birth;
                p.origin += (.5 * age * acceleration - craft.velocity) * age;
                p.tangent -= acceleration * age;
                shed(w, p);
            }
        }
    } else if (pending && dt > 0.) {
        while (w.count && tip.birth - w.parcels[w.count - 1].birth >= lifetime) {
            --w.count;
        }
        int samples = std::min(int(mark - std::floor(old.birth / interval)), Wake::limit);
        V3 velocity = (tip.origin - old.origin) / dt;
        for (int i = samples - 1; i >= 0; --i) {
            double birth = (mark - i) * interval;
            double f = (birth - old.birth) / dt;
            V3 drift = old.drift + (tip.drift - old.drift) * f;
            shed(w, {old.origin + (tip.origin - old.origin) * f, drift, velocity - drift, birth,
                     std::lerp(old.radius, tip.radius, f),
                     std::lerp(old.extinction, tip.extinction, f)});
        }
    }
    old = tip;
}

int trail(const Wake &wake, Point eye, double time, Volume *out) {
    int count = 0;
    for (int i = 0; i < wake.count; ++i) {
        const auto &p = wake.parcels[i];
        double age = time - p.birth;
        double radius = p.radius + .21 * age;
        // The integral of (1-x^2)^2 on [-1,1] is 16/15. Normalize for
        // overlapping supports, core expansion and evaporation.
        double fade = ramp(0., .011, age) * (1. - ramp(.028, lifetime, age));
        double ratio = p.radius / radius;
        double sigma = p.extinction * fade * (15. / (16. * 1.6)) * ratio * ratio;
        if (sigma < .0005) {
            continue;
        }
        V3 along = unit(p.tangent);
        double spacing = interval * std::max(1., length(p.tangent));
        V3 right = unit(cross(along, zenith), east);
        out[count++] = {pack(p.at(time) - eye, sigma), pack(along * (1.6 * spacing)),
                        pack(right * radius), pack(cross(along, right) * radius)};
    }
    return count;
}
} // namespace

int Field::update(const AirView &craft, const Weather &weather, double time, Point eye,
                  Volume *out) {
    bool pending = wakes[0].count || wakes[1].count || wakes[0].previous.extinction > 0. ||
                   wakes[1].previous.extinction > 0.;
    double load = std::abs(craft.load);
    double gap = weather.base - craft.altitude;
    bool possible = weather.cover > .16 && craft.speed > 68. && gap > -2048. &&
                    (load > 1.85 || craft.speed > 205.);
    if (!pending && !possible) {
        last = time;
        centre = craft.centre;
        return 0;
    }
    double dt = time - last;
    bool reset = last < 0. || dt < 0. || dt > .21 ||
                 length(craft.centre - centre) > 5. + 1.6 * dt * std::max(100., craft.speed);
    last = time;
    centre = craft.centre;
    double side = std::copysign(1., craft.load);
    double sound = speedOfSound(craft.altitude);
    double mach = craft.speed / sound;
    double turn = ramp(1.85, 2.85, load) * (1. - ramp(.71, .98, mach));
    double transonic = ramp(.73, .98, mach) * (1. - ramp(1.01, 1.26, mach));
    double gain = ramp(.16, .40, weather.cover) * (1. - ramp(290., 2048., -gap)) *
                  ramp(68., 96., craft.speed) * std::max(turn, transonic);

    // From isentropic expansion and the local derivative of saturation
    // vapour pressure. Convert a pressure drop to lost dew-point spread.
    double rho = airDensity(craft.altitude);
    double pressure = sound * sound * rho / 1.4;
    double temp = pressure / (287.05 * rho);
    double cooling = ((2. / 7.) * temp - (461.5 / 2.5e6) * temp * temp) / pressure;
    double lift = load * gravity * Wyvern::mass / Wyvern::area;
    double q = .5 * rho * craft.speed * craft.speed;
    double loadDrop = cooling * std::min(lift, .19 * pressure);
    double dynamicDrop = cooling * std::min(q * (.078 + .105 * transonic), .13 * pressure);
    Moisture air{(craft.centre - Point{}) - weather.offset - weather.wind * time,
                 .008 * std::max(0., gap) + 8. * std::max(0., .45 - weather.cover), {}};
    if (!possible || air.deficit > loadDrop + dynamicDrop + 3.33) {
        gain = 0.;
    }
    if (!pending && gain == 0.) {
        return 0;
    }
    // Bernoulli gives the local velocity ratio sqrt(1 + deltaP/q).
    // Compress the inverse flow map by its reciprocal. Use a single
    // value across adjacent stations so the same eddy crosses both.
    double suction = (.655 * loadDrop + dynamicDrop) / std::max(.01, cooling * q);
    air.stretch = unit(craft.velocity - weather.wind, craft.axes.forward) *
                  (1. - 1. / std::sqrt(1. + suction));
    double induced = lift / (std::max(1., q) * pi * Wyvern::efficiency * Wyvern::aspect);
    V3 descent = craft.axes.up * (-side * craft.speed * std::min(.10, .42 * induced));
    V3 drift = weather.wind + descent;
    V3 tangent = craft.velocity - drift;
    int count = 0;
    for (int k = 0; k < 2; ++k) {
        double span = k ? 1. : -1.;
        V3 tip = craft.axes.world(surface(span * 6.50, .64, side, craft.boost));
        double margin = air.margin(tip, .85 * loadDrop + dynamicDrop);
        double sigma = gain * extinction(margin);
        double radius = .045 + .066 * ramp(.0, 2.8, margin);
        auto &wake = wakes[k];
        tip += (craft.axes.up * side + craft.axes.right * span) * (.58 * radius);
        advance(wake, {craft.centre + tip, drift, tangent, time, radius, sigma}, craft, reset,
                pending);
        count += trail(wake, eye, time, out + count);
        if (gain > 0.) {
            count += sheet(craft, air, eye, side, span, loadDrop, dynamicDrop, gain, out + count);
            if (sigma > .0005) {
                // Growing tip core at the trailing edge before roll-up.
                V3 along = unit(tangent, craft.axes.forward);
                V3 across = unit(cross(along, craft.axes.up), craft.axes.right);
                double spacing = interval * craft.speed;
                out[count++] = {pack((craft.centre - eye) + tip - along * (.45 * spacing), sigma),
                                pack(across * (2.1 * radius)), pack(along * (1.17 * spacing)),
                                pack(cross(across, along) * (1.6 * radius))};
            }
        }
    }
    return count;
}
} // namespace vapor

void WingMist::create(const Gpu &gpu, Binding scene, const Image &depth, const Image &shadow,
                      const Clouds &clouds, const Image &aircraftMap, const Image &surround) {
    VkDeviceSize alignment = gpu.properties.limits.minStorageBufferOffsetAlignment;
    stride =
        (sizeof(vapor::Volume) * vapor::Field::capacity + alignment - 1) / alignment * alignment;
    // Share vertices so each instance needs just eight light probes.
    // The static cube indices follow the two per-frame storage ranges.
    constexpr uint16_t cube[] = {1, 3, 7, 1, 7, 5, 4, 6, 2, 4, 2, 0,
                                 2, 6, 7, 2, 7, 3, 1, 5, 4, 1, 4, 0,
                                 4, 5, 7, 4, 7, 6, 2, 3, 1, 2, 1, 0};
    volumes.create(gpu, framesInFlight * stride + sizeof cube,
                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, true);
    std::memcpy(static_cast<char *>(volumes.ptr) + framesInFlight * stride, cube, sizeof cube);
    Raster mode{VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_UNDEFINED, VK_CULL_MODE_FRONT_BIT, false,
                true};
    pass.graphics(gpu, "wingmist.vert", "wingmist.frag", mode,
                  {scene, storage(volumes, stride), texture(depth, gpu.nearest),
                   texture(shadow, gpu.repeat), texture(clouds.shade, gpu.repeat),
                   texture(clouds.eddies, gpu.repeat), texture(aircraftMap, gpu.nearest),
                   texture(surround, gpu.linear)});
}

bool WingMist::draw(VkCommandBuffer cmd, uint32_t frame, const Scene &scene, Image &hdr,
                    Image &depth) {
    auto *out =
        reinterpret_cast<vapor::Volume *>(static_cast<char *>(volumes.ptr) + frame * stride);
    int count = air.update(scene.aircraft, scene.weather, scene.time, scene.camera.eye, out);
    if (!count) {
        return false;
    }
    depth.transition(cmd, sampled);
    beginDrawing(cmd, &hdr, nullptr, false);
    pass.bind(cmd, frame);
    vkCmdBindIndexBuffer(cmd, volumes.handle, framesInFlight * stride, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(cmd, 36, count, 0, 0, 0);
    vkCmdEndRendering(cmd);
    return true;
}
} // namespace fly
