#include "shadow.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>
using namespace fly;

namespace {
double sampleHeight(const std::vector<uint16_t> &z, int w, int h, double x, double y) {
    auto get = [&](int i, int j) {
        i = std::clamp(i, 0, w - 1);
        j = std::clamp(j, 0, h - 1);
        return altitude(z[j * w + i]);
    };
    int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    double fx = x - x0, fy = y - y0;
    double r0 = std::lerp(get(x0, y0), get(x0 + 1, y0), fx);
    double r1 = std::lerp(get(x0, y0 + 1), get(x0 + 1, y0 + 1), fx);
    return std::lerp(r0, r1, fy);
}

void decodeShadow(uint32_t q, double &mid, double &radius) {
    constexpr uint32_t stride = (15u * (1u << 23) + 63u) / 127u;
    radius = std::bit_cast<float>(std::bit_cast<uint32_t>(.125f) + ((q >> 15) & 127u) * stride);
    double c = q & 32767u;
    mid = c == 0 ? -4096. : std::min(c * .125 - 128., c * 4. - 2112.);
}

double pchipSlope(double d0, double d1) {
    return d0 * d1 > 0. ? (2. * d0 * d1) / (d0 + d1) : 0.;
}

double evalPchip(const double y[4], double t, double &deriv, double &segMin, double &segMax) {
    double tc = std::clamp(t, 0., 3.);
    double d0 = y[1] - y[0], d1 = y[2] - y[1], d2 = y[3] - y[2];
    double m1 = pchipSlope(d0, d1), m2 = pchipSlope(d1, d2);
    double ya, yb, ma, mb, u;
    if (tc < 1.) {
        u = tc;
        ya = y[0];
        yb = y[1];
        ma = d0;
        mb = m1;
    } else if (tc < 2.) {
        u = tc - 1.;
        ya = y[1];
        yb = y[2];
        ma = m1;
        mb = m2;
    } else {
        u = tc - 2.;
        ya = y[2];
        yb = y[3];
        ma = m2;
        mb = d2;
    }
    segMin = std::min(ya, yb);
    segMax = std::max(ya, yb);
    double u2 = u * u, u3 = u2 * u;
    deriv = (t < 0. || t > 3.)
                ? 0.
                : (6. * u2 - 6. * u) * (ya - yb) + (3. * u2 - 4. * u + 1.) * ma +
                      (3. * u2 - 2. * u) * mb;
    return (2. * u3 - 3. * u2 + 1.) * ya + (u3 - 2. * u2 + u) * ma + (-2. * u3 + 3. * u2) * yb +
           (u3 - u2) * mb;
}

double evalWaterLight(const uint32_t *data, int w, int h, const Sweep &setup, V3 sun, double cx,
                      double cy, double z) {
    auto ax = setup.axis;
    bool swapped = ax.x > 0.f;
    double px = swapped ? cy : cx, py = swapped ? cx : cy;
    py -= double(ax.z) * ((px - double(ax.w)) * double(ax.y));
    if (swapped) {
        std::swap(px, py);
    }
    double pRow = swapped ? px : py, pMaj = swapped ? py : px;
    int iRow = int(std::floor(pRow)), iMaj = int(std::floor(pMaj));
    double fRow = pRow - iRow, fMaj = pMaj - iMaj;
    auto fetch = [&](int u, int v, double &m, double &r) {
        int uu = ((u % w) + w) % w, vv = ((v % h) + h) % h;
        decodeShadow(data[vv * w + uu], m, r);
    };
    double ms[4], rs[4];
    for (int k = 0; k < 4; ++k) {
        int rr = iRow - 1 + k;
        double m0, r0, m1, r1;
        if (swapped) {
            fetch(rr, iMaj, m0, r0);
            fetch(rr, iMaj + 1, m1, r1);
        } else {
            fetch(iMaj, rr, m0, r0);
            fetch(iMaj + 1, rr, m1, r1);
        }
        ms[k] = std::lerp(m0, m1, fMaj);
        rs[k] = std::lerp(r0, r1, fMaj);
    }
    double mMax = std::max({ms[0], ms[1], ms[2], ms[3]});
    double mMin = std::min({ms[0], ms[1], ms[2], ms[3]});
    double rMax = std::max({rs[0], rs[1], rs[2], rs[3]});
    if (mMax < z - rMax - .25) {
        return 1.;
    }
    if (mMin > z + rMax + .25) {
        return 0.;
    }
    if (mMin < -2000.) {
        double rValid = .125;
        for (int k = 0; k < 4; ++k) {
            if (ms[k] >= -2000.) {
                rValid = std::max(rValid, rs[k]);
            }
        }
        double cosElev = std::hypot(sun.x, sun.y);
        double floorH =
            std::min(z - 4. * rValid, -rValid * (std::max(0., sun.z) * cosElev / .00465003352));
        for (int k = 0; k < 4; ++k) {
            if (ms[k] < -2000.) {
                ms[k] = floorH;
                rs[k] = rValid;
            }
        }
        rMax = std::max({rs[0], rs[1], rs[2], rs[3]});
    }
    double cosElev = std::hypot(sun.x, sun.y);
    double invDPerp = std::sqrt(1. + double(ax.z) * double(ax.z)) / gridStep;
    double halfRows = rMax * cosElev * invDPerp;
    double sampleHalf = std::min(halfRows, 1.45);
    double excessRow = std::max(0., halfRows - 1.45);
    double quadSpread = std::hypot(sampleHalf * .28, excessRow);
    static constexpr double U[5]{.8660254, .5, 0., -.5, -.8660254};
    static constexpr double S[5]{.5, .8660254, 1., .8660254, .5};
    static constexpr double W5[5]{1. / 12., 3. / 12., 4. / 12., 3. / 12., 1. / 12.};
    double acc = 0.;
    for (int k = 0; k < 5; ++k) {
        double t = (1. + fRow) + U[k] * sampleHalf;
        double deriv, sMin, sMax;
        double hU = evalPchip(ms, t, deriv, sMin, sMax);
        double tc = std::clamp(t, 0., 3.);
        int seg = std::min(2, int(std::floor(tc)));
        double rU = std::lerp(rs[seg], rs[seg + 1], tc - seg);
        double span = std::abs(deriv) * quadSpread;
        double lo = std::max(sMin, hU - span), hi = std::min(sMax, hU + span);
        double hMid = .5 * (lo + hi), hSub = .5 * (hi - lo);
        double halfChord = std::sqrt(std::max(.015625, rU * S[k] * rU * S[k] + hSub * hSub / 3.));
        acc += W5[k] * std::clamp(.5 + .5 * (z - hMid) / halfChord, 0., 1.);
    }
    return acc;
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    constexpr int w = 1024, h = 760;
    std::vector<uint16_t> z(w * h);
    auto surface = [](int x, int y) {
        // Include submerged terrain. Water receives at zero even where the
        // terrain casting the shadow lies below the water surface.
        return -32 + 320. * std::exp(-std::pow((x - 470.) / 38, 2)) +
               150. * std::exp(-std::pow((y - 195.) / 20, 2));
    };
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            z[j * w + i] = uint16_t(std::lround((128 + surface(i, j)) * 16));
        }
    }
    Image terrain;
    terrain.upload(gpu, {w, h}, VK_FORMAT_R16_UNORM, z.data(), 2 * z.size());
    Shadow shadow;
    shadow.create(gpu, terrain);
    Buffer copy;
    copy.create(gpu, 4 * z.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    int n = 0;
    double maxCentre = 0, maxRadius = 0, maxGround = 0;
    for (double deg : {0., 90., 180., 270., 45., 67., -24., -110., 142.}) {
        auto cmd = gpu.begin();
        V3 sun = orientation(rad(deg), rad(10.)).forward;
        if (!shadow.update(cmd, sun) || shadow.update(cmd, sun)) {
            return 2;
        }
        auto &setup = shadow.sweep;
        auto ax = setup.axis;
        shadow.field.readback(cmd, copy);
        gpu.finish(cmd);
        auto data = static_cast<uint32_t *>(copy.ptr);
        int M = ax.x > 0 ? h : w, N = ax.x > 0 ? w : h;
        for (int r = 0; r < setup.lineCount({w, h}); r += 3) {
            int row = r - int(setup.slopes.z);
            double upper = -4096, lower = -4096;
            for (int i = 0; i < M; i++) {
                int a = int(ax.w) + i * int(ax.y);
                double b = float(row) + float(i) * ax.z;
                int shifted = row + int(std::floor(float(i) * ax.z + .5f));
                if (shifted < 0 || shifted >= N) {
                    continue;
                }
                double px = ax.x > 0 ? b : double(a);
                double py = ax.x > 0 ? double(a) : b;
                double height = sampleHeight(z, w, h, px, py);
                if (i > 0) {
                    int prevShifted = row + int(std::floor(float(i - 1) * ax.z + .5f));
                    if (prevShifted >= 0 && prevShifted < N) {
                        double phx = px - .5 * (ax.x > 0 ? double(ax.z) : double(ax.y));
                        double phy = py - .5 * (ax.x > 0 ? double(ax.y) : double(ax.z));
                        double halfH = sampleHeight(z, w, h, phx, phy);
                        upper = std::max(upper, halfH - .5 * setup.slopes.x);
                        lower = std::max(lower, halfH - .5 * setup.slopes.y);
                    }
                }
                int y = (row + 32 * N) % N;
                int index = ax.x > 0 ? a * w + y : y * w + a;
                uint32_t q = data[index];
                if (!std::isnormal(std::bit_cast<float>(q))) {
                    return 3;
                }
                double mid, radius;
                decodeShadow(q, mid, radius);
                uint32_t mag = ((q >> 22) & 511u) - 2u;
                double d = std::bit_cast<float>((124u << 23) + (mag << 18)) - .125;
                d = q >> 31 ? -d : d;
                double refMid = .5 * (lower + upper);
                double refRadius = std::max(.125, .5 * (lower - upper));
                maxCentre = std::max(maxCentre, std::abs(mid - refMid));
                maxRadius =
                    std::max(maxRadius, std::abs(radius - refRadius) / std::max(1., refRadius));
                double refGround = std::max(0., height) - refMid;
                maxGround = std::max(maxGround,
                                     std::abs(d - refGround) / std::max(1., std::abs(refGround)));
                upper = std::max(height, upper) - setup.slopes.x;
                lower = std::max(height, lower) - setup.slopes.y;
                n++;
            }
        }
    }
    printf("Sweeps · %d triples · peak centre %.4f m, radius %.4f, ground %.4f\n", n, maxCentre,
           maxRadius, maxGround);
    if (!(maxCentre < .25 && maxRadius < .12 && maxGround < .2)) {
        return 1;
    }

    // Regression test: sheer diagonal cliff + narrow crest casting shadows onto
    // flat water. Verify 2D circular sun-disc accuracy and smooth monotonicity
    // across the lateral cliff boundary (no hard staircase / sawtooth edges).
    constexpr int cw = 512, ch = 512;
    std::vector<uint16_t> cliff(cw * ch);
    auto cliffHeight = [](double x, double y) {
        double d1 = (x - 260.) * std::cos(.47) + (y - 240.) * std::sin(.47);
        double d2 = (x - 260.) * (-std::sin(.47)) + (y - 240.) * std::cos(.47);
        double s1 = 1. / (1. + std::exp(-d1 * 1.2));
        double s2 = 1. / (1. + std::exp((d2 - 42.) * 1.2));
        return -12. + 912. * s1 * s2;
    };
    for (int j = 0; j < ch; ++j) {
        for (int i = 0; i < cw; ++i) {
            cliff[j * cw + i] = uint16_t(std::lround((128. + cliffHeight(i, j)) * 16.));
        }
    }
    Image cliffImg;
    cliffImg.upload(gpu, {cw, ch}, VK_FORMAT_R16_UNORM, cliff.data(), 2 * cliff.size());
    Shadow cliffShadow;
    cliffShadow.create(gpu, cliffImg);
    Buffer cliffCopy;
    cliffCopy.create(gpu, 4 * cliff.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    V3 cliffSun = orientation(rad(145.), rad(34.)).forward;
    {
        auto cmd = gpu.begin();
        if (!cliffShadow.update(cmd, cliffSun)) {
            return 4;
        }
        cliffShadow.field.readback(cmd, cliffCopy);
        gpu.finish(cmd);
    }
    const auto *cdata = static_cast<const uint32_t *>(cliffCopy.ptr);
    double elev = std::asin(cliffSun.z), sunH = std::hypot(cliffSun.x, cliffSun.y);
    double rx = cliffSun.x / sunH, ry = cliffSun.y / sunH;
    double errSum = 0.;
    int termCount = 0;
    // Sample transects across the lateral cliff shadow edge at 3 distances from the cliff.
    for (double dist : {35., 75., 115.}) {
        double bx = 260. - rx * dist, by = 240. - ry * dist;
        // Normal to the lateral edge pointing outward from shadow into sunlit water.
        double nx = ry, ny = -rx;
        double prev = -1.;
        int penumbraSteps = 0;
        for (int s = -24; s <= 24; ++s) {
            double cx = bx + nx * (s * .2);
            double cy = by + ny * (s * .2);
            if (cliffHeight(cx, cy) > 0.) {
                continue;
            }
            double est = evalWaterLight(cdata, cw, ch, cliffShadow.sweep, cliffSun, cx, cy, 0.);
            if (!(est >= 0. && est <= 1. && std::isfinite(est))) {
                return 5;
            }
            if (prev >= 0. && est < prev - .002) {
                fprintf(stderr, "Non-monotone lateral cliff edge: %.4f -> %.4f\n", prev, est);
                return 6;
            }
            prev = est;
            if (est > .05 && est < .95) {
                penumbraSteps++;
            }
            int lit = 0;
            constexpr int ndisc = 32;
            for (int k = 0; k < ndisc; ++k) {
                double rk = std::sqrt((k + .5) / ndisc) * .00465;
                double ang = k * 2.39996323;
                double dAz = rk * std::cos(ang) / std::cos(elev);
                double tanEl = std::tan(elev + rk * std::sin(ang));
                double dx = rx * std::cos(dAz) - ry * std::sin(dAz);
                double dy = rx * std::sin(dAz) + ry * std::cos(dAz);
                bool hit = false;
                for (int step = 1; step <= 720; ++step) {
                    double dCells = step * .25;
                    double ux = cx + dx * dCells, uy = cy + dy * dCells;
                    if (ux < 1. || ux >= cw - 2. || uy < 1. || uy >= ch - 2.) {
                        break;
                    }
                    if (sampleHeight(cliff, cw, ch, ux, uy) > dCells * gridStep * tanEl) {
                        hit = true;
                        break;
                    }
                }
                if (!hit) {
                    lit++;
                }
            }
            double gt = double(lit) / ndisc;
            if ((gt > .01 && gt < .99) || (est > .01 && est < .99)) {
                errSum += std::abs(est - gt);
                termCount++;
            }
        }
        // Lateral penumbra must be resolved cleanly (growing with distance, not a 0-width hard step).
        if (dist >= 70. && penumbraSteps < 2) {
            fprintf(stderr, "Missing lateral solar-disc penumbra at dist=%.0f cells (%d steps)\n",
                    dist, penumbraSteps);
            return 7;
        }
    }
    double cliffMae = termCount ? errSum / termCount : 1.;
    printf("Diagonal cliff on water · %d terminator probes · 2D-disc MAE %.4f\n", termCount,
           cliffMae);
    return termCount > 10 && cliffMae < .06 ? 0 : 8;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
