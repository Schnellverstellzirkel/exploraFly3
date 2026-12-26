#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace regional {
// A periodic, conservative impact-reptation model. Height and horizontal
// distance are both in 1 cm cells. Wind advances along the surface +X axis.
struct Ripples {
    static constexpr int side=512, count=side*side;
    std::vector<float> z=std::vector<float>(count);
    static constexpr int cell(int i,int j){
        return ((j+side)%side)*side+(i+side)%side;
    }
    static float noise(uint32_t id){
        uint32_t v=id*0x9e3779b9u;
        v^=v>>16;
        v*=0x85ebca6bu;
        v^=v>>13;
        v*=0xc2b2ae35u;
        v^=v>>16;
        return float(v>>8)*(1.f/16777216.f)-.5f;
    }
    double sum() const {
        double s=0.;
        for(auto v:z)s+=v;
        return s;
    }
    void evolve(int steps=445) {
        std::vector<float> moved(count),next(count);
        for(int p=0;p<count;++p)z[p]=.02f*noise(p);
        double initial=sum();
        constexpr float incoming=.17632698f;
        constexpr float spread=.065f,along=.05f,transport=.08f;
        for(int step=0;step<steps;++step){
            for(int j=0;j<side;++j){
                // First sweep resolves the upstream horizon across the wrap.
                float horizon=z[cell(0,j)];
                for(int i=1;i<side;++i)
                    horizon=std::max(z[cell(i,j)],horizon-incoming);
                for(int i=0;i<side;++i) {
                    int p=cell(i,j);
                    horizon-=incoming;
                    moved[p]=transport*std::max(0.f,z[p]-horizon);
                    horizon=std::max(z[p],horizon);
                }
            }
            for(int j=0;j<side;++j) {
                for(int i=0;i<side;++i){
                    int p=cell(i,j);
                    // Reptation has a three-cell mean and finite dispersion.
                    float returned=.25f*(moved[cell(i-2,j)]+2.f*moved[cell(i-3,j)]+moved[cell(i-4,j)]);
                    float cross=z[cell(i,j-1)]+z[cell(i,j+1)]-2.f*z[p];
                    float stream=z[cell(i-1,j)]+z[cell(i+1,j)]-2.f*z[p];
                    next[p]=z[p]+(returned-moved[p])+along*stream+spread*cross;
                }
            }
            z.swap(next);
        }
        double drift=(sum()-initial)/count,mean=sum()/count;
        double variance=0.,slope=0.,steep=0.;
        int ridges=0;
        for(int j=0;j<side;++j) {
            for(int i=0;i<side;++i){
                auto a=z[cell(i-1,j)],b=z[cell(i,j)],c=z[cell(i+1,j)];
                double q=.5*(c-a);
                variance+=(b-mean)*(b-mean);
                slope+=q*q;
                steep=std::max(steep,std::abs(q));
                if(a<b && b>=c)++ridges;
            }
        }
        double wavelength=double(count)/ridges;
        std::printf("Ripples · mean spacing %.3f cm · RMS %.3f cm · RMS slope %.4f · peak slope %.4f · volume drift %.4g cm\n",
            wavelength,std::sqrt(variance/count),std::sqrt(slope/count),steep,drift);
        if(!(std::abs(drift)<1.e-5 && wavelength>10. && wavelength<20. && steep<.66))throw std::runtime_error("Ripple solver outside physical tolerances");
    }
};
}
