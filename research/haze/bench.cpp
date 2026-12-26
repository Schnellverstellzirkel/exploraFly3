#include "views_lab.hpp"
#include "source.hpp"
#include "png.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace fly;
using Clock = std::chrono::steady_clock;

namespace {
void exchange(Pass &a, Pass &b) {
    // All resources remain alive until both in-flight fences signal.
    using std::swap;
    swap(a.device, b.device);
    swap(a.pool, b.pool);
    swap(a.schema, b.schema);
    swap(a.sets, b.sets);
    swap(a.layout, b.layout);
    swap(a.pipeline, b.pipeline);
    swap(a.kind, b.kind);
    swap(a.stages, b.stages);
    swap(a.pushSize, b.pushSize);
}

struct ReturnAir {
    Image volume;
    Pass fill, reflect;
};

struct Mode {
    const char *name;
    Pass *volume{}, *ground{}, *reflected{};
    ReturnAir *returnPath{};
};

struct Lab : Renderer {
    Pass common, packWide, packNarrow, poison, apply, one, two, four, eight, referencePath;
    Pass rocks, buildings;
    ReturnAir small, large, corrected;
    Pass local;
    hazelab::Source terrainAir;
    bool useField{};

    Binding mip(unsigned i) {
        return {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                {VK_NULL_HANDLE, mirrorMips[i].view, storeOnly.layout}};
    }

#include "bindings.inc"

    void returnVolume(const Gpu &gpu, ReturnAir &table, VkExtent2D extent, int layers,
                      bool nearby) {
        table.volume.create(gpu, extent, VK_FORMAT_R16G16B16A16_SFLOAT,
                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, layers);
        auto source = texture(nearby ? terrainAir.field : scatter, gpu.linear);
        table.fill.compute(gpu, nearby ? "hazereturnfield.comp" : "hazereturn.comp",
                           {uniform(uniforms, sceneStride), texture(sky.direct, gpu.linear),
                            texture(sky.indirect, gpu.linear), texture(shadow.field, gpu.repeat),
                            output(table.volume), slot(6, texture(clouds.shade, gpu.repeat)),
                            slot(7, source)});
        build_reflection(gpu, table.reflect, "hazemirror0.comp", &table.volume);
    }

    void setup(const Gpu &gpu, const Terrain &field, const View &view, bool captures) {
        create(gpu, field, view.extent);
        build_mist(gpu, common, "hazeshared.comp");
        build_mist(gpu, packWide, "hazenoclip.comp");
        build_mist(gpu, packNarrow, "hazemistpack.comp");
        build_shade(gpu, apply, "hazeland.comp");
        auto scene = uniform(uniforms, uniforms.size / framesInFlight);
        auto air = texture(scatter, gpu.linear);
        auto cloud = texture(clouds.shade, gpu.repeat);
        rocks.graphics(gpu, "shoreflora.vert", "hazeshoreflora.frag",
                       {VK_FORMAT_R16G16B16A16_SFLOAT},
                       {scene, storage(shore.stream, shore::streamStride), storage(shore.geometry),
                        air, air, cloud, slot(7, texture(rock, gpu.repeat))},
                       sizeof(shore::Parameters));
        if (villages.surface.pipeline) {
            auto mesh = storage(villages.geometry);
            mesh.buffer.range = villages.indexOffset;
            buildings.graphics(gpu, "villages.vert", "hazevillages.frag",
                               {VK_FORMAT_R16G16B16A16_SFLOAT},
                               {scene, mesh, storage(villages.instances, villages.stride),
                                texture(shadow.field, gpu.repeat), cloud, air, air,
                                slot(7, texture(clouds.view, gpu.linear))},
                               sizeof(F4));
        }
        build_reflection(gpu, one, "hazemirror1.comp");
        build_reflection(gpu, two, "hazemirror2.comp");
        build_reflection(gpu, four, "hazemirror4.comp");
        build_reflection(gpu, eight, "hazemirror8.comp");
        returnVolume(gpu, small, {64, 36}, 24, false);
        returnVolume(gpu, large, {96, 54}, 32, false);
        useField = std::getenv("HAZE_SOURCE") != nullptr;
        if (useField) {
            terrainAir.create(gpu, *this, {}, .18);
            returnVolume(gpu, corrected, {64, 36}, 24, true);
            local.compute(gpu, "hazefield.comp",
                          {scene, texture(sky.direct, gpu.linear),
                           texture(sky.indirect, gpu.linear), texture(shadow.field, gpu.repeat),
                           output(scatter), slot(6, cloud),
                           slot(7, texture(terrainAir.field, gpu.linear))});
            auto cmd = gpu.begin();
            record(cmd, 0, field, view.scene);
            terrainAir.update(cmd, 0);
            gpu.finish(cmd);
        }
        if (captures) {
            build_mist(gpu, poison, "hazepoison.comp");
            build_reflection(gpu, referencePath, "hazemirror256.comp");
        }
    }

    std::vector<Mode> modes(bool captures) {
        std::vector<Mode> out{{"legacy"},
                              {"common", &common},
                              {"packed", &packWide, &apply},
                              {"clipped", &packNarrow, &apply},
                              {"one", &packNarrow, &apply, &one},
                              {"two", &packNarrow, &apply, &two},
                              {"four", &packNarrow, &apply, &four},
                              {"eight", &packNarrow, &apply, &eight},
                              {"small", &packNarrow, &apply, &small.reflect, &small},
                              {"large", &packNarrow, &apply, &large.reflect, &large}};
        if (useField) {
            out.push_back({"nearby", &local, &apply, &corrected.reflect, &corrected});
        }
        if (captures) {
            out.push_back({"poison", &poison, &apply});
            out.push_back({"oracle", &packNarrow, &apply, &referencePath});
        }
        return out;
    }

    // Benchmark scenes have constant solar geometry and cover. Both atlases
    // stay valid over the whole sequence. record() writes the same frame's
    // uniforms before submission. This extra dispatch uses those uniforms.
    void prepass(VkCommandBuffer cmd, uint32_t slot, Mode m, Frame *timer = nullptr) {
        if (!m.returnPath) {
            return;
        }
        auto &v = *m.returnPath;
        v.volume.transition(cmd, storeOnly);
        v.fill.bind(cmd, slot);
        vkCmdDispatch(cmd, (v.volume.extent.width + 7) / 8, (v.volume.extent.height + 7) / 8, 1);
        v.volume.transition(cmd, sampled);
        fly::measure(timer, "return");
    }

    void select(Mode m) {
        if (m.volume) {
            exchange(mist, *m.volume);
        }
        if (m.ground) {
            exchange(shade, *m.ground);
            exchange(shore.stone, rocks);
            if (buildings.pipeline) {
                exchange(villages.surface, buildings);
            }
        }
        if (m.reflected) {
            exchange(reflection, *m.reflected);
        }
    }
};

struct Timeslot {
    Mode mode;
    double cpu;
    Times timing;
};

void capture(const Gpu &gpu, Lab &r, const Terrain &field, Scene scene, std::string prefix) {
    auto size = r.hdr.extent;
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto render = [&](Mode m) {
        r.select(m);
        auto cmd = gpu.begin();
        r.prepass(cmd, 0, m);
        r.record(cmd, 0, field, scene);
        r.final.readback(cmd, copy);
        gpu.finish(cmd);
        r.select(m);
        auto file = prefix + "-" + m.name + ".png";
        savePng(file.c_str(), size, copy);
    };
    for (auto m : r.modes(true)) {
        render(m);
    }
    scene.surfaceMask = true;
    render({"mask"});
    printf("%s-*.png · %ux%u · adapted from © Kartverket (CC BY 4.0)\n", prefix.c_str(), size.width,
           size.height);
}

void measure(const Gpu &gpu, Lab &r, const Terrain &field, const Scene &base, int n) {
    Frames queue;
    queue.create(gpu, true);
    auto modes = r.modes(false);
    int variants = int(modes.size()), warm = 24;
    std::vector<Timeslot> result((n + warm) * variants);
    int index = 0;
    for (int i = -warm; i < n; ++i) {
        double t = double(i) / n;
        auto scene = base;
        scene.time = 4. + t;
        scene.camera.eye += V3{55. * t, -125. * t, 34. * std::sin(pi * t)};
        for (int j = 0; j < variants; ++j, ++index) {
            // Pair every scene across all modes, rotate recording order.
            Mode mode = modes[(j + i + warm) % variants];
            auto &frame = queue.slots[index % framesInFlight];
            frame.wait();
            if (index >= int(framesInFlight)) {
                result[index - framesInFlight].timing = frame.report;
            }
            r.select(mode);
            auto start = Clock::now();
            auto cmd = frame.begin();
            r.prepass(cmd, frame.index, mode, &frame);
            r.record(cmd, frame.index, field, scene, &frame);
            frame.submit();
            auto stop = Clock::now();
            r.select(mode);
            auto &out = result[index];
            out.mode = mode;
            out.cpu = std::chrono::duration<double, std::micro>(stop - start).count();
        }
    }
    queue.drain();
    for (int i = index - int(framesInFlight); i < index; ++i) {
        result[i].timing = queue.slots[i % framesInFlight].report;
    }
    if (!result.back().timing.count) {
        throw std::runtime_error("Need GPU timestamps");
    }
    printf("%d paired frames, %d warmup per mode · %ux%u · all times µs · median p95 p99\n", n,
           warm, r.hdr.extent.width, r.hdr.extent.height);
    for (auto m : modes) {
        printf("%8s", m.name);
        for (auto name : {"mist", "land", "mirror", "return", "GPU", "CPU"}) {
            if (!m.returnPath && !std::strcmp(name, "return")) {
                continue;
            }
            std::vector<double> v;
            for (int i = warm * variants; i < index; ++i) {
                auto &record = result[i];
                auto &frame = record.timing;
                if (record.mode.name != m.name) {
                    continue;
                }
                if (!std::strcmp(name, "GPU")) {
                    v.push_back(frame.total * 1000.);
                } else if (!std::strcmp(name, "CPU")) {
                    v.push_back(record.cpu);
                } else {
                    for (unsigned k = 0; k < frame.count; ++k) {
                        if (!std::strcmp(name, frame.names[k])) {
                            v.push_back(frame.ms[k] * 1000.);
                        }
                    }
                }
            }
            if (int(v.size()) != n) {
                throw std::runtime_error("Invalid stage totals");
            }
            std::sort(v.begin(), v.end());
            auto q = [&](double p) { return v[int(p * (v.size() - 1))]; };
            printf(" | %s %6.2f %6.2f %6.2f", name, q(.5), q(.95), q(.99));
        }
        printf("\n");
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 4) {
        throw std::runtime_error("haze-bench VIEW PREFIX | VIEW width frames");
    }
    auto view = hazelab::configuration(argv[1]);
    bool captures = argc == 3;
    int frames = 0;
    if (!captures) {
        unsigned width = std::atoi(argv[2]);
        frames = std::atoi(argv[3]);
        if (width < 64 || width > 4096 || frames < 16 || frames > 2000) {
            throw std::runtime_error("Expected width 64..4096, frames 16..2000");
        }
        view.extent = {width, width * 9 / 16};
        view.scene.density = 168;
    }
    view.scene.temporal = false;
    Terrain field;
    field.load({&view.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Lab r;
    r.setup(gpu, field, view, captures);
    if (captures) {
        capture(gpu, r, field, view.scene, argv[2]);
    } else {
        measure(gpu, r, field, view.scene, frames);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
