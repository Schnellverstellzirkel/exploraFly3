#include "clouds.hpp"
#include "sky.hpp"
#include <bit>
#include <cstring>

namespace fly {
namespace {
constexpr auto usage =
    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
constexpr auto bytes = VK_FORMAT_R8G8B8A8_UNORM;
constexpr int bins = 16;
// The last channel tracks a collimated beam at normal incidence. Its
// scattered part enters the angular bins and never becomes a beam again.
constexpr int directions = bins + 1;
using Vector = std::array<double, directions>;
template <size_t N> using Columns = std::array<std::array<double, N>, directions>;
using Matrix = Columns<directions>;

struct Layer {
    Matrix r{}, t{};
};

struct Phase {
    Vector mu{}, weight{};
    static constexpr int azimuths = 64;
    std::array<double, azimuths> heading{};
    Phase();
    double mean(double into, double out) const;
};

// Angular quadrature on a hemisphere, with the polar cosine in [0,1].
Phase::Phase() {
    for (int i = 0; i < bins; ++i) {
        double x = -std::cos(pi * (i + .75) / (bins + .5)), slope = 0.;
        for (int iter = 0; iter < 6; ++iter) {
            double p = 1., q = x;
            for (int n = 2; n <= bins; ++n) {
                double r = ((2 * n - 1) * x * q - (n - 1) * p) / n;
                p = q;
                q = r;
            }
            slope = bins * (p - x * q) / (1. - x * x);
            x -= q / slope;
        }
        mu[i] = .5 * (1. + x);
        weight[i] = 1. / ((1. - x * x) * slope * slope);
    }
    mu[bins] = 1.;
    for (int k = 0; k < azimuths; k++) {
        heading[k] = std::cos(pi * (k + .5) / azimuths);
    }
}

double phase(double cosine) {
    constexpr double g = .862; // MODIS C6, 10 µm liquid droplets, 0.66 µm band
    double q = 1. + g * g - 2. * g * cosine;
    return ((1. - g * g) / (4. * pi)) / (q * std::sqrt(q));
}

double Phase::mean(double into, double out) const {
    double a = into * out;
    double b = std::sqrt((1. - into * into) * (1. - out * out));
    double sum = 0.;
    for (double c : heading) {
        sum += phase(a + b * c);
    }
    return sum / azimuths;
}

template <size_t N> Columns<N> product(const Matrix &a, const Columns<N> &b) {
    Columns<N> c{};
    for (int i = 0; i < directions; ++i) {
        for (int k = 0; k < directions; ++k) {
            for (size_t j = 0; j < N; ++j) {
                c[i][j] += a[i][k] * b[k][j];
            }
        }
    }
    return c;
}

// For adjoining layers the internal flux solves (I-R₁R₂)D=T. Each
// reflectance is nonnegative with column sums below one, giving a
// strictly column diagonally dominant system.
template <size_t N> Columns<N> internalFlux(const Matrix &r1, const Matrix &r2, Columns<N> t) {
    auto a = product(r1, r2);
    for (int i = 0; i < directions; i++) {
        for (double &x : a[i]) {
            x = -x;
        }
        a[i][i] += 1.;
    }
    for (int k = 0; k < directions; k++) {
        double scale = 1. / a[k][k];
        for (int j = k + 1; j < directions; j++) {
            a[k][j] *= scale;
        }
        for (double &x : t[k]) {
            x *= scale;
        }
        for (int i = 0; i < directions; i++) {
            if (i == k) {
                continue;
            }
            double c = a[i][k];
            for (int j = k + 1; j < directions; j++) {
                a[i][j] -= c * a[k][j];
            }
            for (size_t j = 0; j < N; j++) {
                t[i][j] -= c * t[k][j];
            }
        }
    }
    return t;
}

using Layers = std::array<Layer, CloudSource::lengths>;

void buildSource(CloudSource &source, const Layers &layers, const Phase &p) {
    // At every possible scattering angle, project both hemispheres onto
    // the outgoing direction. The quadrature carries flux, so divide
    // each bin by the absolute cosine of its incident directions.
    std::array<Vector, CloudSource::angles> plus{}, minus{};
    Vector sky{};
    for (int i = 0; i < bins; i++) {
        sky[i] = 2. * pi * p.mu[i] * p.weight[i];
    }
    for (int k = 0; k < source.angles; k++) {
        double u = double(k) / (source.angles - 1);
        double v = u / (2. - u);
        double cosine = 1. - 2. * v * v;
        double area = 0.;
        for (int i = 0; i < bins; i++) {
            plus[k][i] = p.mean(p.mu[i], cosine) / p.mu[i];
            minus[k][i] = p.mean(-p.mu[i], cosine) / p.mu[i];
            area += (plus[k][i] + minus[k][i]) * sky[i];
        }
        for (int i = 0; i < bins; i++) {
            plus[k][i] /= area;
            minus[k][i] /= area;
        }
        plus[k][bins] = phase(cosine);
    }
    for (int a = 0; a < source.lengths; a++) {
        auto &above = layers[a];
        Columns<2> incident{};
        for (int i = 0; i < directions; i++) {
            incident[i][0] = above.t[i][bins];
            for (int j = 0; j < bins; j++) {
                incident[i][1] += above.t[i][j] * sky[j];
            }
        }
        for (int b = 0; b < source.lengths; b++) {
            auto &below = layers[b];
            auto down = internalFlux(above.r, below.r, incident);
            auto up = product(below.r, down);
            for (int k = 0; k < source.angles; k++) {
                double beam = 0., skyFraction = 0.;
                for (int i = 0; i < directions; i++) {
                    beam += plus[k][i] * down[i][0] + minus[k][i] * up[i][0];
                    skyFraction += plus[k][i] * down[i][1] + minus[k][i] * up[i][1];
                }
                std::size_t loc = (k * source.lengths + b) * source.lengths + a;
                auto half = [](double x) { return std::bit_cast<uint16_t>(_Float16(x)); };
                source.pixels[loc] = {half(beam), half(std::clamp(skyFraction, 0., 1.))};
            }
        }
    }
}
} // namespace

void CloudSlab::build(CloudSource *source) {
    Phase p;
    const auto &mu = p.mu;
    const auto &weight = p.weight;
    Matrix forward{}, backward{};
    for (int j = 0; j < directions; ++j) {
        double area = 0.;
        for (int i = 0; i < bins; ++i) {
            forward[i][j] = weight[i] * p.mean(mu[i], mu[j]);
            backward[i][j] = weight[i] * p.mean(mu[i], -mu[j]);
            area += forward[i][j] + backward[i][j];
        }
        for (int i = 0; i < bins; ++i) {
            forward[i][j] /= area;
            backward[i][j] /= area;
        }
    }
    Layers layers;
    for (int i = 0; i < directions; i++) {
        layers[0].t[i][i] = 1.;
    }
    // Interleaving four doubling sequences gives four optical depths per
    // octave with no general layer composition and no per-frame solver.
    constexpr int thin = -20;
    for (int s = 0; s < 4; ++s) {
        double delta = std::exp2(thin + s / 4.);
        Matrix r{}, t{};
        for (int j = 0; j < directions; ++j) {
            double loss = -std::expm1(-delta / mu[j]);
            for (int i = 0; i < directions; ++i) {
                r[i][j] = loss * backward[i][j];
                t[i][j] = loss * forward[i][j];
            }
            t[j][j] += 1. - loss;
        }
        for (int row = 4 * (thin + 12) + s; row < height; row += 4) {
            if (source && row >= 32) {
                layers[row - 31] = {r, t};
            }
            if (row >= 0) {
                Vector transmit{};
                double diffuse = 0.;
                for (int j = 0; j < directions; ++j) {
                    for (int i = 0; i < directions; ++i) {
                        transmit[j] += t[i][j];
                    }
                    diffuse += 2. * weight[j] * mu[j] * transmit[j];
                }
                int j = 0;
                for (int x = 0; x < width; x++) {
                    double sun = double(x) / (width - 1);
                    while (j + 2 < directions && mu[j + 1] < sun) {
                        j++;
                    }
                    double f = std::clamp((sun - mu[j]) / (mu[j + 1] - mu[j]), 0., 1.);
                    double spec = std::lerp(transmit[j], transmit[j + 1], f);
                    at(x, row) = {float(spec), float(diffuse), 0, 1};
                }
            }
            if (row + 4 >= height) {
                break;
            }
            auto middle = internalFlux(r, r, t);
            auto add = product(t, product(r, middle));
            t = product(t, middle);
            for (int i = 0; i < directions; ++i) {
                for (int j = 0; j < directions; ++j) {
                    r[i][j] += add[i][j];
                }
            }
        }
    }
    if (source) {
        buildSource(*source, layers, p);
    }
}

F4 Weather::phase(Point eye, double seconds) const {
    // Reduce before narrowing. A long flight or a map origin shift must not
    // cost metre-scale precision in the cloud field or its shadows.
    V3 q = (eye - Point{}) - offset - wind * seconds;
    return {float(std::remainder(q.x, Clouds::period)), float(std::remainder(q.y, Clouds::period)),
            float(base), float(std::clamp(cover, 0., 1.))};
}

void Weather::lighting(const Sky &sky, V3 towardSun, F4 &beam, F4 &diffuse) const {
    if (cover <= 0.) {
        beam = {};
        diffuse = {};
        return;
    }
    // At low elevations, even two kilometres of cloud can span a marked
    // change of solar colour. Store the central value and two relative
    // slopes. Rayleigh and spectrally neutral extinction span the local
    // derivatives below the ozone layer.
    double mu = unit(towardSun).z;
    constexpr V3 tint{1., .982, .965};
    double h = std::clamp(base * .001 + 1.024, .0, air::top);
    auto centre = sky.sun.atHeight(h, mu);
    auto above = sky.sun.atHeight(h + 1.024, mu);
    auto below = sky.sun.atHeight(h - 1.024, mu);
    if (centre.x == 0.) {
        centre = .5 * (above + below);
    }
    auto slope = [](double difference, double middle) {
        return std::clamp(.5 * difference / std::max(middle, 1.e-8), -1., 1.);
    };
    beam = pack(hadamard(centre, tint), slope(above.x - below.x, centre.x));
    diffuse =
        pack(hadamard(sky.irradiance.atHeight(h, mu), tint), slope(above.z - below.z, centre.z));
}

void Clouds::create(const Gpu &gpu) {
    eddies.create(gpu, {noiseWidth, noiseWidth}, bytes, usage, 1, noiseWidth);
    body.create(gpu, {width, width}, bytes, usage, 1, slices);
    CloudSlab response;
    CloudSource radiance;
    response.build(&radiance);
    source.create(gpu, {radiance.lengths, radiance.lengths}, VK_FORMAT_R16G16_SFLOAT,
                  VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, radiance.angles);
    Buffer stage;
    stage.create(gpu, sizeof(radiance.pixels), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    std::memcpy(stage.ptr, radiance.pixels.data(), sizeof(radiance.pixels));
    slabs.upload(gpu, {response.width, response.height}, VK_FORMAT_R32G32B32A32_SFLOAT,
                 response.pixels.data(), sizeof(response.pixels));
    shade.create(gpu, {768, 768}, bytes, usage, 6);
    flux.create(gpu, {384, 384}, bytes, usage);
    shadow.compute(gpu, "cloudshade.comp",
                   {texture(body, gpu.repeat), texture(slabs, gpu.linear),
                    levels[0].target(shade, 0), output(flux), texture(eddies, gpu.repeat)},
                   sizeof(F4));
    spread.compute(gpu, "cloudspread.comp",
                   {texture(flux, gpu.repeat), levels[1].target(shade, 1),
                    levels[2].target(shade, 2), levels[3].target(shade, 3),
                    levels[4].target(shade, 4), levels[5].target(shade, 5)});
    shape.compute(gpu, "cloudfield.comp", {texture(eddies, gpu.repeat), output(body)},
                  2 * sizeof(float));
    distance.compute(gpu, "cloudaxis.comp", {output(body)}, sizeof(int));
    paths.compute(gpu, "cloudpaths.comp", {output(body)}, sizeof(F4));
    Pass seed;
    seed.compute(gpu, "cloudnoise.comp", {output(eddies)});
    auto cmd = gpu.begin();
    source.transition(cmd, copyTo);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {radiance.lengths, radiance.lengths, radiance.angles};
    vkCmdCopyBufferToImage(cmd, stage.handle, source.handle, copyTo.layout, 1, &copy);
    source.transition(cmd, sampled);
    eddies.transition(cmd, storeOnly);
    seed.bind(cmd, 0);
    vkCmdDispatch(cmd, noiseWidth / 8, noiseWidth / 8, noiseWidth);
    eddies.transition(cmd, sampled);
    gpu.finish(cmd);
}

void Clouds::allocateViews(const Gpu &gpu, VkExtent2D size, VkExtent2D reflected, Image &mainView,
                           Image &reflection) {
    auto allocate = [&](Image &target, VkExtent2D extent, uint32_t divide) {
        VkExtent2D dims{(extent.width + divide - 1) / divide,
                        (extent.height + divide - 1) / divide};
        target.create(gpu, dims, VK_FORMAT_R16G16B16A16_SFLOAT,
                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    };
    allocate(mainView, size, 3);
    allocate(reflection, reflected, 2);
}

void Clouds::createViews(const Gpu &gpu, Binding scene, VkExtent2D size, VkExtent2D reflected,
                         const Image *depth, const Image *mirrorDepth) {
    hasDepth = depth != nullptr;
    hasMirrorDepth = mirrorDepth != nullptr;
    allocateViews(gpu, size, reflected, view, mirror);
    rays.compute(gpu, "cloudray.comp",
                 {scene, texture(body, gpu.repeat), texture(source, gpu.linear),
                  texture(eddies, gpu.repeat), output(view), output(mirror),
                  slot(6, texture(depth ? *depth : slabs, gpu.nearest)),
                  slot(7, texture(mirrorDepth ? *mirrorDepth : slabs, gpu.nearest))},
                 sizeof(uint32_t));
}

bool Clouds::draw(VkCommandBuffer cmd, uint32_t frame, double cover, bool needMirror) {
    if (cover <= 0.) {
        if (!view.use.stage) {
            view.transition(cmd, sampled);
        }
        if (!mirror.use.stage) {
            mirror.transition(cmd, sampled);
        }
        return false;
    }
    view.transition(cmd, storeOnly);
    // Both storage descriptors are live in the main dispatch, even if a
    // tie between water planes suppresses the reflected dispatch.
    mirror.transition(cmd, storeOnly);
    uint32_t mainFlags = hasDepth ? 1u : 0u;
    rays.bind(cmd, frame, &mainFlags);
    vkCmdDispatch(cmd, (view.extent.width + 7) / 8, (view.extent.height + 7) / 8, 1);
    if (needMirror) {
        uint32_t mirrorFlags = 2u | uint32_t(hasMirrorDepth);
        rays.bind(cmd, frame, &mirrorFlags);
        vkCmdDispatch(cmd, (mirror.extent.width + 7) / 8, (mirror.extent.height + 7) / 8, 1);
    }
    mirror.transition(cmd, sampled);
    view.transition(cmd, sampled);
    return true;
}

std::array<float, 2> Clouds::saturation(double cover) {
    if (cover <= 0.) {
        return {-1.f, 0.f};
    }
    // Fit the areal cover of the procedural layer in log odds.
    double c = std::clamp(cover, .001, .999);
    double x = std::log(c / (1. - c));
    float offset = float(.7 * (x * (.109 - .0048 * x) - .051));
    // Condensing after interpolation loses water in sparse columns.
    // These UNORM increments preserve integrated mass versus direct
    // evaluation of the unfiltered procedural profile.
    double extra = x * (.082 * x - .591) + 1.863;
    return {offset, float(extra / 255.)};
}

void Clouds::fill(VkCommandBuffer cmd, double cover, Frame *timer) {
    amount = cover;
    last = {};
    auto bias = saturation(cover);
    body.transition(cmd, storeOnly);
    shape.bind(cmd, 0, bias.data());
    vkCmdDispatch(cmd, width / 8, width / 4, 1);
    measure(timer, "condensate");
    constexpr Use edit{storeOnly.layout, storeOnly.stage,
                       storeOnly.access | VK_ACCESS_2_SHADER_STORAGE_READ_BIT};
    for (int axis : {0, 1}) {
        body.transition(cmd, edit);
        distance.bind(cmd, 0, &axis);
        vkCmdDispatch(cmd, width, slices, 1);
        measure(timer, axis == 0 ? "cloudX" : "cloudY");
    }
    body.transition(cmd, sampled);
}

bool Clouds::update(VkCommandBuffer cmd, V3 towardSun, double cover) {
    cover = std::clamp(cover, 0., 1.);
    if (cover <= 0.) {
        // Clear views bypass cloud samples. A bound descriptor still
        // requires its image to be in the declared layout.
        if (!shade.use.stage) {
            shade.transition(cmd, sampled);
            body.transition(cmd, sampled);
        }
        return false;
    }
    V3 sun = unit(towardSun);
    F4 next = pack(sun, std::min(192., std::ceil(40. / std::max(.06, sun.z))));
    if (cover == amount && norm2(next.xyz() - last.xyz()) == 0.) {
        return false;
    }
    if (cover != amount) {
        fill(cmd, cover);
    }
    last = next;
    shade.transition(cmd, storeOnly);
    flux.transition(cmd, storeOnly);
    shadow.bind(cmd, 0, &next);
    vkCmdDispatch(cmd, shade.extent.width / 8, shade.extent.height / 8, 1);
    flux.transition(cmd, sampled);
    spread.bind(cmd, 0);
    vkCmdDispatch(cmd, flux.extent.width / 8, flux.extent.height / 8, 5);
    shade.transition(cmd, sampled);
    constexpr Use edit{storeOnly.layout, storeOnly.stage,
                       storeOnly.access | VK_ACCESS_2_SHADER_STORAGE_READ_BIT};
    body.transition(cmd, edit);
    paths.bind(cmd, 0, &next);
    vkCmdDispatch(cmd, width / 8, width / 8, 1);
    body.transition(cmd, sampled);
    return true;
}
} // namespace fly
