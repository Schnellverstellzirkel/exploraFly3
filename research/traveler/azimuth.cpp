#include "buffer_dependency.hpp"
#include "pass.hpp"
#include "space.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
// Sample the actual broadening integral, independent of the closed
// form in the production shader. Midpoint quadrature is periodic.
double reference(double l, double v, double angle, double q) {
    double b = std::sqrt((1. - l * l) * (1. - v * v));
    double sum = 0.;
    constexpr int n = 8192;
    for (int k = 0; k < n; ++k) {
        const double delta = 2. * pi * (k + .5) / n;
        double scatter = (1. - q * q) / (1. + q * q - 2. * q * std::cos(delta));
        double core = (l + v) / (1. + l * v - b * std::cos(angle + delta));
        sum += scatter * core;
    }
    return sum / n;
}

double length2(double l, double v, double angle) {
    // Surface to light and surface to eye, phi=0 is the specular azimuth.
    const double a = std::sqrt(1. - l * l), b = std::sqrt(1. - v * v);
    const double x = a - b * std::cos(angle), y = b * std::sin(angle), z = l + v;
    return x * x + y * y + z * z;
}
} // namespace

int main() {
    constexpr int nV = 96, nPhi = 1024;
    std::vector<F4> samples;
    std::vector<double> truth;
    auto put = [&](double l, double v, double angle, double q) {
        samples.push_back({float(l), float(v), float(length2(l, v, angle)), float(q)});
    };
    for (double q : {0., .40, .74, .92, .986}) {
        for (double l : {.008, .153, .65, 1.}) {
            for (double v : {.006, .024, .18, .6, .98, 1.}) {
                for (double angle : {0., .001, .04, .22, .85, 1.42, pi}) {
                    put(l, v, angle, q);
                    truth.push_back(reference(l, v, angle, q));
                }
            }
        }
    }
    for (double q : {0., .40, .74, .92, .986, .998}) {
        for (double l : {.001, .04, .153, .45, .86, 1.}) {
            for (int j = 0; j < nV; ++j) {
                double v = (j + .5) / nV;
                for (int k = 0; k < nPhi; ++k) {
                    put(l, v, 2. * pi * (k + .5) / nPhi, q);
                }
            }
        }
    }

    Gpu gpu;
    gpu.open();
    Buffer input, result;
    input.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, samples.data(),
                 samples.size() * sizeof(F4));
    result.create(gpu, samples.size() * sizeof(float) * 2, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                  true);
    Pass probe;
    probe.compute(gpu, "azimuthcheck.comp", {storage(input), storage(result)});
    auto cmd = gpu.begin();
    probe.bind(cmd, 0);
    vkCmdDispatch(cmd, (samples.size() + 63) / 64, 1, 1);
    bufferDependency(cmd, result, 0, result.size, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                     VK_ACCESS_2_HOST_READ_BIT);
    gpu.finish(cmd);
    auto values = static_cast<const float *>(result.ptr);
    double maxError = 0., maxPower = 0., maxReciprocal = 0.;
    for (size_t i = 0; i < samples.size(); ++i) {
        double f = values[i * 2], r = values[i * 2 + 1];
        if (!(f > 0. && r > 0. && std::isfinite(f + r))) {
            throw std::runtime_error("Invalid response");
        }
        maxReciprocal = std::max(maxReciprocal, std::abs(r / f - 1.));
        if (i < truth.size()) {
            maxError = std::max(maxError, std::abs(f / truth[i] - 1.));
        }
    }
    for (size_t i = truth.size(); i < samples.size(); i += nPhi * nV) {
        double power = 0.;
        for (int j = 0; j < nPhi * nV; ++j) {
            power += 2. * samples[i + j].y * values[2 * (i + j)];
        }
        maxPower = std::max(maxPower, std::abs(power / (nPhi * nV) - 1.));
    }
    std::printf(
        "%zu samples. Relative errors vs convolution %.8g, white furnace %.8g, reciprocity %.8g\n",
        samples.size(), maxError, maxPower, maxReciprocal);
    return maxError < .00002 && maxPower < .00002 && maxReciprocal < .000001 ? 0 : 1;
}
