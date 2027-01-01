#include "source.hpp"
#include "sites.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
using hazelab::Source;

struct Vertex {
    std::string name;
    int index;
    double distance, h, solar;
    V3 ray, sun;
};

std::vector<Vertex> read(const std::string &path) {
    std::ifstream csv(path);
    std::vector<Vertex> result;
    std::string row;
    std::getline(csv, row);
    while (std::getline(csv, row)) {
        std::replace(row.begin(), row.end(), ',', ' ');
        std::istringstream input(row);
        Vertex s{};
        double x, y, c, eye;
        input >> s.name >> s.index >> x >> y >> s.distance >> eye >> s.ray.x >> s.ray.y >>
            s.ray.z >> s.sun.x >> s.sun.y >> s.sun.z >> c >> s.h >> s.solar;
        if (!input || std::abs(c - dot(s.ray, s.sun)) > .001) {
            throw std::runtime_error("Bad angular site");
        }
        result.push_back(s);
    }
    if (result.empty() || result.size() % 3) {
        throw std::runtime_error("Expected three paths");
    }
    return result;
}

void probe(const Gpu &gpu, const Renderer &r, const Source *source,
           const std::vector<Vertex> &sites) {
    Buffer input, results;
    auto bytes = sites.size() * sizeof(F4);
    input.create(gpu, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    results.create(gpu, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    int n = int(sites.size() / 3);
    for (size_t i = 0; i < sites.size(); ++i) {
        auto &p = sites[i];
        V3 rel = p.ray * (p.distance * (p.index + .5) / n * 1000.);
        static_cast<F4 *>(input.ptr)[i] = pack({rel.x, rel.y, p.h}, p.solar);
    }
    Pass gather;
    int production = !source;
    gather.compute(gpu, "hazeread.comp",
                   {uniform(r.uniforms, sceneStride),
                    texture(source ? source->field : r.terrainAir.incident, gpu.linear),
                    texture(r.sky.direct, gpu.linear),
                    texture(source ? source->ambient : r.sky.indirect, gpu.linear), storage(input),
                    storage(results)},
                   sizeof(production));
    auto cmd = gpu.begin();
    gather.bind(cmd, 0, &production);
    vkCmdDispatch(cmd, uint32_t((sites.size() + 63) / 64), 1, 1);
    gpu.finish(cmd);
    for (int path = 0; path < 3; ++path) {
        V3 T = air::white, value{}, old{};
        double terrain = 0.;
        for (int j = 0; j < n; ++j) {
            int index = path * n + j;
            auto &p = sites[index];
            if (p.index != j) {
                throw std::runtime_error("Bad site order");
            }
            auto f = static_cast<F4 *>(results.ptr)[index];
            auto m = skycheck::clear.at(p.h);
            auto tr = air::expMinus(m.extinction * (p.distance / n));
            auto coeff = hadamard(T, skycheck::divide(air::white - tr, m.extinction));
            auto gain = hadamard(hadamard(coeff, skycheck::tint), m.scatter());
            T = hadamard(T, tr);
            value += hadamard(gain, f.xyz());
            old += hadamard(gain, r.sky.scatter.atHeight(p.h, p.solar));
            terrain += f.w / n;
        }
        if (!std::isfinite(length(value) + terrain)) {
            throw std::runtime_error("Invalid source field");
        }
        old *= 1000.;
        value *= 1000.;
        printf(" %8s terrain ", sites[path * n].name.c_str());
        if (production) {
            printf("n/a");
        } else {
            printf("%.4f", terrain);
        }
        printf("  global %.5f %.5f %.5f  local %.5f %.5f %.5f\n",
               old.x, old.y, old.z, value.x, value.y, value.z);
    }
}

void bench(const Gpu &gpu, const Renderer &r, Source &source, int frames) {
    Image volume;
    volume.create(gpu, r.scatter.extent, VK_FORMAT_R16G16B16A16_SFLOAT,
                  VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, 48);
    Pass common, local;
    auto s = uniform(r.uniforms, sceneStride);
    auto beam = texture(r.sky.direct, gpu.linear), bounce = texture(source.ambient, gpu.linear);
    auto occlusion = texture(r.shadow.field, gpu.repeat);
    auto clouds = slot(6, texture(r.clouds.shade, gpu.repeat));
    common.compute(gpu, "hazemistpack.comp", {s, beam, bounce, occlusion, output(volume), clouds});
    local.compute(gpu, "hazefield.comp",
                  {s, beam, bounce, occlusion, output(volume), clouds,
                   slot(7, texture(source.field, gpu.linear))});
    Frames queue;
    queue.create(gpu);
    constexpr int warm = 8;
    std::vector<Times> samples(warm + frames);
    for (int i = 0; i < warm + frames; ++i) {
        auto &frame = queue.slots[i % framesInFlight];
        frame.wait();
        if (i >= int(framesInFlight)) {
            samples[i - framesInFlight] = frame.report;
        }
        auto cmd = frame.begin();
        source.update(cmd, 0, &frame);
        auto run = [&](const Pass &pass, const char *name) {
            volume.transition(cmd, storeOnly);
            pass.bind(cmd, 0);
            vkCmdDispatch(cmd, (volume.extent.width + 7) / 8, (volume.extent.height + 7) / 8, 1);
            volume.transition(cmd, sampled);
            frame.mark(name);
        };
        if (i % 2 == 0) {
            run(common, "base");
            run(local, "field");
        } else {
            run(local, "field");
            run(common, "base");
        }
        frame.submit();
    }
    queue.drain();
    for (int i = warm + frames - int(framesInFlight); i < warm + frames; ++i) {
        samples[i] = queue.slots[i % framesInFlight].report;
    }
    for (const char *label : {"surface", "sectors", "source", "base", "field"}) {
        std::vector<double> times;
        for (int i = warm; i < warm + frames; ++i) {
            auto &sample = samples[i];
            for (uint32_t k = 0; k < sample.count; ++k) {
                if (!std::strcmp(sample.names[k], label)) {
                    times.push_back(1000. * sample.ms[k]);
                }
            }
        }
        if (int(times.size()) != frames) {
            throw std::runtime_error("No GPU timestamps");
        }
        std::sort(times.begin(), times.end());
        auto q = [&](double p) { return times[int(p * (frames - 1))]; };
        printf(" %8s %7.2f %7.2f %7.2f µs\n", label, q(.5), q(.95), q(.99));
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || argc > 6) {
        throw std::runtime_error(
            "haze-source SITES.csv [frames] [albedo] [quality=0..4, 5 for all lab, 6 for game] [map]");
    }
    auto sites = read(argv[1]);
    int frames = argc > 2 ? std::atoi(argv[2]) : 24;
    double rho = argc > 3 ? std::atof(argv[3]) : .18;
    int quality = argc > 4 ? std::atoi(argv[4]) : 5;
    if (frames < 0 || frames > 256 || rho < 0. || rho > 1. || quality < 0 || quality > 6 ||
        (quality == 6 && (frames || rho != .18))) {
        throw std::runtime_error("Input out of range");
    }
    auto view = hazeView(argc > 5 ? argv[5] : "olden");
    view.scene.temporal = false;
    view.scene.weather.cover = 0.;
    view.scene.light.sun = sites.front().sun;
    Terrain terrain;
    terrain.load({&view.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer r;
    r.create(gpu, terrain, view.extent);
    auto cmd = gpu.begin();
    r.record(cmd, 0, terrain, view.scene);
    gpu.finish(cmd);
    printf("Secondary x1000. Far albedo %.4f. %d timing pairs after 8 warmups, µs p50 p95 p99. "
           "Adapted from © Kartverket CC BY 4.0\n",
           rho, frames);
    if (quality == 6) {
        printf("Quality 6  game terrain air\n");
        probe(gpu, r, nullptr, sites);
        return 0;
    }
    constexpr Source::Settings settings[]{{256, 32, 7, 8, 1, 11},
                                          {256, 64, 9, 8, 1, 13},
                                          {256, 64, 9, 8, 2, 13},
                                          {512, 64, 9, 16, 1, 15},
                                          {512, 128, 12, 16, 2, 20}};
    for (int index = 0; index < 5; ++index) {
        if (quality != 5 && quality != index) {
            continue;
        }
        auto c = settings[index];
        Source field;
        field.create(gpu, r, c, rho);
        auto bytes = 8ull * (c.ground * c.ground + c.layers * (c.cells * c.cells + 17 * c.sectors));
        printf("Quality %d  surface %u² × %d  field %u² × %u  sectors %u × %d  %llu bytes\n", index,
               c.ground, c.samples * c.samples, c.cells, c.layers, c.sectors, c.steps, bytes);
        cmd = gpu.begin();
        field.update(cmd, 0);
        gpu.finish(cmd);
        probe(gpu, r, &field, sites);
        if (frames) {
            bench(gpu, r, field, frames);
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
