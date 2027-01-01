#include "sites.hpp"
#include "scene.hpp"
#include "../skycheck/irradiance.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
struct Row {
    F4 path, terrain, water, specular, foliage, blocked, feedback;
};

struct Parameters {
    int azimuths, points, probes, diffuse;
    float horizontalStep, limit;
    int steps, bins;
};

struct Path {
    const char *name;
    int x, y;
};

std::array<Path, 8> rays{{{"crowns", 446, 446},
                          {"field", 350, 697},
                          {"pasture", 313, 631},
                          {"water", 625, 640},
                          {"forest", 272, 550},
                          {"cliff", 132, 178},
                          {"valley", 795, 260},
                          {"ridge", 346, 209}}};
constexpr int count = int(std::size(rays));
constexpr auto one = air::white;

V3 ratio(V3 a, V3 b) {
    return {a.x / b.x, a.y / b.y, a.z / b.z};
}

void print(V3 v) {
    printf(" %.6f %.6f %.6f", v.x, v.y, v.z);
}

// Unboosted hemispherical contribution of a white Lambertian sphere.
// Sample tangencies densely in elevation. Average the local solar cosine
// around an azimuthal ring. At 51° it never crosses the terminator.
V3 whiteReference(const air::Sun &sun, double h, double muSun) {
    double r = air::radius + h, cut = air::horizon(h);
    V3 sum{};
    constexpr int n = 128;
    for (int j = 0; j < n; ++j) {
        double t = (j + .5) / n;
        double v = cut - (1. + cut) * t * t;
        double weight = (1. + cut) * t / n;
        double d = skycheck::boundary(h, v, true);
        V3 tau{};
        for (int i = 0; i < n; ++i) {
            double x = (i + .5) * d / n;
            double alt = std::sqrt(r * r + x * (2 * r * v + x)) - air::radius;
            tau += air::extinction(std::max(0., alt));
        }
        double vertical = (r + d * v) * muSun;
        double horizontal = d * std::sqrt((1. - v * v) * (1. - muSun * muSun));
        V3 incident{};
        for (int a = 0; a < 8; ++a) {
            double mu = (vertical + horizontal * std::cos(pi * (a + .5) / 8.)) / air::radius;
            incident += sun.atHeight(0., mu) * (std::max(0., mu) / (8. * pi));
        }
        sum += hadamard(incident, air::expMinus(tau * (d / n))) * weight;
    }
    return sum;
}

struct Estimate {
    V3 returnLight{}, spec{}, foliage{}, missing{}, gain{};
    double coverage{}, wet{}, tree{}, unknown{};

    void add(const Row &r, double weight) {
        returnLight += (r.terrain.xyz() + r.water.xyz()) * weight;
        spec += r.specular.xyz() * weight;
        foliage += r.foliage.xyz() * weight;
        missing += r.blocked.xyz() * weight;
        gain += r.feedback.xyz() * weight;
        coverage += (1. + r.terrain.w) * weight;
        wet += r.water.w * weight;
        tree += r.specular.w * weight;
        unknown += r.blocked.w * weight;
    }
};

void report(const air::Sun &sun, const skycheck::GroundSplit &split, const Parameters &params,
            const Row *beam, const Row *sky) {
    printf("name km solid_frac wet_frac tree_frac unknown_frac / beam_rho / all_rho / "
           "equiv_rho / secondary_18 / secondary_local / secondary_spruce / "
           "secondary_no_spec / direct_unblocked  (radiances x1000)\n");
    for (int i = 0; i < count; ++i) {
        V3 T = one, direct{}, baseline{}, local{}, corrected{}, noSpec{}, black{};
        V3 beamRho{}, totalRho{};
        double coverage = 0., wet = 0., tree = 0., unknown = 0., distance = 0.;
        for (int j = 0; j < params.points; ++j) {
            int offset = (i * params.points + j) * params.azimuths;
            Estimate a, b;
            for (int k = 0; k < params.azimuths; ++k) {
                a.add(beam[offset + k], .5 / params.azimuths);
                b.add(sky[offset + k], .5 / params.azimuths);
            }
            F4 path = beam[offset].path;
            distance = path.x;
            double h = path.y, muSun = path.z, c = path.w;
            if (!std::isfinite(h) || h < 0 || distance > 60. || distance <= 0.) {
                throw std::runtime_error(std::string("Invalid path ") + rays[i].name);
            }
            V3 white = whiteReference(sun, h, muSun);
            V3 base = split.black.atHeight(h, muSun), ground = split.ground.atHeight(h, muSun);
            V3 feedback = one + hadamard(a.gain, ratio(ground, white));
            auto ambient = [&](V3 value) {
                auto source = base + hadamard(ground, ratio(value - a.missing, white));
                return ratio(source, feedback);
            };
            V3 total = a.returnLight + b.returnLight;
            V3 replacement = total + a.foliage + b.foliage;
            V3 diffuseOnly = total - a.spec - b.spec;
            V3 rhoA = ratio(a.returnLight, white);
            V3 rhoB = ratio(total, white);
            auto m = skycheck::clear.at(h);
            auto phase = skycheck::phase(c, skycheck::clear.g);
            V3 dt = air::expMinus(m.extinction * (distance / params.points));
            V3 weight = hadamard(skycheck::tint, hadamard(T, ratio(one - dt, m.extinction)));
            T = hadamard(T, dt);
            direct += hadamard(weight, hadamard(phase.apply(m), sun.atHeight(h, muSun)));
            V3 gain = hadamard(weight, m.scatter());
            baseline += hadamard(gain, base + ground * .18);
            black += hadamard(gain, base);
            local += hadamard(gain, ambient(total));
            corrected += hadamard(gain, ambient(replacement));
            noSpec += hadamard(gain, ambient(diffuseOnly));
            auto projected = hadamard(gain, ground);
            beamRho += hadamard(projected, rhoA);
            totalRho += hadamard(projected, rhoB);
            coverage += a.coverage / params.points;
            wet += a.wet / params.points;
            tree += a.tree / params.points;
            unknown += a.unknown / params.points;
        }
        V3 gain = (baseline - black) / .18;
        if (!std::isfinite(length(local) + length(gain) + length(corrected))) {
            throw std::runtime_error("Invalid angular integral");
        }
        printf("%s %.6f %.5f %.5f %.5f %.5f", rays[i].name, distance, coverage, wet, tree, unknown);
        for (V3 entry :
             {ratio(beamRho, gain), ratio(totalRho, gain), ratio(local - black, gain),
              baseline * 1000., local * 1000., corrected * 1000., noSpec * 1000., direct * 1000.}) {
            printf(" /");
            print(entry);
        }
        printf("\n");
    }
}
} // namespace

int main(int argc, char **argv) try {
    Parameters p{argc > 1 ? std::atoi(argv[1]) : 128,
                 argc > 2 ? std::atoi(argv[2]) : 8,
                 count,
                 0,
                 argc > 3 ? float(std::atof(argv[3])) : 10.f,
                 16000.f,
                 argc > 4 ? std::atoi(argv[4]) : 16,
                 argc > 5 ? 256 : 0};
    if (p.azimuths < 16 || p.azimuths > 512 || p.points < 2 || p.points > 32 ||
        p.horizontalStep < 4. || p.horizontalStep > 100. || p.steps < 4 || p.steps > 64) {
        throw std::runtime_error(
            "Expected azimuths 16..512, points 2..32, step 4..100, background 4..64");
    }
    size_t entries = size_t(count) * p.azimuths * p.points;
    std::string sceneName = argc > 6 ? argv[6] : "olden";
    View view = hazeView(sceneName);
    if (sceneName == "hoven") {
        rays = {{{"low", 50, 550},
                 {"knee", 350, 350},
                 {"lip", 350, 50},
                 {"far", 650, 50},
                 {"crest", 550, 250},
                 {"cut", 450, 450},
                 {"spine", 150, 150},
                 {"foot", 650, 550}}};
    } else if (sceneName == "vatn") {
        rays = {{{"cliff", 190, 942},
                 {"cove", 296, 506},
                 {"water", 514, 639},
                 {"rock", 164, 715},
                 {"shoulder", 563, 165},
                 {"snow", 164, 1150},
                 {"bed", 217, 858},
                 {"basin", 319, 525}}};
    } else if (sceneName == "tafjord") {
        rays = {{{"ridge", 540, 621},
                 {"snow", 626, 826},
                 {"shadow", 511, 770},
                 {"rock", 625, 777},
                 {"peak", 588, 672},
                 {"face", 429, 948},
                 {"side", 527, 1131},
                 {"near", 214, 1094}}};
    }
    if (argc > 7) {
        double altitude = std::atof(argv[7]), heading = argc > 8 ? std::atof(argv[8]) : 193.;
        if (altitude <= 0. || altitude >= 90.) {
            throw std::runtime_error("Solar elevation must be between 0 and 90 degrees");
        }
        view.scene.light.sun = orientation(rad(heading), rad(altitude)).forward;
    }
    if (argc > 9) {
        int first = std::atoi(argv[9]);
        if (first < 0 || first > count - 3) {
            throw std::runtime_error("Need three consecutive paths");
        }
        std::rotate(rays.begin(), rays.begin() + first, rays.end());
    }
    view.scene.temporal = false;
    view.scene.weather.cover = 0.;
    Terrain field;
    field.load({&view.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer r;
    r.create(gpu, field, view.extent);
    auto cmd = gpu.begin();
    r.record(cmd, 0, field, view.scene);
    if (r.depth.use.layout != sampled.layout) {
        r.depth.transition(cmd, sampled);
    }
    gpu.finish(cmd);

    skycheck::Irradiance flux;
    flux.build(r.sky.sun, r.sky.scatter, skycheck::clear);
    skycheck::GroundSplit split;
    split.build(r.sky.sun, skycheck::clear);
    Image fluxMap;
    fluxMap.upload(gpu, {flux.width, flux.height}, VK_FORMAT_R32G32B32A32_SFLOAT,
                   flux.pixels.data(), sizeof flux.pixels);

    using Direction = std::array<float, 5>;
    auto rayCount = size_t(p.azimuths) * p.points * 3 * p.bins;
    if (rayCount > 4 * 1024 * 1024) {
        throw std::runtime_error("Export too large");
    }
    Buffer results, coordinates, directional;
    directional.create(gpu, std::max<size_t>(1, rayCount) * sizeof(Direction),
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    std::vector<Direction> output(rayCount);
    results.create(gpu, entries * sizeof(Row), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    coordinates.create(gpu, count * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    for (int i = 0; i < count; ++i) {
        static_cast<F4 *>(coordinates.ptr)[i] = {float(rays[i].x), float(rays[i].y), 0, 0};
    }
    Pass local;
    local.compute(gpu, "hazelocal.comp",
                  {uniform(r.uniforms, sceneStride),
                   texture(r.depth, gpu.nearest),
                   texture(r.waterSky.view, gpu.linear),
                   texture(r.relief.heights, gpu.linear),
                   slot(5, texture(r.shadow.field, gpu.repeat)),
                   slot(6, texture(r.climate, gpu.linear)),
                   slot(7, texture(r.rock, gpu.repeat)),
                   slot(13, texture(r.strata, gpu.repeat)),
                   slot(14, texture(r.vegetation, gpu.linear)),
                   slot(17, texture(r.clouds.shade, gpu.repeat)),
                   slot(19, texture(r.regionalCover, gpu.linear)),
                   slot(20, texture(r.grass, gpu.repeat)),
                   slot(21, storage(r.laneTable)),
                   slot(22, texture(r.basins.coast, gpu.linear)),
                   slot(23, texture(r.plots, gpu.linear)),
                   slot(25, texture(r.lakeMask, gpu.linear)),
                   slot(24, texture(r.basins.optics, gpu.linear)),
                   slot(26, texture(r.sky.direct, gpu.linear)),
                   slot(27, texture(fluxMap, gpu.linear)),
                   slot(28, storage(r.villages.cover)),
                   slot(30, storage(r.relief.grades)),
                   slot(38, texture(r.relief.ridge.depth.view ? r.relief.ridge.depth : r.shadow.field,
                                    gpu.nearest)),
                   slot(8, storage(results)),
                   slot(29, storage(coordinates)),
                   slot(9, storage(directional))},
                  sizeof(p));
    std::vector<Row> direct(entries);
    auto &scene = *static_cast<Uniforms *>(r.uniforms.ptr);
    for (int mode = 0; mode < 2; ++mode) {
        scene.sky.direct = pack(mode ? V3{} : one, scene.sky.direct.w);
        scene.sky.ambient = pack(mode ? one : V3{}, scene.sky.ambient.w);
        p.diffuse = mode;
        cmd = gpu.begin();
        local.bind(cmd, 0, &p);
        vkCmdDispatch(cmd, (p.azimuths + 7) / 8, (count * p.points + 7) / 8, 1);
        gpu.finish(cmd);
        if (!mode) {
            std::memcpy(direct.data(), results.ptr, entries * sizeof(Row));
            if (rayCount) {
                std::memcpy(output.data(), directional.ptr, rayCount * sizeof(Direction));
            }
        }
    }
    if (rayCount) {
        auto *diffuse = static_cast<Direction *>(directional.ptr);
        for (size_t i = 0; i < rayCount; ++i) {
            auto &o = output[i];
            if (std::abs(o[0] - diffuse[i][0]) > .0001f) {
                throw std::runtime_error("Inconsistent hit distance");
            }
            for (int j = 1; j <= 3; ++j) {
                o[j] += diffuse[i][j];
            }
            for (float v : o) {
                if (!std::isfinite(v)) {
                    throw std::runtime_error("Non-finite angular sample");
                }
            }
        }
        std::string prefix = argv[5];
        std::ofstream data(prefix + ".f32", std::ios::binary);
        data.write(reinterpret_cast<const char *>(output.data()), rayCount * sizeof(Direction));
        std::ofstream meta(prefix + ".csv");
        meta << "path,point,x,y,km,h0_km,ray_x,ray_y,ray_z,sun_x,sun_y,sun_z,dot_sun,sample_height_"
                "km,sample_sun_cos,glint_r,glint_g,glint_b\n";
        meta << std::setprecision(10);
        for (int i = 0; i < 3; ++i) {
            auto &lens = scene.sky.lens;
            auto ray = lens.ray(2. * (rays[i].x + .5) / view.extent.width - 1.,
                                2. * (rays[i].y + .5) / view.extent.height - 1.);
            auto sun = scene.sky.sun;
            for (int j = 0; j < p.points; ++j) {
                auto &row = direct[(i * p.points + j) * p.azimuths];
                V3 glint = row.specular.xyz() * (2. * pi / p.azimuths);
                meta << rays[i].name << ',' << j << ',' << rays[i].x << ',' << rays[i].y << ','
                     << row.path.x << ',' << sun.w << ',' << ray.x << ',' << ray.y << ',' << ray.z
                     << ',' << sun.x << ',' << sun.y << ',' << sun.z << ',' << row.path.w << ','
                     << row.path.y << ',' << row.path.z << ',' << glint.x << ',' << glint.y << ','
                     << glint.z << '\n';
            }
        }
        if (!data || !meta) {
            throw std::runtime_error("Failed to export angular samples");
        }
    }
    printf("%s azimuths %d gas points %d step %.1fm limit %.1fkm background %d · "
           "adapted from © Kartverket (CC BY 4.0)\n",
           sceneName.c_str(), p.azimuths, p.points, p.horizontalStep, p.limit * .001, p.steps);
    report(r.sky.sun, split, p, direct.data(), static_cast<const Row *>(results.ptr));
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
