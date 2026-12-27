#include "sky.hpp"

namespace fly {
namespace {
constexpr V3 tint{1, .982, .965};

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

SkyTilt Irradiance::tilt(const SkyFrame &frame) const {
    V3 axis = unit({frame.sun.x, frame.sun.y, 0.}, east);
    auto sample = [&](const air::Scatter &field, double scale = 1., double w = 0.) {
        return pack(hadamard(field.atHeight(frame.sun.w, frame.sun.z), tint) * scale, w);
    };
    double sine2 = double(frame.sun.x) * frame.sun.x + double(frame.sun.y) * frame.sun.y;
    double sine = std::sqrt(sine2);
    return {sample(horizon, 1., axis.x),
            sample(first, sine, axis.y),
            sample(slope, sine),
            sample(second, sine2),
            sample(radial),
            sample(bend, sine),
            sample(quad, sine2)};
}

namespace {
struct ReceiverProjection {
    double radial, slope, bend, quad;
};

// Fourier-project max(0, a+b cos(phi)) on each sky ring. Subtract the
// exact pole and equator solutions. Least squares on the remaining terms
// only depends on the ray elevation, never on a scene or material.
ReceiverProjection receiverProjection(double mu, double horizontal) {
    double radial = 0., quad = 0., evenNorm = 0.;
    double aa = 0., ab = 0., bb = 0., odd1 = 0., odd3 = 0.;
    for (int i = 0; i < 32; ++i) {
        double z = (i + .5) / 32., side = 1 - z * z, l = std::sqrt(side);
        double a = mu * z, b = horizontal * l;
        double c = std::max(-1., -a / b), s = std::sqrt(1. - c * c), alpha = std::acos(c);
        double e0 =
            (a * alpha + b * s) / pi - mu * (.5 + .5 * z) - side * (horizontal / pi - .5 * mu);
        double e1 = b * ((alpha - s * c) / pi - .5);
        double e2 = (2. / (3. * pi)) * (b * s * s * s - side * horizontal);
        double v = side * z * z, u = l * z, w = u * z * z;
        radial += e0 * v;
        quad += e2 * v;
        evenNorm += v * v;
        aa += u * u;
        ab += u * w;
        bb += w * w;
        odd1 += u * e1;
        odd3 += w * e1;
    }
    double det = aa * bb - ab * ab;
    return {radial / evenNorm, (odd1 * bb - odd3 * ab) / det, (odd3 * aa - odd1 * ab) / det,
            quad / evenNorm};
}
} // namespace

// Along a sky ray the local solar cosine is affine in cos(azimuth).
// Interpolate the incident light in that cosine. Its product with the
// phase function through order two needs phase moments through order three.
void Irradiance::build(const air::Sun &sun, const air::Scatter &scatter) {
    constexpr int steps = 10, azimuths = 32;
    // Gauss-Legendre on cos(zenith). A vertical receiver gives grazing
    // directions the largest weight. The horizontal one barely sees them.
    constexpr double nodes[]{.1488743389816312, .4333953941292472, .6794095682990244,
                             .8650633666889845, .9739065285171717};
    constexpr double weights[]{.2955242247147529, .2692667193099963, .2190863625159820,
                               .1494513491505806, .0666713443086881};
    constexpr int width = air::Scatter::width, height = air::Scatter::height;
    constexpr double g = .8; // Cornette–Shanks, as in air.glsl

    struct RingPhase {
        double ray{}, particle{}, rayCos{}, particleCos{}, rayTwice{}, particleTwice{}, rayTriple{},
            particleTriple{};
    };

    double up[width], side[width];
    // Inverse of air::Scatter::atHeight's solar coordinate.
    double lo = (std::sqrt(.68) - .2) / 1.6;
    for (int x = 0; x < width; ++x) {
        double t = (1 + lo) * x / (width - 1) - lo;
        up[x] = std::clamp(t * (.2 + .8 * std::abs(t)), -.2, 1.);
        // The directional modes vanish at the zenith. Tabulate their
        // coefficients after dividing out sin(theta)^order. Approach
        // the removable singularity continuously on the final column.
        side[x] = std::max(.0001, std::sqrt(1 - up[x] * up[x]));
    }
    for (auto *f : {&table, &horizon, &first, &slope, &second, &radial, &bend, &quad}) {
        f->pixels.fill({});
    }
    for (int j = 0; j < 10; ++j) {
        double mu = .5 + .5 * (j < 5 ? -1. : 1.) * nodes[j % 5];
        double horizontal = std::sqrt(1. - mu * mu);
        double weight = weights[j % 5]; // Solid angle of ring divided by pi.
        auto projection = receiverProjection(mu, horizontal);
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
                ring[x].rayTwice += (2 * c * c - 1) * ray;
                ring[x].particleTwice += (2 * c * c - 1) * particle;
                ring[x].rayTriple += (4 * c * c - 3) * c * ray;
                ring[x].particleTriple += (4 * c * c - 3) * c * particle;
            }
        }
        for (int y = 0; y + 1 < height; ++y) {
            double h = air::top * y * y / ((height - 1.) * (height - 1.));
            double r = air::radius + h, length = air::toSpace(h, mu), start = 0;
            V3 through = air::white, sum[width]{}, c1[width]{}, c2[width]{};
            for (int i = 1; i <= steps; ++i) {
                double f = double(i) / steps, end = length * f * f;
                double d = .5 * (start + end), dt = end - start;
                start = end;
                // Two local density samples share one light evaluation. This
                // resolves the thin aerosol layer even on a grazing segment.
                auto altitude = [&](double s) {
                    return std::max(0., std::sqrt(r * r + s * (2 * r * mu + s)) - air::radius);
                };
                double step = std::sqrt(1. / 12.) * dt;
                double za = altitude(d - step), zb = altitude(d + step);
                double mieA = std::exp(-za / 1.2), mieB = std::exp(-zb / 1.2);
                double ra = std::exp(-za / 8.), rb = std::exp(-zb / 8.);
                double wa = air::mie * mieA + air::rayleigh.y * ra,
                       wb = air::mie * mieB + air::rayleigh.y * rb;
                d += step * (wb - wa) / (wb + wa);
                double z = altitude(d), distance = air::radius + z;
                V3 molecular = air::rayleigh * (.5 * (ra + rb));
                double m = .5 * (mieA + mieB), particle = air::mie * m;
                auto ozone = [](double hgt) {
                    return std::max(0., 1. - std::abs(hgt - 25.) / 15.);
                };
                V3 ext = molecular + air::white * (air::mieLoss * m) +
                         air::ozone * (.5 * (ozone(za) + ozone(zb)));
                V3 tr = air::expMinus(ext * dt);
                V3 integral{(1 - tr.x) / ext.x, (1 - tr.y) / ext.y, (1 - tr.z) / ext.z};
                auto w = hadamard(through, integral) * weight;
                auto secondary = hadamard(w, molecular + air::white * particle);
                through = hadamard(through, tr);
                double localUp = (r + d * mu) / distance;
                double lateral = d * horizontal / distance;
                for (int x = 0; x < width; ++x) {
                    auto &p = ring[x];
                    V3 P0 = molecular * p.ray + air::white * (particle * p.particle);
                    V3 P1 = molecular * p.rayCos + air::white * (particle * p.particleCos);
                    V3 P2 = molecular * p.rayTwice + air::white * (particle * p.particleTwice);
                    double u = localUp * up[x];
                    double delta = lateral * side[x];
                    constexpr double node = .8;
                    V3 a = sun.atHeight(z, u + delta * node);
                    V3 b = sun.atHeight(z, u - delta * node);
                    V3 ma = scatter.atHeight(z, u + delta * node);
                    V3 mb = scatter.atHeight(z, u - delta * node);
                    auto primary = hadamard(w, a + b) * .5;
                    auto gradient = hadamard(w, a - b) * (.5 / node);
                    V3 P3 = molecular * p.rayTriple + air::white * (particle * p.particleTriple);
                    sum[x] += hadamard(primary, P0) + hadamard(gradient, P1) +
                              hadamard(secondary, ma + mb) * .5;
                    c1[x] += hadamard(primary, P1) + .5 * hadamard(gradient, P0 + P2) +
                             hadamard(secondary, ma - mb) * (.25 / node);
                    c2[x] += hadamard(primary, P2) + .5 * hadamard(gradient, P1 + P3);
                }
            }
            for (int x = 0; x < width; ++x) {
                auto add = [&](air::Scatter &dest, V3 light, double scale) {
                    auto &v = dest.at(x, y);
                    v = pack(v.xyz() + light * scale, 1.);
                };
                add(table, sum[x], mu);
                // The first three Fourier coefficients of max(0,cos(phi))
                // are 1/pi, 1/2 and 2/(3 pi). Preserve their values on a
                // vertical wall and the exact isotropic term at both poles.
                add(horizon, sum[x], horizontal / pi - .5 * mu);
                c1[x] *= 1. / side[x];
                c2[x] *= 1. / (side[x] * side[x]);
                add(first, c1[x], .5 * horizontal);
                add(slope, c1[x], projection.slope);
                add(second, c2[x], (2. / (3. * pi)) * horizontal);
                add(radial, sum[x], projection.radial);
                add(bend, c1[x], projection.bend);
                add(quad, c2[x], projection.quad);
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
