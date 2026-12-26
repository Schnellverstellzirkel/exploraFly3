// Validate the production GLSL against independent path and sky integrals.
#include "frames.hpp"
#include "space.hpp"
#include <array>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
struct Case {
    F4 n, v, l, choice;
    F4 standBeam, standSky, crownBeam, crownSky, shadeBeam, shadeSky, swapped, branchBeam,
        branchSky, gradientSky, shellBeam, shellSky, atlasBeam, atlasSky, coverage;
};

constexpr int count = 16384;

struct Leaves {
    V3 reflection, transmission;
};

constexpr Leaves leaf[3] = {
    // Measured leaves and branches, D65. See research/botanics.
    {{.0928222, .1222134, .0489364}, {.0531086, .0687374, .030974}},
    {{.1457665, .1676734, .092751}, {.0471173, .0657077, .0144365}},
    {{.1132045, .1344592, .0678794}, {.0448183, .0624217, .0030163}},
};
constexpr Leaves stand[3] = {
    {{.0555210, .0608391, .0193819}, {.0317666, .0342182, .0122676}},
    {{.0858272, .0845484, .0362310}, {.0277426, .0331327, .0056393}},
    {{.0931054, .1053952, .0328612}, {.0368609, .0489290, .0014602}},
};

Leaves materials(V3 mix, const Leaves (&set)[3]) {
    auto part = [mix](V3 a, V3 b, V3 c) { return a * (1 - mix.x - mix.y) + b * mix.x + c * mix.y; };
    return {part(set[0].reflection, set[1].reflection, set[2].reflection),
            part(set[0].transmission, set[1].transmission, set[2].transmission)};
}

V3 phase(double c, Leaves a) {
    double angle = std::acos(std::clamp(c, -1., 1.));
    const double ross = 2 / (3 * pi) * (std::sin(angle) + (pi * .5 - angle) * c);
    return a.reflection * (ross + c / 3) + a.transmission * (ross - c / 3);
}

double overlap(double c) {
    return 1 / (1 + std::acos(std::clamp(c, -1., 1.)) / rad(1.5));
}

double geometric(double c) {
    return 1 / (1 + 2 * (1 - c) / (.27 * .27));
}

double sharedPath(double c) {
    double broad = .27 / (.27 + std::sqrt(std::max(0., 2 - 2 * c)));
    return .5 * (1 + c) * std::lerp(overlap(c), broad, .6144665);
}

V3 shellResponse(V3 q, V3 v, V3 l, int species) {
    constexpr double limits[3] = {.91191958, .89631771, .95046305};
    constexpr double levels[3] = {.52074679, .57399192, .57910959};
    constexpr double slopes[3] = {.00549919, -.09547025, -.10776937};
    double c = dot(v, l), g = q.x * (l.x - v.x) + q.y * (l.y - v.y);
    double access = levels[species] + slopes[species] * q.z - .08419467 * c + .41000545 * g -
                    .14780829 * std::pow(l.z, 3) + .38590856 * q.z * std::pow(l.z, 3) -
                    .09511894 * v.z * v.z - .17944162 * q.z * v.z + .11018023 * v.z +
                    .14113679 * g * c;
    double tr = std::lerp(access, limits[species], overlap(c));
    return phase(c, leaf[species]) * std::clamp(tr, 0., 1.);
}

V3 atlasResponse(double height, V3 v, V3 l, int species, V3 gradient, double access) {
    double c = dot(v, l), d = std::sqrt(std::max(0., 2. - 2. * c));
    double u = dot(gradient, l), t = dot(gradient, v), h = std::clamp(height, -1., 1.);
    double attenuation = .0244312 + .544669 * access + .4025627 * dot(gradient, gradient) +
                         .0418079 * c + u * (1.1436227 + .244906 * c) +
                         t * (-.2722993 - 1.0883181 * c + .2616921 * v.z) +
                         std::pow(l.z, 3) * (-.399727 + .0789957 * h + .6193438 * access) +
                         .4648401 * (1. - access) / (1. + d / .27);
    return phase(c, leaf[species]) *
           std::clamp(std::lerp(attenuation, .9621816, overlap(c)), 0., 1.);
}

V3 opacityResponse(V3 q, V3 v, int species) {
    constexpr double side[] = {.47619971, .55312225, .60796696};
    constexpr double aspect[] = {6.8 / 2.35, 4.832 / 2.45, 2.};
    constexpr double k[][4] = {{1.0080543, .74476502, -.12978745, -.37790595},
                               {1.5042636, .79520293, 2.25860231, 1.93241567},
                               {1.6854494, .96291972, 2.02240319, 2.08125042}};
    V3 ref = unit({v.x, v.y, v.z * aspect[species]});
    auto a = k[species];
    double s = std::max(0., dot(q, v)), depth = 0.;
    // Simpson is exact for the quadratic density along this chord.
    for (int i = 0; i < 3; ++i) {
        double z = q.z - s * i * v.z;
        depth +=
            (i == 1 ? 4. : 1.) * (a[0] + a[1] * ref.z * ref.z + a[2] * z + a[3] * (z * z - .2));
    }
    return {side[species] + .18295905 * v.z * v.z, 1 - std::exp(-s * depth / 6.), 0.};
}

V3 canopy(double u, double v, double c, Leaves a, Leaves unoccluded) {
    auto scaled = [](double t) { return t > .5 ? t : .25 + t * t; };
    double w = geometric(c);
    V3 p = phase(c, a) * (1 - w) + phase(c, unoccluded) * w;
    return p * ((1 + overlap(c)) * std::max(u, 0.) /
                (scaled(std::max(u, 0.)) + scaled(std::max(v, 0.))));
}

V3 crown(double u, double v, double c, Leaves a, int nodes = 64) {
    // Midpoint integration over the whole view chord with exponential
    // incident and exit shading. Normalize by hit probability.
    double sum = 0, hit = 0, g = overlap(c);
    for (int j = 0; j < nodes; ++j) {
        double s = (2 * j + 1) * v / nodes;
        double q = u - s * c;
        double t = std::sqrt(std::max(0., q * q + s * (2 * v - s))) - q;
        double w = std::exp(-.825 * s);
        hit += w;
        sum += w * std::exp(-.825 * (t - g * std::min(s, t)));
    }
    return phase(c, a) * (sum / hit);
}

// Forward scatter returned to the lower hemisphere for each interception.
V3 shade(V3 mix, double lai, double z) {
    constexpr double escape[] = {.64, .59, 1};
    double area[] = {1 - mix.x - mix.y, mix.x, mix.y};
    V3 loss{};
    for (int i = 0; i < 3; ++i) {
        auto optical = [&](double r, double t) {
            double gain = escape[i] / (1 - (1 - escape[i]) * (r + t));
            double down = gain * (.5 * (r + t) - z * (r - t) / 3);
            return area[i] * (1 - down);
        };
        auto [r, t] = leaf[i];
        loss += V3{optical(r.x, t.x), optical(r.y, t.y), optical(r.z, t.z)};
    }
    double anisotropy = .4250352 * (1 - mix.y) + .0368654 * mix.y;
    double projected = 1 + anisotropy * (.16608382046882916 - std::pow(z, 8));
    loss *= -.5 * lai * projected / z;
    return {std::exp(loss.x), std::exp(loss.y), std::exp(loss.z)};
}

V3 spherical(double z, double phi) {
    double s = std::sqrt(std::max(0., 1 - z * z));
    return {s * std::cos(phi), s * std::sin(phi), z};
}

struct Error {
    double sum{}, squared{}, peak{};
    int samples{};

    void add(V3 sensor, V3 ref) {
        if (!std::isfinite(length(sensor)) || std::min({sensor.x, sensor.y, sensor.z}) < -.00001 ||
            std::max({sensor.x, sensor.y, sensor.z}) > 1.00001) {
            throw std::runtime_error("Unphysical canopy output");
        }
        auto d = sensor - ref;
        sum += norm2(ref);
        squared += norm2(d);
        peak = std::max({peak, std::abs(d.x), std::abs(d.y), std::abs(d.z)});
        ++samples;
    }

    bool check(const char *label, double relative, double maximum) const {
        double r = std::sqrt(squared / std::max(sum, 1.e-20));
        std::printf("  %s  RMS %.6f (%5.2f%%) · max abs %.6f\n", label,
                    std::sqrt(squared / (3 * samples)), 100 * r, peak);
        return r < relative && peak < maximum;
    }
};

bool compare(const Case *cases) {
    Error directStand, directCrown, skyStand, skyCrown, directShade, skyShade, reciprocal, branch,
        branchSky, gradientSky, shellBeam, shellSky, atlasBeam, atlasSky, coverage;
    for (int i = 0; i < count; ++i) {
        const auto &q = cases[i];
        V3 n = unit(q.n.xyz()), v = unit(q.v.xyz()), l = unit(q.l.xyz());
        V3 shell = n - 2 * std::min(0., dot(n, v)) * v;
        Leaves far = materials(q.choice.xyz(), stand), open = materials(q.choice.xyz(), leaf),
               near = leaf[i % 3];
        double nv = std::max(0., dot(n, v)), sv = std::abs(dot(n, v)), c = dot(l, v);
        directStand.add(q.standBeam.xyz(), canopy(dot(n, l), nv, c, far, open));
        auto clump = crown(dot(shell, l), sv, c, near);
        directCrown.add(q.crownBeam.xyz(), clump * q.choice.w);
        double conditional = q.choice.w + (1 - q.choice.w) * sharedPath(c);
        branch.add(q.branchBeam.xyz(), clump * conditional);
        V3 atlasGradient{n.x * .35, n.y * .35, 0.};
        atlasBeam.add(q.atlasBeam.xyz(), atlasResponse(shell.z, v, l, i % 3, atlasGradient, .5));
        coverage.add(q.coverage.xyz(), opacityResponse(shell, v, i % 3));
        shellBeam.add(q.shellBeam.xyz(), shellResponse(shell, v, l, i % 3));
        reciprocal.add(q.swapped.xyz() * std::max(0., dot(n, l)), q.standBeam.xyz() * nv);
        directShade.add(q.shadeBeam.xyz(), shade(q.choice.xyz(), q.n.w, std::max(.0001, l.z)));
        if (i < 1024) {
            V3 flux{};
            constexpr int samples = 256;
            for (int j = 0; j < samples; ++j) {
                double z = (j + .5) / samples;
                flux += shade(q.choice.xyz(), q.n.w, z) * (2 * z / samples);
            }
            skyShade.add(q.shadeSky.xyz(), flux);
        }
        if (i >= 96) {
            continue;
        }
        V3 horizon{}, dome{}, joint{}, gradient{}, shellDome{}, atlasDome{};
        double access = (i % 7) / 6.;
        double slope = std::min(access, 1. - access);
        // Stand response is normalized to the terrain's local hemisphere.
        // Clump response is normalized to the world upper hemisphere.
        constexpr int row = 28, col = 64;
        for (int j = 0; j < row; ++j) {
            double z = (j + .5) / row;
            for (int k = 0; k < col; ++k) {
                V3 d = spherical(z, 2 * pi * (k + .5) / col);
                double cosine = z * nv + d.x * std::sqrt(std::max(0., 1 - nv * nv));
                horizon += canopy(z, nv, cosine, far, open);
                V3 response = crown(dot(shell, d), sv, dot(v, d), near, 20);
                dome += response;
                atlasDome += atlasResponse(shell.z, v, d, i % 3, atlasGradient, .5);
                shellDome += shellResponse(shell, v, d, i % 3);
                double shared = sharedPath(dot(v, d));
                joint += response * (access + (1 - access) * shared);
                double g = n.x * d.x + n.y * d.y + n.z * (z * z * z - .25);
                double q1 = std::clamp(access + slope * g, 0., 1.);
                gradient += response * (q1 + (1 - q1) * shared);
            }
        }
        skyStand.add(q.standSky.xyz(), horizon * (2. / (row * col)));
        shellSky.add(q.shellSky.xyz(), shellDome * (2. / (row * col)));
        atlasSky.add(q.atlasSky.xyz(), atlasDome * (2. / (row * col)));
        skyCrown.add(q.crownSky.xyz(), dome * (2. * q.choice.z / (row * col)));
        branchSky.add(q.branchSky.xyz(), joint * (2. / (row * col)));
        gradientSky.add(q.gradientSky.xyz(), gradient * (2. / (row * col)));
    }
    bool result = directStand.check("stand beam", .005, .002);
    result &= skyStand.check("stand sky ", .003, .0005);
    result &= reciprocal.check("reciprocal", .00001, .000001);
    result &= directCrown.check("crown beam", .018, .006);
    result &= shellBeam.check("shell beam", .004, .0005);
    result &= shellSky.check("shell sky ", .012, .0025);
    result &= atlasBeam.check("atlas beam", .004, .0005);
    result &= atlasSky.check("atlas sky ", .08, .01);
    result &= coverage.check("coverage  ", .00001, .000003);
    result &= branch.check("branch sun", .018, .006);
    result &= branchSky.check("branch sky", .035, .005);
    result &= gradientSky.check("sloped sky", .04, .005);
    result &= skyCrown.check("crown sky ", .024, .006);
    result &= directShade.check("shade beam", .00001, .000002);
    result &= skyShade.check("shade sky ", .003, .001);
    return result;
}

void barrier(VkCommandBuffer cmd, bool host) {
    VkMemoryBarrier2 memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    memory.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    memory.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    memory.dstStageMask =
        host ? VK_PIPELINE_STAGE_2_HOST_BIT : VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    memory.dstAccessMask = host ? VK_ACCESS_2_HOST_READ_BIT : VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &memory;
    vkCmdPipelineBarrier2(cmd, &d);
}

bool check(const Gpu &gpu) {
    Buffer samples;
    samples.create(gpu, sizeof(Case) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto values = static_cast<Case *>(samples.ptr);
    unsigned seed = 4037;
    auto random = [&]() {
        seed = 1664525u * seed + 1013904223;
        return double(seed >> 8) / 16777216.;
    };
    auto direction = [&](double low) {
        double azimuth = 2 * pi * random();
        return spherical(low + (1 - low) * random(), azimuth);
    };
    for (int i = 0; i < count; ++i) {
        auto &q = values[i];
        V3 n = direction(-1), v = direction(-1), l = direction(0);
        switch ((i / 3) % 16) {
        case 0:
            n = v = l = zenith;
            break;
        case 1:
            n = zenith;
            v = l = east;
            break;
        case 2:
            n = v = l;
            break;
        case 3:
            v = -l;
            break;
        case 4:
            v = unit(l + .0001 * east);
            break;
        case 5:
            v = unit(l + .02 * east);
            break;
        case 6:
            n = -zenith;
            break;
        default:
            break;
        }
        q.n = pack(n, 6. * ((i * 7919) % count) / (count - 1));
        q.v = pack(v);
        q.l = pack(l);
        double pine = random(), birch = (1 - pine) * random();
        if (i < 96) {
            pine = (i % 3) == 1;
            birch = (i % 3) == 2;
        }
        double beam = i < 96 ? 1. : random();
        q.choice = pack({pine, birch, i < 96 ? 1. : random()}, beam);
    }
    Pass pass;
    pass.compute(gpu, "botanicscheck.comp", {storage(samples)});
    auto cmd = gpu.begin();
    pass.bind(cmd, 0);
    vkCmdDispatch(cmd, count / 64, 1, 1);
    barrier(cmd, true);
    gpu.finish(cmd);
    return compare(values);
}

void costs(const Gpu &gpu) {
    if (!gpu.timerBits) {
        return;
    }
    Buffer result;
    result.create(gpu, 1024 * 1024 * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    constexpr int stages = 8;
    Pass runs[stages];

    struct Push {
        F4 sun, beam, sky;
    };

    const char *names[] = {"botanicstime0.comp", "botanicstime1.comp", "botanicstime2.comp",
                           "botanicstime3.comp", "botanicstime4.comp", "botanicstime5.comp",
                           "botanicstime6.comp", "botanicstime7.comp"};
    for (int i = 0; i < stages; i++) {
        runs[i].compute(gpu, names[i], {storage(result)}, sizeof(Push));
    }
    Frame timer;
    timer.create(gpu, 0);
    std::array<std::vector<double>, stages> times;
    for (int batch = -stages; batch < 8 * stages; ++batch) {
        auto cmd = timer.begin();
        for (int j = 0; j < 20; ++j) {
            int k = (j + batch + stages) % stages;
            Push push{pack(unit({.1 * (1 + j), -.7, .45})), {.17, .16, .15}, {.07, .08, .09}};
            runs[k].bind(cmd, 0, &push);
            vkCmdDispatch(cmd, 128, 128, 1);
            barrier(cmd, false);
            timer.mark(names[k]);
        }
        timer.submit();
        timer.wait();
        if (batch >= 0) {
            for (int j = 0; j < 20; j++) {
                times[(j + batch) % stages].push_back(timer.report.ms[j] * 1000);
            }
        }
    }
    for (int k = 0; k < stages; ++k) {
        auto &t = times[k];
        std::sort(t.begin(), t.end());
        auto q = [&](double p) { return t[static_cast<size_t>(p * (t.size() - 1))]; };
        std::printf("  %s · 1024² p50 %.2f p95 %.2f p99 %.2f us (%zu samples)\n", names[k], q(.5),
                    q(.95), q(.99), t.size());
    }
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    bool ok = check(gpu);
    costs(gpu);
    return ok ? 0 : 1;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
