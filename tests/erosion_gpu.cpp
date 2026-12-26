#include "erosion.hpp"
#include "frames.hpp"
#include "lakes.hpp"
#include "relief.hpp"
#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace {
using namespace fly;
constexpr uint32_t count = 131072;

void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

void barrier(VkCommandBuffer cmd, bool host) {
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.dstStageMask = host ? VK_PIPELINE_STAGE_2_HOST_BIT : VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.dstAccessMask = host ? VK_ACCESS_2_HOST_READ_BIT : VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &dep);
}

void parity(const Gpu &gpu, const Terrain &field, const Image &heights, const Image &wet,
            std::span<const uint8_t> water = {}) {
    std::vector<F4> probes(count);
    uint32_t seed = 2743;
    auto random = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) * (1.f / 16777216.f);
    };
    for (uint32_t n = 0; n < count; n++) {
        float x = random() * (field.width - 2), y = random() * (field.height - 2);
        if (n < count / 3 && field.height >= 1622) {
            x = 1292.f + 102.f * random();
            y = 1518.f + 102.f * random();
        }
        if ((n & 3u) == 0) {
            x = std::round(x);
            y = std::round(y);
        } else if ((n & 3u) == 1) {
            x = std::round(x * 4) * .25f;
            y = std::round(y * 4) * .25f;
        }
        probes[n] = {x, y, (n & 4u) ? 796.5f : 0.f, 0.f};
    }
    Buffer grades;
    auto payload = field.grades.payload();
    grades.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, payload.data(), payload.size_bytes());
    Buffer points, result;
    points.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, probes.data(), sizeof(F4) * count);
    result.create(gpu, sizeof(F4) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto frame = relativeGrid(field, {-4332.81, 91.759, 61});
    auto run = [&](const char *shader) {
        Pass pass;
        pass.compute(gpu, shader,
                     {texture(heights, gpu.linear), storage(points), storage(result),
                      texture(wet, gpu.linear), storage(grades)},
                     sizeof(frame));
        auto cmd = gpu.begin();
        pass.bind(cmd, 0, &frame);
        vkCmdDispatch(cmd, count / 64, 1, 1);
        barrier(cmd, true);
        gpu.finish(cmd);
    };
    run(water.empty() ? "erosion-CHECK.comp" : "erosion-WETCHECK.comp");
    const auto *out = static_cast<const F4 *>(result.ptr);
    std::vector<F4> full(out, out + count);
    double sum = 0, peak = 0, grad = 0, grid = 0, shore = 0, specialization = 0;
    uint32_t protectedCount = 0;
    for (uint32_t n = 0; n < count; n++) {
        auto p = probes[n], r = out[n];
        double x = field.origin.x + p.x * gridStep, y = field.origin.y + p.y * gridStep;
        auto ref = water.empty() ? erosion::surface(field, x, y, p.z)
                                 : erosion::surface(field, x, y, water);
        double dz = std::abs(r.x - ref.height);
        double dg = std::hypot(r.y - ref.dx, r.z - ref.dy);
        require(std::isfinite(dz) && std::isfinite(dg), "Nonfinite GPU sample");
        sum += dz * dz;
        peak = std::max(peak, dz);
        grad = std::max(grad, dg);
        if ((n & 3u) == 0) {
            grid = std::max(grid, std::abs(double(r.x - r.w)));
        }
        auto code = field.values.data() + int(p.y) * field.width + int(p.x);
        auto h = std::minmax({code[0], code[1], code[field.width], code[field.width + 1]});
        double lo = altitude(h.first), hi = altitude(h.second);
        require(r.x >= lo - .001 && r.x <= hi + .001, "Out-of-bounds terrain sample");
        bool lake = lo <= p.z + .1875 && hi >= p.z - .1875;
        if (!water.empty()) {
            auto a = water.data() + (code - field.values.data());
            lake = a[0] && a[1] && a[field.width] && a[field.width + 1];
        }
        if (lo <= .1875 || lake) {
            protectedCount++;
            // The unedited coast follows the bilinear surface. Graded
            // embankments are included in both the depth and shoreline pass.
            int ix = int(p.x * 4), iy = int(p.y * 4);
            bool graded = false;
            for (int j : {0, 1}) {
                for (int i : {0, 1}) {
                    graded |= field.grades.at(ix + i, iy + j) != 0;
                }
            }
            if (!graded) {
                shore = std::max(shore, std::abs(double(r.x - r.w)));
            }
        }
    }
    // Repeat at the identical atlas coordinates after a change of eye,
    // snapped anchor and altitude. No temporal state or level selection.
    frame = relativeGrid(field, {69574.23, -15032.2, 8200.});
    run(water.empty() ? "erosion-CHECK.comp" : "erosion-WETCHECK.comp");
    for (uint32_t n = 0; n < count; n++) {
        require(full[n].x == out[n].x && full[n].y == out[n].y && full[n].z == out[n].z,
                "Camera-dependent surface");
    }
    run(water.empty() ? "erosion-VERTEX.comp" : "erosion-WATER.comp");
    for (uint32_t n = 0; n < count; n++) {
        if (!water.empty() || probes[n].z == 0.) {
            specialization = std::max(specialization, std::abs(double(out[n].x - full[n].x)));
        }
    }
    printf("%dx%d %s · %u probes, %u protected · height RMS %.8f m max %.8f m, gradient max %.8f "
           "m/m\n",
           field.width, field.height, water.empty() ? "plane" : "R8", count, protectedCount,
           std::sqrt(sum / count), peak, grad);
    printf("Knot max %.8f m, shore max %.8f m, height-only vs full %.8f m\n", grid, shore,
           specialization);
    require(peak < .004 && grad < .006 && grid < .0005 && shore < .0005 && specialization < .001,
            "GPU parity");
}

void timing(const Gpu &gpu, const Terrain &field, const Image &heights, const Image &wet) {
    std::vector<F4> probes(count);
    for (uint32_t n = 0; n < count; n++) {
        probes[n] = {1292.f + float(n % 512) * .25f, 1518.f + float(n / 512) * .25f, 0., 0.};
    }
    Buffer grades;
    auto payload = field.grades.payload();
    grades.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, payload.data(), payload.size_bytes());
    Buffer input, result;
    input.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, probes.data(), sizeof(F4) * count);
    result.create(gpu, sizeof(F4) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    GridFrame grid = relativeGrid(field, {-4332.81, 91.759, 61});
    constexpr int modes = 4;
    std::array<Pass, modes> passes;
    const char *names[] = {"erosion-BASE.comp", "erosion-VERTEX.comp", "erosion-WATER.comp",
                           "erosion-FULL.comp"};
    for (int k = 0; k < modes; k++) {
        passes[k].compute(gpu, names[k],
                          {texture(heights, gpu.linear), storage(input), storage(result),
                           texture(wet, gpu.linear), storage(grades)},
                          sizeof(grid));
    }
    constexpr int runs = 300, warm = 92;
    std::array<std::array<double, runs>, modes> readings{};
    Frame frame;
    frame.create(gpu, 0, true);
    for (int it = -warm; it < runs; it++) {
        auto cmd = frame.begin();
        for (int k = 0; k < modes; k++) {
            int index = (k + it + warm) % modes;
            passes[index].bind(cmd, 0, &grid);
            vkCmdDispatch(cmd, count / 64, 1, 1);
            barrier(cmd, false);
            frame.mark(names[index]);
        }
        frame.submit();
        frame.wait();
        if (it >= 0) {
            for (int k = 0; k < modes; k++) {
                readings[(k + it + warm) % modes][it] = frame.report.ms[k] * 1000.;
            }
        }
    }
    for (int k = 0; k < modes; k++) {
        auto &q = readings[k];
        std::sort(q.begin(), q.end());
        printf("%s · %u vertices µs p50 %.3f p95 %.3f p99 %.3f\n", names[k], count, q[runs / 2],
               q[runs * 95 / 100], q[runs * 99 / 100]);
    }
}

void contacts(const Gpu &gpu, const Terrain &field, const Image &heights, const Image &wet,
              std::span<const uint8_t> mask, bool normals = false) {
    std::vector<F4> probes(count);
    uint32_t seed = 27749621;
    auto random = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) * (1.f / 16777216.f);
    };
    for (auto &p : probes) {
        if (normals) {
            p = {12 * random() - 6, 12 * random() - 6, 12 * random() - 6, 12 * random() - 6};
        } else {
            p = {std::floor(random() * (field.width - 1)),
                 std::floor(random() * (field.height - 1)), random(), random()};
        }
    }
    Buffer grades;
    auto payload = field.grades.payload();
    grades.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, payload.data(), payload.size_bytes());
    Buffer points, result;
    points.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, probes.data(), sizeof(F4) * count);
    result.create(gpu, sizeof(F4) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto frame = relativeGrid(field, {2988.125, -419.89, 2177.});
    Pass pass;
    pass.compute(gpu, normals ? "erosion-NORMAL.comp" : "erosion-CONTACT.comp",
                 {texture(heights, gpu.linear), storage(points), storage(result),
                  texture(wet, gpu.linear), storage(grades)},
                 sizeof(frame));
    auto cmd = gpu.begin();
    pass.bind(cmd, 0, &frame);
    vkCmdDispatch(cmd, count / 64, 1, 1);
    barrier(cmd, true);
    gpu.finish(cmd);
    const auto *out = static_cast<const F4 *>(result.ptr);
    double peak = 0., grad = 0., lengthGap = 0., angleGap = 0., footprint = 0.;
    for (uint32_t i = 0; i < count; ++i) {
        auto p = probes[i], r = out[i];
        require(std::isfinite(r.x) && std::isfinite(r.y) && std::isfinite(r.z) &&
                    std::isfinite(r.w),
                "Nonfinite normal or contact");
        if (!normals) {
            double step = .25 / (1 << (i % 3));
            auto a = erosion::ground(field, field.origin.x + (double(p.x) + p.z) * gridStep,
                                     field.origin.y + (double(p.y) + p.w) * gridStep, mask, step);
            peak = std::max(peak, std::abs(r.x - a.height));
            grad = std::max(grad, std::hypot(r.y - a.dx, r.z - a.dy));
            continue;
        }
        auto n = unit({p.x, p.y, 1.}), v = unit({p.z, p.w, 1.});
        auto material = unit({-.25, -.11, .9});
        auto forward = unit({.48, .62, -.302});
        auto right = unit(cross(forward, zenith)), up = cross(right, forward);
        double t = std::clamp(dot(n, v) + 1., 0., 1.);
        t = .65 * t * t * (3 - 2 * t);
        auto displaced = unit((1 - t) * n + t * v);
        lengthGap = std::max(lengthGap, std::abs(length(r.xyz()) - 1.));
        angleGap = std::max(angleGap, std::abs(dot(n, material) - dot(displaced, r.xyz())));
        // Use the two explicit tangent-plane ray differentials as the
        // reference for the contracted shader trace. Resolve in XY only.
        if (std::abs(dot(n, v)) > .002) {
            auto power = [&](V3 axis) {
                auto d = (axis - v * (dot(axis, n) / dot(v, n))) * (.325 * dot(v, forward));
                return d.x * d.x + d.y * d.y;
            };
            double pitch2 = .5 * (power(right) + power(up));
            footprint = std::max(footprint, std::abs(r.w - pitch2) / (1 + pitch2));
        }
    }
    if (normals) {
        printf("Normal transfer · %u probes, unit %.8g, cosine %.8g, footprint %.8g\n", count,
               lengthGap, angleGap, footprint);
        require(lengthGap < .00001 && angleGap < .00001 && footprint < .0002,
                "Normal transfer mismatch");
    } else {
        printf("Triangle contact · %u probes, height %.8g m, gradient %.8g m/m\n", count, peak,
               grad);
        require(peak < .0006 && grad < .002, "Triangle contact mismatch");
    }
}

void morph(const Gpu &gpu, const Terrain &field, const Image &heights, const Image &wet,
           std::span<const uint8_t> water) {
    std::vector<F4> probes(count);
    uint32_t seed = 476135;
    auto random = [&] {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) * (1.f / 16777216.f);
    };
    for (uint32_t i = 0; i < count; i++) {
        float density = 96.f + 224.f * random();
        double phase = i % 7 == 0 ? .9998 + .0002 * random() : .3 + .85 * random();
        double radius =
            phase * density * gridStep * .25 * (1 << int(4 * random())) / (1 << (i % 3));
        double theta = 2 * pi * random();
        float clearance = float(radius * 1.1 * random());
        probes[i] = {float(radius * std::cos(theta)), float(radius * std::sin(theta)), density,
                     clearance * clearance};
    }
    Buffer grades;
    auto payload = field.grades.payload();
    grades.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, payload.data(), payload.size_bytes());
    Buffer input, result;
    input.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, probes.data(), count * sizeof(F4));
    result.create(gpu, 3 * count * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto grid = relativeGrid(field, {-6957.125, -4804.75, 932.});
    Pass pass;
    pass.compute(gpu, "erosion_morphcheck.comp",
                 {texture(heights, gpu.linear), storage(input), storage(result),
                  texture(wet, gpu.linear), storage(grades)},
                 sizeof(grid));
    auto cmd = gpu.begin();
    pass.bind(cmd, 0, &grid);
    vkCmdDispatch(cmd, count / 64, 1, 1);
    barrier(cmd, true);
    gpu.finish(cmd);
    auto out = static_cast<const F4 *>(result.ptr);
    double peak = 0., grad = 0., sum = 0.;
    int warped = 0;
    constexpr double earth = 6371000.;
    auto drop = [](double x, double y) {
        double d2 = x * x + y * y;
        return d2 / (earth + std::sqrt(earth * earth - d2));
    };
    for (uint32_t i = 0; i < count; i++) {
        auto p = probes[i], a = out[3 * i], b = out[3 * i + 1], c = out[3 * i + 2];
        auto vertex = [&](double u, double v) {
            double x = field.origin.x + u * gridStep, y = field.origin.y + v * gridStep;
            double z = a.w < 1. ? erosion::height(field, x, y, water) : field.elevation(x, y);
            x = (u - grid.anchor.x) * gridStep - grid.eye.x;
            y = (v - grid.anchor.y) * gridStep - grid.eye.y;
            return V3{x, y, z - drop(x, y)};
        };
        auto sw = vertex(b.x, b.y), t = vertex(b.z, b.w), q = vertex(c.x, c.y);
        auto n = cross(t - sw, q - sw);
        require(n.z > 0., "Selected a degenerate contact");
        double dx = -n.x / n.z, dy = -n.y / n.z;
        double z = sw.z + dx * (p.x - sw.x) + dy * (p.y - sw.y) + drop(p.x, p.y);
        double dh = std::abs(z - a.x);
        require(std::isfinite(dh) && std::isfinite(a.y) && std::isfinite(a.z), "Nonfinite contact");
        peak = std::max(peak, dh);
        sum += dh * dh;
        grad = std::max(grad, std::hypot(dx + p.x / earth - a.y, dy + p.y / earth - a.z));
        for (auto v : {b.x, b.y, b.z, b.w, c.x, c.y}) {
            if (v / a.w != std::floor(v / a.w)) {
                warped++;
                break;
            }
        }
    }
    printf("Adaptive contact · %u probes, %d partial morph · RMS %.8g m peak %.8g m gradient %.8g "
           "m/m\n",
           count, warped, std::sqrt(sum / count), peak, grad);
    require(warped > 10000 && peak < .001, "Adaptive contact mismatch");
}

// Place a real relief strip in a three-region atlas. 1/12288 is inexact
// in FP32, and the large absolute X probes exercise the split noise phase.
void wide(const Gpu &gpu, const Terrain &field, const Lakes &lakes) {
    if (gpu.properties.limits.maxImageDimension2D < 3 * gridSide) {
        return;
    }
    Terrain strip;
    strip.width = 3 * gridSide;
    strip.height = 128;
    strip.origin = {-144638., 972716., 0.};
    std::vector<uint8_t> mask;
    for (int j = 1518; j < 1518 + strip.height; j++) {
        auto h = field.values.begin() + j * gridSide;
        auto w = lakes.water.begin() + j * gridSide;
        for (int r = 0; r < 3; r++) {
            strip.values.insert(strip.values.end(), h, h + gridSide);
            mask.insert(mask.end(), w, w + gridSide);
        }
    }
    VkExtent2D dims{uint32_t(strip.width), uint32_t(strip.height)};
    Image heights, wet;
    heights.upload(gpu, dims, VK_FORMAT_R16_UNORM, strip.values.data(), strip.values.size() * 2);
    wet.upload(gpu, dims, VK_FORMAT_R8_UNORM, mask.data(), mask.size());
    parity(gpu, strip, heights, wet, mask);
    contacts(gpu, strip, heights, wet, mask);
}
} // namespace

int main(int argc, char **argv) try {
    fly::Terrain field;
    field.loadFjord();
    fly::Gpu gpu;
    gpu.open();
    fly::Image heights, wet;
    fly::Lakes lakes;
    lakes.find(field);
    heights.upload(gpu, {uint32_t(field.width), uint32_t(field.height)}, VK_FORMAT_R16_UNORM,
                   field.values.data(), field.values.size() * 2);
    wet.upload(gpu, heights.extent, VK_FORMAT_R8_UNORM, lakes.water.data(), lakes.water.size());
    if (argc == 2 && std::string_view(argv[1]) == "--cost") {
        require(gpu.timerBits > 0, "No hardware timestamps");
        timing(gpu, field, heights, wet);
    } else {
        parity(gpu, field, heights, wet);
        parity(gpu, field, heights, wet, lakes.water);
        contacts(gpu, field, heights, wet, lakes.water);
        contacts(gpu, field, heights, wet, lakes.water, true);
        morph(gpu, field, heights, wet, lakes.water);
        wide(gpu, field, lakes);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
