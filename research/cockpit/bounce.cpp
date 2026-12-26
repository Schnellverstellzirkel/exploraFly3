// Independent first-bounce estimate under an upper-hemisphere sky and
// Lambertian materials. Reuse the CPU triangle hierarchy from the
// aircraftlight oracle, adding a closest-surface traversal.
#include "trace.hpp"

namespace {
double albedo(const Vertex &v) {
    // Neutral diffuse energy proxy from the finish table. Metals have
    // low diffuse albedo. Paint, pilot fabric and printed legends differ.
    int mat = int(v.point.w), code = int(v.param.w);
    if (mat == dial) {
        return .055;
    }
    if (mat == placard) {
        return .138;
    }
    if (mat == screws || mat == steel) {
        return .012;
    }
    if (mat == clothing) {
        return .117;
    }
    if (mat == helmet) {
        return .45;
    }
    if (mat == dark) {
        return .009;
    }
    if (mat == visor) {
        return .017;
    }
    if (mat < panel) {
        return .131;
    }
    if (code == 1) {
        return .010;
    }
    if (code == 2) {
        return .107;
    }
    if (code == 3) {
        return .466;
    }
    if (code == 4) {
        return .641;
    }
    if (code == 5 || code == 7 || code == 12 || code == 32 || code == 36) {
        return .103;
    }
    if (code == 13) {
        return .312;
    }
    if (code == 15 && mat == leather) {
        return .092;
    }
    if (mat == instrument || mat == rocker || mat == leather) {
        return .017;
    }
    return .024;
}

V3 sample(V3 n, double x, double t) {
    V3 tangent = unit(cross(n, std::abs(n.z) < .87 ? zenith : north));
    return n * std::sqrt(1. - x) +
           (tangent * std::cos(t) + cross(n, tangent) * std::sin(t)) * std::sqrt(x);
}
} // namespace

int main(int argc, char **argv) {
    int count = argc > 1 ? std::atoi(argv[1]) : 640, rays = argc > 2 ? std::atoi(argv[2]) : 384;
    Model m = build();
    Trace a(m);
    std::mt19937_64 rnd(0x7201fba9);
    auto random = [&]() { return double(rnd() >> 11) * 0x1p-53; };
    puts("sample,material,x,y,z,nz,visible,sky,secondSky,secondGround,hitAlbedo");
    for (int i = 0; i < count;) {
        V3 d = orientation(rad(168. * random() - 84.), rad(-75. * random() - 7.)).forward;
        FirstHit h = a.first(eye, d, true);
        if (h.index < 0) {
            continue;
        }
        auto &tri = a.tree.faces[h.index];
        if (tri.first < m.pilot) {
            continue;
        }
        V3 n = unit(tri.n);
        if (dot(n, d) > 0.) {
            continue;
        }
        V3 p = eye + d * h.distance + n * .000007;
        double open = 0, sky = 0, sky2 = 0, ground2 = 0, rho = 0;
        double start = 2 * pi * random();
        for (int k = 0; k < rays; ++k) {
            V3 wi = sample(n, (k + .5) / rays, start + 2.39996323 * k);
            FirstHit j = a.first(p, wi);
            if (j.index < 0) {
                ++open;
                sky += wi.z > 0.;
                continue;
            }
            auto &other = a.tree.faces[j.index];
            V3 nextN = unit(other.n);
            if (dot(nextN, wi) > 0.) {
                nextN = -nextN;
            }
            V3 q = p + wi * j.distance + nextN * .000007;
            double weight = albedo(a.vertex(other));
            rho += weight;
            V3 toward = sample(nextN, random(), 2 * pi * random());
            if (!a.tree.hit({q, toward, {1. / toward.x, 1. / toward.y, 1. / toward.z}})) {
                if (toward.z > 0.) {
                    sky2 += weight;
                } else {
                    ground2 += weight;
                }
            }
        }
        printf("%d,%d,%.5f,%.5f,%.5f,%.5f,%.7f,%.7f,%.7f,%.7f,%.7f\n", i,
               int(a.vertex(tri).point.w), p.x, p.y, p.z, n.z, open / rays, sky / rays, sky2 / rays,
               ground2 / rays, rho / std::max(1., rays - open));
        ++i;
    }
}
