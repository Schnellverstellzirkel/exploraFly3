// Sweep wavelengths in independent triples, maintaining the same angular
// and spatial transport as the RGB approximation. All tables are local.
#include "integrate.hpp"
#include "irradiance.hpp"
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace skycheck;
int main()try{
    int n;
    Profile p=clear;
    if(std::scanf("%d%lf%lf%lf",&n,&p.scale,&p.ssa,&p.g)!=4 || n<3 || n%3)
        throw std::runtime_error("Expected number of wavelengths, scale, SSA, g");
    double height[5],elevation[7],look[8],azimuth[7];
    auto axis=[](auto &v){
        for(double &x:v)
            if(std::scanf("%lf",&x)!=1)throw std::runtime_error("Missing sky axis");
    };
    axis(height);
    axis(elevation);
    axis(look);
    axis(azimuth);
    std::vector<V3> output;
    for(int band=0;band<n;band+=3){
        auto read=[](V3 &value){
            if(std::scanf("%lf%lf%lf",&value.x,&value.y,&value.z)!=3)
                throw std::runtime_error("Missing atmospheric coefficient");
        };
        read(p.molecular);
        read(p.aerosolLoss);
        read(p.absorption);
        Sun sun;
        Scatter source;
        setup(sun,source,p);
        Irradiance flux;
        flux.build<8,10>(sun,source,p);
        output.clear();
        for(double h:height){
            for(double angle:elevation){
                double mu=std::sin(fly::rad(angle));
                output.push_back(sun.atHeight(h,mu));
                output.push_back(flux.atHeight(h,mu));
                output.push_back(source.atHeight(h,mu));
                for(double e:look){
                    for(double a:azimuth){
                        Ray d{h,std::sin(fly::rad(e)),mu,std::cos(fly::rad(a))};
                        auto sky=integrate(p,sun,Approx{source},d,128,Spacing::quadratic);
                        output.push_back(sky.total());
                    }
                }
            }
        }
        static_assert(sizeof(V3)==sizeof(double[3]));
        if(std::fwrite(output.data(),sizeof(V3),output.size(),stdout)!=output.size())
            throw std::runtime_error("Writing spectral rows failed");
    }
}catch(const std::exception &e){
    std::fprintf(stderr,"%s\n",e.what());return 2;
}
