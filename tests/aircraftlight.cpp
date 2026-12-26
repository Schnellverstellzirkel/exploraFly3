#include "aircraftlight_check.hpp"
#include "hinges.hpp"

namespace {
Model plate(int kind) {
    Model m;
    auto add = [&](V3 p) {
        m.indices.push_back(uint32_t(m.vertices.size()));
        m.vertices.push_back({pack(p, body), pack(zenith, 1.), {}});
    };
    add({-.00005, -.00005, 0});
    add({.00005, -.00005, 0});
    add({0, .0001, 0});
    if (kind == 1 || kind == 2) {
        double x = kind == 1 ? -32 : 0;
        add({x, -32, 1});
        add({32., 32., 1});
        add({x, 32, 1});
        add({x, -32, 1});
        add({32., -32., 1});
        add({32, 32, 1});
    } else if (kind == 3) {
        for (int i = 0; i < 64; i++) {
            double a = pi * i / 32, b = pi * (i + 1) / 32;
            add({0, 0, 1});
            add({std::cos(a), std::sin(a), 1});
            add({std::cos(b), std::sin(b), 1});
        }
    }
    m.inside = uint32_t(m.indices.size());
    return m;
}

bool checkAngles(const Gpu &gpu) {
    // A broad horizontal blocker hides the upper hemisphere. Rotate a
    // small upward test patch through each actual control angle and
    // compare it to the analytic lower-hemisphere irradiance.
    bool ok=true;
    for (int id=15;id<=18;id++) {
        Model m=plate(1);
        const auto &h=id<17?brakeUpper:brakeLower;
        double side=id%2?-1.:1.;
        double theta=rad(id<17?brakeUpperDegrees:brakeLowerDegrees);
        V3 axis=unit({1.,side*h.sweep,side*h.rise});
        V3 pin{side*h.start,h.y,h.z};
        for (size_t i=0;i<3;i++) {
            m.vertices[i].point=pack(m.vertices[i].point.xyz()+pin,body);
            m.vertices[i].param.z=float(id);
        }
        for (size_t i=3;i<m.vertices.size();i++) {
            auto &p=m.vertices[i].point;
            p.x*=16.f;
            p.y*=16.f;
        }
        evaluate(gpu,m,512,2.f/3,2,false);
        auto &v=m.vertices.front();
        auto lower=[&](double angle){
            double nz=std::cos(angle)+(1.-std::cos(angle))*axis.z*axis.z;
            return (1.-nz)*.5;
        };
        auto closed=unpackLight(v.normal.w);
        double middle=unpackMidpoint(v.param.z);
        auto open=unpackBrake(v.param.z);
        printf("part %d · closed %.4f, middle %.4f / %.4f, open %.4f / %.4f\n",id,
               closed.w,middle,lower(theta*.5),open.w,lower(theta));
        ok &= closed.w<.01 && std::abs(middle-lower(theta*.5))<.045 &&
            std::abs(open.w-lower(theta))<.025 && int(v.param.z)==id;
    }
    return ok;
}
} // namespace

int main(int argc, char **argv) try {
    Gpu gpu;
    gpu.open();
    bool ok = true;
    for (int k = 0; k < 4; k++) {
        auto mesh = plate(k);
        evaluate(gpu, mesh, 512, 2.f / 3, 2, false);
        F4 s = unpackLight(mesh.vertices[0].normal.w);
        double expected = k < 2 ? 1 - k : .5;
        V3 moment = k == 2   ? east * (-2. / (3. * pi))
                    : k == 3 ? zenith * (1. / 3. * (1 / std::sqrt(2.) - 1.))
                             : V3{};
        printf("case %d · A %.4f / %.4f · D [%.4f, %.4f, %.4f] error %.5f\n", k, s.w, expected, s.x,
               s.y, s.z, fly::length(moment - s.xyz()));
        ok &= std::abs(s.w - expected) < .01 && fly::length(moment - s.xyz()) < .01;
    }
    ok &= checkAngles(gpu);
    if (argc > 1) {
        int n = std::atoi(argv[1]);
        auto mesh = build();
        std::vector<double> cpu, gpuTime;
        std::vector<Vertex> input = mesh.vertices;
        for (int i = 0; i < n; ++i) {
            mesh.vertices = input;
            Report r = evaluate(gpu, mesh, argc > 2 ? std::atoi(argv[2]) : 32,
                                argc > 3 ? std::atof(argv[3]) : 2.f / 3,
                                argc > 4 ? std::atof(argv[4]) : 2, i == 0);
            cpu.push_back(r.setup);
            gpuTime.push_back(r.rays);
        }
        if (n > 0) {
            auto print = [](const char *name, std::vector<double> &x) {
                std::sort(x.begin(), x.end());
                printf("%s startup ms p50 %.4f p95 %.4f max %.4f\n", name, x[(x.size() - 1) / 2],
                       x[(x.size() - 1) * 95 / 100], x.back());
            };
            print("CPU", cpu);
            print("GPU", gpuTime);
        }
    }
    return ok ? 0 : 1;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
