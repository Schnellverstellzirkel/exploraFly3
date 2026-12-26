#include "pass.hpp"
#include "space.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace {
using namespace fly;

struct Probe {
    F4 sampleAt, setup, result;
};

void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

void run(std::vector<Probe> &probes) {
    Gpu gpu;
    gpu.open();
    Buffer samples;
    samples.create(gpu, probes.size() * sizeof(Probe), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    std::memcpy(samples.ptr, probes.data(), samples.size);
    Pass probe;
    probe.compute(gpu, "grime.comp", {storage(samples)});
    auto cmd = gpu.begin();
    probe.bind(cmd, 0);
    vkCmdDispatch(cmd, (probes.size() + 63) / 64, 1, 1);
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &dep);
    gpu.finish(cmd);
    std::memcpy(probes.data(), samples.ptr, samples.size);
}

// Exact rectangular pixel averages of exp(-t^2) and t^2 exp(-t^2).
// Use double precision to resolve the narrowest footprints.
struct Integrals {
    double zero{}, two{};
};

Integrals integral(double centre, double width, double scale) {
    double a = (centre - .5 * width) / scale, b = (centre + .5 * width) / scale;
    double zero = std::sqrt(pi) * .5 * (std::erf(b) - std::erf(a)) / (b - a);
    return {zero, .5 * (zero - (b * std::exp(-b * b) - a * std::exp(-a * a)) / (b - a))};
}

double ring(const Probe &p) {
    auto [x, y, wd, wa] = p.sampleAt;
    double scale = 1.2 * p.setup.x;
    Integrals cross = integral(x, wd, scale);
    double value = 0;
    for (int i = -2; i <= 2; ++i) {
        auto along = integral(y + i * double(p.setup.y), wa, scale);
        value += cross.zero * along.two + cross.two * along.zero;
    }
    return value * std::exp(1.);
}

double runnel(const Probe &p) {
    double sigma = .0042, s = p.setup.z;
    double spread = std::sqrt(sigma * sigma + .000062 * s);
    double strength = sigma * std::exp2(-4.4 * s) / spread;
    return strength * integral(p.sampleAt.y, p.sampleAt.w, std::sqrt(2.) * spread).zero;
}

double tent(double x) {
    constexpr double a = .015;
    if (x <= -a) {
        return 0.;
    }
    if (x < 0.) {
        return .5 * (x + a) * (x + a) / a;
    }
    if (x < a) {
        return a - .5 * (a - x) * (a - x) / a;
    }
    return a;
}

struct Errors {
    double sum{}, worst{};
    size_t n{};

    void add(double residual) {
        require(std::isfinite(residual), "Nonfinite filtered value");
        sum += residual * residual;
        worst = std::max(worst, std::abs(residual));
        ++n;
    }

    double rms() const { return std::sqrt(sum / n); }
};

constexpr int nx = 128, ny = 64;
constexpr double breadth = .16, pitch = .052, radius = .004;
constexpr std::array<double, 8> widths{.00005, .001, .003, .007, .012, .023, .047, .092};

void kernels(std::span<const Probe> points) {
    Errors filtered, isotropic, unfiltered, seam, stream;
    Errors motion, pointMotion;
    double lost = 0;
    for (size_t offset = 0; offset < points.size(); offset += nx * ny) {
        double mass = 0;
        double last = 0, lastPoint = 0;
        int at = 0;
        for (auto &sample : points.subspan(offset, nx * ny)) {
            double exact = ring(sample);
            auto [x, y, wd, wa] = sample.sampleAt;
            auto [newRing, oldRing, slot, oil] = sample.result;
            double r = (x * x + y * y) / (1.44 * radius * radius);
            double residual = newRing - exact;
            double pointResidual = r * std::exp(1. - r) - exact;
            filtered.add(residual);
            isotropic.add(oldRing - exact);
            unfiltered.add(pointResidual);
            // Pan 1.25 mm between samples. Score only subpixel steps,
            // excluding the reset between rows of the sample grid.
            if (at % nx && wd > breadth / nx) {
                motion.add(residual - last);
                pointMotion.add(pointResidual - lastPoint);
            }
            ++at;
            last = residual;
            lastPoint = pointResidual;
            seam.add(slot - (tent(x + .5 * wd) - tent(x - .5 * wd)) / wd);
            stream.add(oil - runnel(sample));
            mass += newRing * breadth * pitch / (nx * ny);
        }
        double expected = pi * 1.44 * radius * radius * std::exp(1.);
        lost = std::max(lost, std::abs(1. - mass / expected));
    }
    std::printf("%zu footprints · RMS ring %.7f isotropic %.7f centre %.7f · max mass "
                "error %.4f%% · worst seam %.8f · RMS stream %.7f\n",
                points.size(), filtered.rms(), isotropic.rms(), unfiltered.rms(), 100. * lost,
                seam.worst, stream.rms());
    std::printf("%zu subpixel steps · RMS motion error %.7f, centre %.7f\n", motion.n, motion.rms(),
                pointMotion.rms());
    require(filtered.rms() < .022 && filtered.rms() < .6 * isotropic.rms() &&
                filtered.rms() < .4 * unfiltered.rms(),
            "Filtered halo lost detail");
    require(lost < .025, "Excessive mass loss at distance");
    require(motion.rms() < .5 * pointMotion.rms(), "Excessive shimmer under lateral motion");
    require(seam.worst < .00015, "Seam integration error");
    require(stream.rms() < .019, "Fluid streak integration error");
}

// The transverse integral of the normalized Gaussian is unity for any
// pixel width. The remaining first-passage integral has a closed form.
constexpr int ns = 400, nh = 160;
constexpr double ds = .05, dh = .01;

void wall(std::span<const Probe> points) {
    constexpr double k = 4., area = 2.8;
    double loss = .96 * std::log(2.);
    double exact = area * pi * std::sqrt(2. / k) * std::exp(-2. * std::sqrt(k * loss));
    double mass = 0.;
    Errors coverage;
    for (auto &point : points) {
        double s = point.sampleAt.x, h = point.sampleAt.y, w = point.sampleAt.z;
        double variance = .0025 + .0015 * s;
        double d = h + .227 + .14 * std::exp2(-.48 * s);
        double f = area * std::exp(-k / s - loss * s) / (s * std::sqrt(s * variance));
        double reference = f * integral(d, w, std::sqrt(2. * variance)).zero;
        coverage.add(point.result.x - reference);
        mass += point.result.x * dh * ds;
    }
    double delta = std::abs(mass / exact - 1.);
    std::printf("Wall · RMS %.7f · integrated %.5f mg · mass error %.6f%%\n", coverage.rms(),
                mass * 64., 100. * delta);
    require(coverage.rms() < .00025 && delta < .0001, "Boundary-layer capture error");
}

void surfaces(std::span<const Probe> points) {
    constexpr F4 clean{.418f, .429f, .31f, .35f};
    auto unchanged = [&](int i) {
        auto paint = points[i].result;
        return length(paint.xyz() - clean.xyz()) < 1e-6 && std::abs(paint.w - clean.w) < 1e-6;
    };
    for (int i : {0, 3, 5, 7, 9}) {
        require(unchanged(i), "Residue outside the source or on the wrong side");
    }
    auto lip = points[1].result;
    auto shoulder = points[2].result;
    auto hatch = points[4].result;
    auto wing = points[6].result;
    auto contact = points[8].result;
    auto starboard = points[10].result;
    auto port = points[11].result;
    auto tail = points[12].result;
    require(lip.y < .94 * clean.y && lip.y > .48 * clean.y && lip.w > .38,
            "Fairing needs a local diffuse soot deposit");
    require(lip.z / clean.z < lip.y / clean.y && lip.y / clean.y < lip.x / clean.x,
            "Unexpected spectral order");
    require(shoulder.y > lip.y && shoulder.y > .94 * clean.y, "Stain reaches the aft shoulder");
    for (auto film : {starboard, port}) {
        require(film.y > .40 * clean.y && film.y < .82 * clean.y && film.w > .39,
                "Missing or excessive deposit on the lower panel");
    }
    require(tail.y > .91 * clean.y, "Boundary-layer deposit spreads too far aft");
    require(contact.y < lip.y && contact.w > lip.w, "Missing deposit at the fairing contact");
    require(hatch.y < .97 * clean.y && hatch.w < .32 && wing.w < clean.w,
            "Fluid residue must darken and smooth");
    std::printf("Green transmission · fairing %.4f shoulder %.4f hatch %.4f filler %.4f · "
                "roughness %.4f %.4f %.4f %.4f\n",
                lip.y / clean.y, shoulder.y / clean.y, hatch.y / clean.y, wing.y / clean.y, lip.w,
                shoulder.w, hatch.w, wing.w);
    std::printf("Lower panel · starboard %.4f port %.4f tail %.4f\n", starboard.y / clean.y,
                port.y / clean.y, tail.y / clean.y);
}
} // namespace

int main() try {
    std::vector<Probe> samples;
    samples.reserve(nx * ny * widths.size() * widths.size() + ns * nh + 13);
    for (double wd : widths) {
        for (double wa : widths) {
            for (int y = 0; y < ny; ++y) {
                for (int x = 0; x < nx; ++x) {
                    samples.push_back({{float(((x + .5) / nx - .5) * breadth),
                                        float(((y + .5) / ny - .5) * pitch), float(wd), float(wa)},
                                       {float(radius), float(pitch), .10f, -1}});
                }
            }
        }
    }
    auto n = samples.size();
    for (int i = 0; i < ns; ++i) {
        for (int j = 0; j < nh; ++j) {
            double s = (i + .5) * ds, h = (j + .5) * dh - 1.;
            samples.push_back(
                {{float(s), float(h), float(widths[i % widths.size()]), 0}, {0, 0, 0, -2}});
        }
    }
    // The full shader must distinguish a service hatch from its port
    // counterpart, and a filler on top of a wing from its lower surface.
    auto panel = [&](int finish, double x, double y, double z, double h, double nz,
                     float liner = 0.f) {
        samples.push_back({pack({x, y, z}, h), {float(nz), .001f, liner, float(finish)}});
    };
    panel(1, .61, -.9, -.15, 0, 0);
    panel(1, .638, -1.43, -.15, 0, 0);
    panel(0, .35, -4., .04, 0, 0);
    panel(0, -.76, 1.962, .07, -.055, 0);
    panel(0, .76, 1.962, .07, -.055, 0);
    panel(0, .76, 2.10, .07, -.055, 0);
    panel(2, 4.425, .415, -.3, 0, 1);
    panel(2, 4.425, .415, -.5, 0, -1);
    panel(1, .638, -1.43, -.15, 0, 0, 1);
    panel(1, .52, 4.4, -.1, 0, 0, 1);
    panel(0, .39, -3.05, -.28, -.32, 0);
    panel(0, -.39, -3.05, -.28, -.32, 0);
    panel(0, .14, -6.1, -.19, -.32, 0);
    run(samples);
    kernels(std::span(samples).first(n));
    wall(std::span(samples).subspan(n, ns * nh));
    surfaces(std::span(samples).subspan(n + ns * nh));
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
