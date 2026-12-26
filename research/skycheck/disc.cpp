#include "skycheck.hpp"
#include "integrate.hpp"
#include <cstdio>
#include <vector>
#include <stdexcept>
using namespace fly;
using namespace skycheck;

namespace {
constexpr double a = solarRadius;
double smooth(double chord,double w) {
    double y = std::clamp(.5 + .5*(a-chord)/w, 0.,1.);
    return y*y*(3-2*y);
}
double area(double w) {
    if (w<=a) return pi*(a*a+.2*w*w);
    double q=a+w, q2=q*q;
    return pi*(q2*q2*(4*w-a)/(40*w*w*w));
}

// Circle intersection using an edge integral. Orthographic projection on
// the sun's tangent plane has the cos(theta) Jacobian of irradiance.
double wedge(V3 p,V3 q,V3 axis) {
    return dot(axis,cross(p,q));
}
double sector(V3 p,V3 q,V3 axis) {
    return std::atan2(wedge(p,q,axis),dot(p,q));
}
double clip(V3 p,V3 q,V3 axis) {
    V3 d=q-p;
    double aa=dot(d,d),bb=dot(p,d),cc=dot(p,p)-1;
    double det=bb*bb-aa*cc;
    if(det<=0) return sector(p,q,axis);
    double z=std::sqrt(det);
    double start=std::max(0.,(-bb-z)/aa), end=std::min(1.,(-bb+z)/aa);
    if(start>=end)return sector(p,q,axis);
    double sum=(end-start)*wedge(p,q,axis);
    if(start>0)sum+=sector(p,p+d*start,axis);
    if(end<1)sum+=sector(p+d*end,q,axis);
    return sum;
}

double exact(V3 d,V3 sun,double width) {
    double chord=length(d-sun), w=width*d.y;
    double r=std::sin(a);
    if(chord>r+2*w)return 0.;
    if(chord<r-2*w)return 1./(pi*r*r);
    auto corner=[&](double x,double y){
        V3 v=unit(d+V3{x*w,0,y*w});
        return (v-sun*dot(v,sun))/r;
    };
    V3 t[]{corner(-1,-1),corner(1,-1),corner(1,1),corner(-1,1)};
    double full=0, part=0;
    for(int j=0;j<4;j++) {
        full+=wedge(t[j],t[(j+1)%4],sun);
        part+=clip(t[j],t[(j+1)%4],sun);
    }
    return std::clamp(part/full,0.,1.)/(pi*r*r);
}

struct Sum {
    double bias=0, square=0, peak=0;
    int count=0;
    void add(double energy) {
        double error=100.*(energy-1.);
        bias+=error;
        square+=error*error;
        peak=std::max(peak,std::abs(error));
        ++count;
    }
    void report() const {
        std::printf("  %+8.4f %8.4f %8.4f",bias/count,std::sqrt(square/count),peak);
    }
};

void project(int height, double fov) {
    Sum measure[4]{};
    double w=std::tan(rad(fov)*.5)/height;
    int span=std::ceil(1.75*a/w)+5;
    for (double lateral : {0.,.5,.9}) {
        for (int j=0;j<9;++j) for(int i=0;i<9;++i) {
            V3 center{lateral,1.,lateral*.4};
            auto sun=unit(center + V3{(i-4.)*2*w/9,0,(j-4.)*2*w/9});
            double sum[4]{};
            for(int y=-span;y<=span;y++)for(int x=-span;x<=span;x++){
                auto d=unit(center + V3{2*x*w,0,2*y*w});
                double r=length(sun-d);
                if(r>a+2.01*w)continue;
                double omega=4*w*w*d.y*d.y*d.y;
                double weight=omega*dot(d,sun);
                double effective=w*d.y*std::sqrt(d.y);
                sum[0]+=weight*smooth(r,w)/(pi*a*a);
                sum[1]+=weight*smooth(r,w)/area(w);
                sum[2]+=weight*smooth(r,effective)/area(effective);
                sum[3]+=weight*exact(d,sun,w);
            }
            for (int k=0;k<4;k++) measure[k].add(sum[k]);
        }
    }
    std::printf("%4d %2.0f",height,fov);
    for(const auto &m:measure)m.report();
    puts("");
}
void beam(const Profile &p) {
    Sun sun;
    solar(sun,p);
    double worst=0, prior=0, fractionErr=0;
    for (double h : {.00001,.03,1.,5.,12.,32.}) {
        double dip=std::asin(horizon(h));
        for (int k=-24;k<=100;k++) {
            double mu=std::sin(dip+a*k/20);
            auto est=finiteSun(sun,h,mu);
            V3 ref{};
            double visible=0;
            // Directly integrate the projected solar disc at equal area.
            constexpr int N=96, M=192;
            for (int r=0;r<N;r++){
                double sine=std::sin(a)*std::sqrt((r+.5)/N);
                double cosine=horizontal(sine);
                for(int j=0;j<M;j++){
                    double z=cosine*mu+sine*horizontal(mu)*std::cos(pi*(j+.5)/M);
                    ref+=sun.atHeight(h,z)/(N*M);
                    visible+=z>=horizon(h)?1./(N*M):0.;
                }
            }
            worst=std::max(worst,length(ref-est.normal));
            prior=std::max(prior,length(ref-sun.atHeight(h,mu)));
            fractionErr=std::max(fractionErr,std::abs(visible-est.visible));
        }
    }
    std::printf("τ550 %.6f finite-source max |ΔRGB| old %.8f corrected %.8f visibility %.7f\n",
                p.aerosolLoss.y*p.scale,prior,worst,fractionErr);
    if(worst>.0015||fractionErr>.003)throw std::runtime_error("Solar integration failure");
}
} // namespace

int main()try{
    std::puts("Height FOV    signed bias %, RMS %, peak % over 243 offsets");
    std::puts("             legacy                    normalized                projected                 "
              "geometric");
    for(double fov:{60.,95.}) for(int height:{180,360,540,720,1080,1440,2160}) project(height,fov);
    double exactErr=0;
    for(int i=1;i<=128;i++) {
        double w=a*.03125*i;
        double integral=0;
        for(int j=0;j<4096;j++){
            double r=(a+w)*(j+.5)/4096;
            integral+=2*pi*r*smooth(r,w)*(a+w)/4096;
        }
        exactErr=std::max(exactErr,std::abs(integral/area(w)-1));
    }
    std::printf("Continuous radial area max relative error %.9f\n",exactErr);
    if(exactErr>1.e-6)return 1;
    beam(clear);
    beam(coastal);
}catch(const std::exception &e){
    std::fprintf(stderr,"%s\n",e.what());return 2;
}
