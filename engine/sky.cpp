#include "sky.hpp"

namespace fly {
namespace {
struct Parameters {
    float height, cosSun, limb;
    int steps;
};
} // namespace

void Sky::create(const Gpu &gpu, VkExtent2D dims) {
    sun.build();
    scatter.build(sun);
    irradiance.build(sun, scatter);
    // The distant surface at the bottom of sky rays also needs E_sky/pi.
    // Three unused alpha rows carry its RGB values at zero altitude, sharing
    // the in-scattering texture's solar coordinate and linear sampler.
    for (int x = 0; x < scatter.width; ++x) {
        auto e = irradiance.table.at(x, 0);
        scatter.at(x, 0).w = e.x;
        scatter.at(x, 1).w = e.y;
        scatter.at(x, 2).w = e.z;
    }
    direct.upload(gpu, {sun.width, sun.height}, VK_FORMAT_R32G32B32A32_SFLOAT, sun.pixels.data(),
                  sizeof sun.pixels);
    indirect.upload(gpu, {scatter.width, scatter.height}, VK_FORMAT_R32G32B32A32_SFLOAT,
                    scatter.pixels.data(), sizeof scatter.pixels);
    view.create(gpu, dims, VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    builder.compute(gpu, "sky.comp",
                    {texture(direct, gpu.linear), texture(indirect, gpu.linear), output(view)},
                    sizeof(Parameters));
}

SkyFrame Sky::frame(Camera camera, double aspect, Light light) const {
    double h = std::clamp(camera.eye.z * .001, .00001, air::top - .1);
    V3 dir = unit(light.sun);
    constexpr V3 tint{1, .982, .965};
    V3 beam = hadamard(finiteSun(sun, h, dir.z).normal, tint);
    V3 diffuse = hadamard(irradiance.atHeight(h, dir.z), tint);
    return {camera.lens(aspect), pack(dir, h), pack(beam, std::asin(air::horizon(h))),
            pack(diffuse, light.exposure)};
}

void Sky::draw(VkCommandBuffer cmd, const SkyFrame &state, int steps) {
    view.transition(cmd, storeOnly);
    Parameters params{state.sun.w, state.sun.z, state.direct.w, steps};
    builder.bind(cmd, 0, &params);
    vkCmdDispatch(cmd, (view.extent.width + 7) / 8, (view.extent.height + 7) / 8, 1);
    view.transition(cmd, sampled);
}
// Integrate over the visible part of a uniform solar disc. The normalized
// elevation z = sin(theta) has probability density 2 cos²(theta)/pi in
// theta. Away from the limb two nodes reproduce its first two moments.
SolarBeam finiteSun(const air::Sun &sun, double h, double mu) {
    double limb = air::horizon(h);
    double width = solarRadius * std::sqrt(std::max(0., 1 - mu * mu));
    if (mu + width <= limb) return {};
    if (mu > limb + 2 * width) {
        return {.5 * (sun.atHeight(h, mu + .5 * width) + sun.atHeight(h, mu - .5 * width)), 1.};
    }
    constexpr double node[]{.1834346424956498, .5255324099163290, .7966664774136267, .9602898564975363};
    constexpr double weight[]{.3626837833783620, .3137066458778873, .2223810344533745, .1012285362903763};
    double cut = std::clamp((limb - mu) / width, -1., 1.);
    double start = std::asin(cut);
    double visible = (.5 * pi - start - cut * std::sqrt(1 - cut * cut)) / pi;
    double half = .5 * (.5 * pi - start);
    V3 flux{};
    for (int i = 0; i < 4; ++i) {
        for (double sign : {-1., 1.}) {
            double z = std::sin(start + half * (1 + sign * node[i]));
            flux += sun.atHeight(h, mu + z * width) * (weight[i] * (1 - z * z));
        }
    }
    return {flux * (2 * half / pi), visible};
}

// E_sky/pi = 2 integral_0^1 mu <L(mu,azimuth)> dmu. For each ring,
// integrate phase and phase*cos(azimuth) once per solar elevation. Along
// a ray the local solar cosine is affine in cos(azimuth). The first moment
// gives the exact azimuth average for a linear incident field. The green
// channel's molecular/aerosol ratio supplies one shared sampling direction.
void Irradiance::build(const air::Sun &sun, const air::Scatter &scatter) {
    constexpr int elevations = 8, steps = 10, azimuths = 32;
    constexpr int width = air::Scatter::width, height = air::Scatter::height;
    constexpr double delta = pi / (2 * elevations);
    constexpr double g = .8; // Cornette–Shanks, as in air.glsl
    struct RingPhase {
        double ray{}, particle{}, rayCos{}, particleCos{};
    };
    double up[width], side[width];
    // Inverse of air::Scatter::atHeight's solar coordinate.
    double lo = (std::sqrt(.68) - .2) / 1.6;
    for (int x = 0; x < width; ++x) {
        double t = (1 + lo) * x / (width - 1) - lo;
        up[x] = std::clamp(t * (.2 + .8 * std::abs(t)), -.2, 1.);
        side[x] = std::sqrt(1 - up[x] * up[x]);
    }
    table.pixels.fill({});
    for (int j = 0; j < elevations; ++j) {
        double theta = (j + .5) * delta;
        double mu = std::sin(theta), horizontal = std::cos(theta);
        // Exact projected area between two successive elevations.
        double weight = std::sin(2 * theta) * std::sin(delta);
        RingPhase ring[width]{};
        for (int a = 0; a < azimuths; ++a) {
            double c = std::cos(pi * (a + .5) / azimuths);
            for (int x = 0; x < width; ++x) {
                double nu = up[x] * mu + side[x] * horizontal * c;
                double k = 1 + g * g - 2 * g * nu;
                double ray = 3 * (1 + nu * nu) / (16 * pi * azimuths);
                double particle = ray * (2 * (1 - g * g) / (2 + g * g)) / (k * std::sqrt(k));
                ring[x].ray += ray;
                ring[x].particle += particle;
                ring[x].rayCos += c * ray;
                ring[x].particleCos += c * particle;
            }
        }
        for (int y = 0; y + 1 < height; ++y) {
            double h = air::top * y * y / ((height - 1.) * (height - 1.));
            double r = air::radius + h, length = air::toSpace(h, mu), start = 0;
            V3 through = air::white, sum[width]{};
            for (int i = 1; i <= steps; ++i) {
                double f = double(i) / steps, end = length * f * f;
                double d = .5 * (start + end), dt = end - start;
                start = end;
                double distance = std::sqrt(r * r + d * (2 * r * mu + d));
                double z = std::max(0., distance - air::radius);
                V3 molecular = air::rayleigh * std::exp(-z / 8.);
                double m = std::exp(-z / 1.2), particle = air::mie * m;
                V3 ext = molecular + air::white * (air::mieLoss * m) +
                         air::ozone * std::max(0., 1 - std::abs(z - 25) / 15.);
                V3 tr = air::expMinus(ext * dt);
                V3 integral{(1 - tr.x) / ext.x, (1 - tr.y) / ext.y, (1 - tr.z) / ext.z};
                auto w = hadamard(through, integral) * weight;
                auto secondary = hadamard(w, molecular + air::white * particle);
                through = hadamard(through, tr);
                double localUp = (r + d * mu) / distance;
                double lateral = d * horizontal / distance;
                for (int x = 0; x < width; ++x) {
                    auto &p = ring[x];
                    V3 scatterPhase = molecular * p.ray + air::white * (particle * p.particle);
                    double center = (p.rayCos * molecular.y + p.particleCos * particle) /
                                    scatterPhase.y;
                    double u = localUp * up[x];
                    V3 beam = sun.atHeight(z, u + lateral * side[x] * center);
                    sum[x] += hadamard(w, hadamard(beam, scatterPhase)) +
                              hadamard(secondary, scatter.atHeight(z, u));
                }
            }
            for (int x = 0; x < width; ++x) {
                auto &v = table.at(x, y);
                v = pack(v.xyz() + sum[x], 1.);
            }
        }
    }
}

void Receiver::create(const Gpu &gpu, Sky &sky, VkExtent2D dims) {
    static_assert(framesInFlight >= 2);
    view.create(gpu, dims, VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    // The builder has immutable descriptors, independent of flight slots.
    // Sky::draw always uses set zero. Specialise the second set's output
    // once to reuse the same shader, pipeline, and atmospheric inputs.
    auto dst = output(view);
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = sky.builder.sets[1];
    w.dstBinding = 2;
    w.descriptorCount = 1;
    w.descriptorType = dst.type;
    w.pImageInfo = &dst.image;
    vkUpdateDescriptorSets(gpu.device, 1, &w, 0, nullptr);
    invalidate();
}

bool Receiver::draw(VkCommandBuffer cmd, const Sky &sky, const SkyFrame &state,
                    double levelMetres, int steps) {
    float h = float(std::clamp(.001 * levelMetres, .00001, air::top - .1));
    if (lastHeight == h && lastSun == state.sun.z && lastSteps == steps) {
        return false;
    }
    lastHeight = h;
    lastSun = state.sun.z;
    lastSteps = steps;
    Parameters params{h, state.sun.z, float(std::asin(air::horizon(h))), steps};
    view.transition(cmd, storeOnly);
    sky.builder.bind(cmd, 1, &params);
    vkCmdDispatch(cmd, (view.extent.width + 7) / 8, (view.extent.height + 7) / 8, 1);
    view.transition(cmd, sampled);
    return true;
}
} // namespace fly
