#include "buffer_dependency.hpp"
#include "markings.hpp"
#include "pass.hpp"
#include "read_pack.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <stdexcept>

using namespace fly;

namespace {
struct Stroke {
    float a, b, left, right, endLeft, endRight;
};

struct Pixel {
    F4 point, grad;
};

struct Point {
    double x, y;
};

struct Polygon {
    Point points[12]{};
    unsigned count{};

    // Independent Sutherland-Hodgman clipping of the footprint by each
    // of the four world-space half planes. All geometry is double.
    void clip(auto side) {
        if (count == 0) {
            return;
        }
        Polygon out;
        Point q = points[count - 1];
        double d = side(q);
        for (unsigned i = 0; i < count; ++i) {
            Point r = points[i];
            double e = side(r);
            if ((d >= 0.) != (e >= 0.)) {
                double t = d / (d - e);
                out.points[out.count++] = {q.x + t * (r.x - q.x), q.y + t * (r.y - q.y)};
            }
            if (e >= 0.) {
                out.points[out.count++] = r;
            }
            q = r;
            d = e;
        }
        *this = out;
    }

    double area() const {
        double area = 0.;
        if (count > 2) {
            Point p = points[count - 1];
            for (unsigned i = 0; i < count; ++i) {
                Point q = points[i];
                area += p.x * q.y - p.y * q.x;
                p = q;
            }
        }
        return std::abs(area) * .5;
    }
};

double reference(Pixel v, std::span<const Stroke> shapes) {
    auto [x, y, j, pad] = v.point;
    const auto [a, b, c, d] = v.grad;
    auto corner = [&](double u, double w) -> Point { return {u * a + w * c, u * b + w * d}; };
    Polygon box{{corner(-.5, -.5), corner(.5, -.5), corner(.5, .5), corner(-.5, .5)}, 4};
    double accum = 0.;
    const double extent = .5 * (std::abs(double(b)) + std::abs(double(d)));
    for (auto s : shapes) {
        auto lo = double(s.a) - y, hi = double(s.b) - y;
        if (lo >= extent || hi <= -extent) {
            continue;
        }
        Polygon p = box;
        p.clip([&](Point q) { return q.y - lo; });
        p.clip([&](Point q) { return hi - q.y; });
        auto edge = [&](double left, double right, double height) {
            return left - x + (right - left) * ((height - lo) / (hi - lo));
        };
        p.clip([&](Point q) { return q.x - edge(s.left, s.endLeft, q.y); });
        p.clip([&](Point q) { return edge(s.right, s.endRight, q.y) - q.x; });
        accum += p.area();
    }
    return accum / box.area();
}

void append(std::vector<Pixel> &pixels, std::vector<double> &truth, unsigned strip,
            std::span<const Stroke> shapes, const std::array<std::vector<Stroke>, 2> &layers) {
    std::mt19937 rng(481 + strip);
    auto rand = [&]() { return double(rng()) / (double(rng.max()) + 1.); };
    for (auto s : shapes) {
        for (int i = 0; i < 512; ++i) {
            // Deliberately oversample corners, grazing footprints, almost
            // horizontal edges, rotations and mirrored screen bases.
            double width = .004 * std::exp2(10. * rand());
            double height = width * std::exp2(8. * rand());
            double theta = i % 8 ? rand() * pi : 0., phi = i % 7 ? rand() * pi : 0.;
            auto transform = [&](double u, double w) {
                double a = (u * std::cos(phi) - w * std::sin(phi)) * width;
                double b = (u * std::sin(phi) + w * std::cos(phi)) * height * (i % 2 ? 1. : -1.);
                return Point{a * std::cos(theta) - b * std::sin(theta),
                             a * std::sin(theta) + b * std::cos(theta)};
            };
            auto r = transform(1., 0.), u = transform(0., 1.),
                 shift = transform(rand() - .5, rand() - .5);
            double t = i % 3 == 0 ? 0. : (i % 3 == 1 ? 1. : rand());
            double x =
                (i / 3) % 2 ? std::lerp(s.left, s.endLeft, t) : std::lerp(s.right, s.endRight, t);
            double y = std::lerp(s.a, s.b, t);
            Pixel p{{float(x + shift.x), float(y + shift.y), float(strip), 0.f},
                    {float(r.x), float(r.y), float(u.x), float(u.y)}};
            pixels.push_back(p);
            for (auto &layer : layers) {
                truth.push_back(reference(p, layer));
            }
        }
    }
}
} // namespace

int main() {
    auto raw = readPack("assets/kerrville.paint.zst", 1u << 16);
    auto ink = prepareMarkings(raw);
    std::vector<Pixel> pixels;
    std::vector<double> truth;
    size_t cursor = 16;
    uint32_t counts[2];
    std::memcpy(counts, raw.data() + 8, sizeof counts);
    auto colours = raw.data() + cursor + (counts[0] + counts[1]) * sizeof(Stroke);
    bool coloured = !std::memcmp(raw.data(), "EFINK002", 8);
    unsigned bit = 0;
    for (unsigned j = 0; j < 2; ++j) {
        auto count = counts[j];
        std::vector<Stroke> shapes(count);
        std::memcpy(shapes.data(), raw.data() + cursor, count * sizeof(Stroke));
        cursor += count * sizeof(Stroke);
        std::array<std::vector<Stroke>, 2> layers;
        for (auto s : shapes) {
            bool yellow = coloured && ((colours[bit / 8] >> (bit % 8)) & 1);
            layers[yellow].push_back(s);
            ++bit;
        }
        append(pixels, truth, j, shapes, layers);
    }

    Gpu gpu;
    gpu.open();
    Buffer paint, samples, result;
    paint.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, ink.data(), ink.size() * sizeof(F4));
    samples.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, pixels.data(),
                   pixels.size() * sizeof(Pixel));
    result.create(gpu, sizeof(float) * truth.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass probe;
    probe.compute(gpu, "markcheck.comp",
                  {storage(samples), storage(result), slot(12, storage(paint))});
    auto cmd = gpu.begin();
    probe.bind(cmd, 0);
    vkCmdDispatch(cmd, (pixels.size() + 63) / 64, 1, 1);
    bufferDependency(cmd, result, 0, result.size, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                     VK_ACCESS_2_HOST_READ_BIT);
    gpu.finish(cmd);
    auto values = static_cast<const float *>(result.ptr);
    std::vector<double> diff;
    double avg = 0.;
    for (size_t i = 0; i < pixels.size(); ++i) {
        double e = 0.;
        for (auto k : {2 * i, 2 * i + 1}) {
            if (!(values[k] >= 0.f && values[k] <= 1.f && truth[k] >= 0. && truth[k] < 1.00001)) {
                throw std::runtime_error("Invalid paint integral");
            }
            e = std::max(e, std::abs(values[k] - truth[k]));
        }
        avg += e;
        diff.push_back(e);
    }
    auto worst = std::max_element(diff.begin(), diff.end()) - diff.begin();
    auto v = pixels[worst];
    std::printf("Worst at %.6f %.6f, J %.6f %.6f %.6f %.6f, GPU %.7f %.7f expected %.7f %.7f\n",
                v.point.x, v.point.y, v.grad.x, v.grad.y, v.grad.z, v.grad.w, values[2 * worst],
                values[2 * worst + 1], truth[2 * worst], truth[2 * worst + 1]);
    std::sort(diff.begin(), diff.end());
    std::printf("%zu footprints, %zu bytes. Coverage error mean %.8g, p99 %.8g, worst %.8g\n",
                pixels.size(), ink.size() * sizeof(F4), avg / diff.size(),
                diff[diff.size() * 99 / 100], diff.back());
    return diff.back() < .002 && diff[diff.size() * 99 / 100] < .0001 ? 0 : 1;
}
