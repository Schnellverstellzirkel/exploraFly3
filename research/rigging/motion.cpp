// Display-referred error around a moving aircraft fitting. The centred
// and temporal paths use normal engine frames. A spatial reference can
// optionally be saved or reused to compare two geometry implementations.
#include "renderer.hpp"
#include "rigging.hpp"
#include "foil.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace fly;

namespace {
constexpr int frames = 8, warm = 12;
constexpr VkExtent2D size{192, 128};
constexpr int count = int(size.width * size.height);
using Luma = std::vector<float>;

struct View {
    const char *name;
    V3 start, end;
    double heading, pitch, range, focal, drift, speed = 0;
};

Scene tracking(const View &view, int frame) {
    Scene s;
    s.camera.axes = orientation(rad(view.heading), rad(view.pitch), rad(view.drift * .27 * frame));
    s.camera.verticalFov = 2 * std::atan(size.height * .5 / view.focal);
    s.aircraft.visible = true;
    s.aircraft.centre = {-4400, 9230 + view.speed * frame / 240., 2700};
    s.aircraft.axes = Axes{};
    s.aircraft.rpm = 0;
    s.time = 1. + frame / 240.;
    V3 shift = (s.camera.axes.right + .63 * s.camera.axes.up) *
               (view.drift * frame * view.range / view.focal);
    s.camera.eye = s.aircraft.centre + .5 * (view.start + view.end) -
                   view.range * s.camera.axes.forward + shift;
    s.camera.nearPlane = .045;
    s.light = {orientation(rad(62), rad(13)).forward, 12};
    return s;
}

double pixelLuma(double r, double g, double b) {
    return .2126 * r + .7152 * g + .0722 * b;
}

struct Integral {
    struct Grid {
        int index, count;
        float exposure;
    };

    Image sum;
    Pass pass;

    Integral(const Gpu &gpu, const Renderer &renderer) {
        sum.create(gpu, size, VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT);
        pass.compute(gpu, "rigging-integral.comp",
                     {texture(renderer.hdr, gpu.nearest), output(sum), output(renderer.final)},
                     sizeof(Grid));
    }

    void sample(VkCommandBuffer cmd, Renderer &renderer, Grid grid) {
        Use rw = storeOnly;
        rw.access |= VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        sum.transition(cmd, rw);
        renderer.final.transition(cmd, storeOnly);
        pass.bind(cmd, 0, &grid);
        vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    }
};

struct Error {
    long long n = 0, steps = 0;
    double sum = 0, change = 0;
    Luma last;

    void accumulate(const Luma &sample, const Luma &reference, const View &view, const Scene &s) {
        auto lens = s.camera.lens(double(size.width) / size.height);
        auto pixel = [&](V3 p) {
            V3 q = lens.project(s.aircraft.centre + p - s.camera.eye);
            return V3{.5 * size.width * (1. + q.x), .5 * size.height * (1. + q.y), 0};
        };
        auto a = pixel(view.start), b = pixel(view.end);
        double support = view.start.x < -6 ? 6. : 2.5;
        Luma next(count);
        for (unsigned i = 0; i < size.width * size.height; ++i) {
            double e = sample[i] - reference[i];
            next[i] = float(e);
            V3 p{double(i % size.width) + .5, double(i / size.width) + .5, 0};
            V3 d = b - a;
            double t = std::clamp(dot(p - a, d) / norm2(d), 0., 1.);
            if (norm2(a + t * d - p) > support * support) {
                continue;
            }
            ++n;
            sum += e * e;
            if (!last.empty()) {
                ++steps;
                change += (last[i] - e) * (last[i] - e);
            }
        }
        last.swap(next);
    }

    void report() const {
        if (!n || !steps) {
            throw std::runtime_error("Coverage mask is empty");
        }
        std::printf(" %5lld    %6.2f  %6.2f ", n, std::sqrt(sum / n), std::sqrt(change / steps));
    }
};

void measure(const Gpu &gpu, Renderer &renderer, const Terrain &field, const View &view, int side,
             std::fstream &binary, bool replay, Integral &integral) {
    Buffer out;
    out.create(gpu, 4 * count, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto render = [&](const Scene &s, bool sample = true, int cell = -1) {
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, s);
        if (cell >= 0) {
            integral.sample(cmd, renderer, {cell, side * side, float(s.light.exposure)});
        }
        if (sample) {
            renderer.final.readback(cmd, out);
        }
        gpu.finish(cmd);
        return static_cast<const unsigned char *>(out.ptr);
    };
    auto luminance = [](const unsigned char *data) {
        Luma result(count);
        for (int i = 0; i < count; ++i, data += 4) {
            result[i] = float(pixelLuma(data[0], data[1], data[2]));
        }
        return result;
    };
    std::array<Luma, frames> resolved;
    renderer.optics.sampling.reset();
    for (int f = -warm; f < frames; ++f) {
        auto s = tracking(view, f);
        auto data = render(s, f >= 0);
        if (f >= 0) {
            resolved[f] = luminance(data);
        }
    }
    Error centred, temporal;
    for (int f = 0; f < frames; ++f) {
        auto s = tracking(view, f);
        s.temporal = false;
        Luma single = luminance(render(s)), reference(count);
        auto bytes = std::streamsize(sizeof(float) * count);
        if (replay) {
            binary.read(reinterpret_cast<char *>(reference.data()), bytes);
            if (!binary) {
                throw std::runtime_error("Reference read failed");
            }
        } else {
            for (int j = 0; j < side * side; ++j) {
                s.camera.offsetX = (2. * ((j % side + .5) / side) - 1) / size.width;
                s.camera.offsetY = (2. * ((j / side + .5) / side) - 1) / size.height;
                bool last = j + 1 == side * side;
                auto data = render(s, last, j);
                if (last) {
                    reference = luminance(data);
                }
            }
            s.camera.offsetX = s.camera.offsetY = 0.;
            if (binary.is_open()) {
                binary.write(reinterpret_cast<const char *>(reference.data()), bytes);
                if (!binary) {
                    throw std::runtime_error("Reference write failed");
                }
            }
        }
        centred.accumulate(single, reference, view, s);
        temporal.accumulate(resolved[f], reference, view, s);
    }
    std::printf("%-15s", view.name);
    centred.report();
    temporal.report();
    std::printf("\n");
}

} // namespace

int main(int argc, char **argv) try {
    // Track physical parts in body space. A loft revision can move the
    // probe and aerials by several pixels even in the same framing.
    wyvern::Builder model;
    wyvern::rigging(model);
    auto sample = [&](auto accept) {
        auto it = std::find_if(model.vertices.begin(), model.vertices.end(), accept);
        if (it == model.vertices.end()) {
            throw std::runtime_error("Missing tracking point");
        }
        return *it;
    };
    auto pressure = sample([](const auto &v) { return v.point.w == float(wyvern::steel); });
    V3 head = pressure.point.xyz() - V3{pressure.param.x, 0, pressure.param.y};
    auto tail = sample([](const auto &v) {
        return v.point.w == float(wyvern::paint) && v.point.x < -1.7 && v.point.y < -6.3 &&
               v.param.x == 0 && v.param.y == 0;
    });
    auto lamp = [](double x) { return wyvern::wingSection(x).point(-x, .5); };
    const V3 foot{0, -2.665, wyvern::hullSection(-2.665).z};
    const V3 axis = unit({0, -.215, 1});
    const V3 socket = foot + .15 * axis, tip = foot + .55 * axis;
    const View views[]{{"static whip", socket, tip, 90, 4, 17, 1304, 0},
                       {"moving whip", socket, tip, 90, 4, 17, 1304, .37},
                       {"distant whip", socket, tip, 110, 5, 39, 1304, .42},
                       {"fin whip", socket, tip, 0, -31, 3.54, 465, .37},
                       {"port T", tail.point.xyz() + .025 * north, tail.point.xyz() + .273 * north,
                        90, 21, 12, 1304, .33},
                       {"pitot", head, head + .15 * north, 107, 10, 7, 1304, .45},
                       {"tip lamp", lamp(6.34), lamp(6.50), 124, -7, 11, 1304, .42},
                       {"terrain whip", socket, tip, 92, -24, 17, 1304, .37, 112},
                       {"flying fin", socket, tip, 0, -32, 3.54, 930, .08, 112}};

    int side = argc > 1 ? std::atoi(argv[1]) : 4;
    int index = argc > 2 ? std::atoi(argv[2]) : -1;
    if (side < 2 || side > 16 || index < -1 || index >= int(std::size(views))) {
        throw std::runtime_error(
            "rigging-motion [side 2..16] [view -1..8] [write|read local-reference.bin]");
    }
    std::fstream binary;
    bool replay = argc > 3 && std::string_view(argv[3]) == "read";
    if (argc > 3) {
        if (argc != 5 || (!replay && std::string_view(argv[3]) != "write")) {
            throw std::runtime_error("Reference requires a mode and path");
        }
        binary.open(argv[4], std::ios::binary | (replay ? std::ios::in : std::ios::out));
        if (!binary) {
            throw std::runtime_error("Cannot open reference");
        }
        if (replay) {
            const auto expected =
                std::streamoff((index < 0 ? std::size(views) : 1) * frames * count * sizeof(float));
            binary.seekg(0, std::ios::end);
            if (binary.tellg() != expected) {
                throw std::runtime_error("Reference has a different number of frames");
            }
            binary.seekg(0);
        }
    }
    Terrain field;
    field.loadFjord();
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Integral integral(gpu, renderer);
    std::puts("                        centred            temporal\n               pixels      RMS "
              "  delta pixels      RMS   delta");
    for (int i = 0; i < int(std::size(views)); ++i) {
        if (index < 0 || index == i) {
            measure(gpu, renderer, field, views[i], side, binary, replay, integral);
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
