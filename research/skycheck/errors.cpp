#include "integrate.hpp"
#include "trial.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace skycheck;
namespace {
std::vector<Trial> read(const char *file) {
    FILE *f=std::fopen(file,"rb");
    if(!f)throw std::runtime_error("Cannot open trial");
    std::vector<Trial> t;
    Trial s;
    while(std::fread(&s,sizeof(s),1,f))t.push_back(s);
    bool ok=std::feof(f);
    std::fclose(f);
    if(!ok||t.empty())throw std::runtime_error("Corrupt trial");
    return t;
}

struct Error {
    std::vector<double> e;
    double sum=0,squares=0,ref=0,peak=0,avgStops=0;
    Trial worst{};
    void add(const Trial &s,V3 value,V3 expected) {
        double absolute=length(value-expected);
        double relative=absolute/std::max(length(expected),1.e-4);
        e.push_back(100*relative);
        ref+=norm2(expected);
        squares+=absolute*absolute;
        sum+=relative;
        avgStops+=stop(luma(value),luma(expected));
        if(relative>peak) {
            peak=relative;
            worst=s;
        }
    }
    void report(const char *name) {
        if(e.empty())return;
        std::sort(e.begin(),e.end());
        auto q=[&](double f){return e[size_t((e.size()-1)*f)];};
        std::printf("%-13s %5zu  %6.3f  %6.3f  %6.3f  %6.3f  %6.3f  %7.3f   %+7.4f"
                    "  (%5.2f, %4.1f, %7.3f, %5.1f)\n",name,e.size(),100*std::sqrt(squares/ref),
                    100*sum/e.size(),q(.50),q(.95),q(.99),q(1),avgStops/e.size(),
                    worst.height,fly::deg(std::asin(worst.sun.z)),worst.elevation,worst.azimuth);
    }
};
struct Pair { V3 eye{}, lake{}; };
struct ReferenceSun {
    Sun sun;
    bool finite;
    V3 atHeight(double h,double mu)const {
        if(!finite)return sun.atHeight(h,mu);
        double width=.00465*horizontal(mu),limit=horizon(h);
        if(mu+width<=limit)return {};
        if(mu-width>=limit){
            // Four-node Gauss–Chebyshev of the second kind. The normalized
            // projected disc has density 2*sqrt(1-z²)/pi in elevation z.
            auto pair=[&](double x){
                return sun.atHeight(h,mu+width*x)+sun.atHeight(h,mu-width*x);
            };
            return pair(.80901699437494745)*.1381966011250105+
                   pair(.30901699437494745)*.3618033988749895;
        }
        // Integrate a cap in theta, using sin(theta) for normalized height.
        // Eight midpoint cells with exact projected area per cell.
        double start=std::asin((limit-mu)/width);
        double step=(.5*pi-start)/8.;
        double prev=start+.5*std::sin(2*start);
        V3 result{};
        for(int i=1;i<=8;++i){
            double t=start+i*step;
            double end=t+.5*std::sin(2*t);
            result+=sun.atHeight(h,mu+width*std::sin(t-.5*step))*((end-prev)/pi);
            prev=end;
        }
        return result;
    }
};
std::vector<Pair> oracle(const std::vector<Trial> &trials,bool flux,bool finite,int steps) {
    ReferenceSun beam{{},finite};
    Scatter source,ground{};
    beam.sun.build();
    source.build(beam.sun);
    if(flux){
        LightGrid grid;
        for(int x=0;x<grid.width;++x){
            auto e=diffuse(clear,beam,Approx{source},0.,grid.up[x],48,64,80);
            ground.at(x,0)=pack(e,1.);
        }
    }
    Approx model{source,ocean,flux?&ground:nullptr};
    std::vector<Pair> ref;
    for (auto &s:trials) {
        auto get=[&](double h) {
            Ray d{h,s.ray.z,s.sun.z,std::cos(fly::rad(s.azimuth))};
            auto value=integrate(clear,beam,model,d,steps).total();
            return hadamard(tint,value);
        };
        bool reflected=s.elevation>.1 && s.height<=12.;
        ref.push_back({get(s.height),reflected?get(s.receiver):V3{}});
    }
    return ref;
}
struct Summary {
    Error day,night,ground,edge,orbital,water,olden;
    void print(const char *name){
        std::printf("%s\n",name);
        day.report("day sky");
        night.report("low sun sky");
        ground.report("ground");
        edge.report("limb");
        orbital.report("above 12 km");
        water.report("water");
        olden.report("water Olden");
    }
};
void compare(const std::vector<Trial> &samples,const std::vector<Pair> &ref,Summary &base,Summary &test) {
    if(ref.size()!=samples.size())throw std::runtime_error("Inconsistent records");
    for(size_t i=0;i<ref.size();++i) {
        auto &s=samples[i];
        double d=s.elevation-fly::deg(std::asin(horizon(s.height)));
        auto add=[&](Summary &stats, V3 color, V3 reflection){
            auto &target = s.height>12 ? stats.orbital : std::abs(d)<.02 ? stats.edge :
                           d<0 ? stats.ground : s.sun.z<.05 ? stats.night : stats.day;
            target.add(s,color,ref[i].eye);
            if(norm2(ref[i].lake)>0){
                stats.water.add(s,reflection,ref[i].lake);
                if(std::abs(s.height-.9857964)<.001 && std::abs(s.sun.z-.777146)<.001 &&
                   s.elevation>=8 && s.elevation<=30 && s.azimuth<=15)
                    stats.olden.add(s,reflection,ref[i].lake);
            }
        };
        add(base,s.result.camera.xyz(),s.result.camera.xyz());
        add(test,s.result.other.xyz(),s.result.water.xyz());
    }
}
} // namespace
int main(int argc,char **argv)try{
    int start=1,steps=1024;
    bool flux=false,finite=false;
    while(start<argc && argv[start][0]=='-'){
        std::string_view flag=argv[start++];
        if(flag=="--flux")flux=true;
        else if(flag=="--finite")finite=true;
        else if(flag=="--steps" && start<argc)steps=std::atoi(argv[start++]);
        else throw std::runtime_error("Unknown flag");
    }
    if(argc<=start||steps<8||steps>65536)
        throw std::runtime_error("skyerrors [--flux] [--finite] [--steps N] file.bin [...]");
    std::printf("Reference with %s surface, %s solar source and %d path steps\n",
                flux?"E/pi":"J",finite?"finite":"point",steps);
    auto first=read(argv[start]);
    auto ref=oracle(first,flux,finite,steps);
    std::puts("              count   NRMSE    mean    p50      p95     p99      peak   mean EV  "
              "worst (h, sun, elev, az), errors in %");
    for(int i=start;i<argc;++i){
        auto v=i==start ? first : read(argv[i]);
        Summary base{},test{};
        compare(v,ref,base,test);
        if(i==start)base.print("legacy");
        test.print(argv[i]);
    }
}catch(const std::exception &e){
    std::fprintf(stderr,"%s\n",e.what());return 2;
}
