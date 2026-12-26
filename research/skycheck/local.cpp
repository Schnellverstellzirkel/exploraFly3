#include "path.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace skycheck;
namespace {
constexpr int directions=128,bins=256,points=8,paths=3;
constexpr double solidAngle = 4*pi/(directions*bins);
struct Hit {
    float distance,r,g,b,visibility;
    V3 radiance() const { return {r,g,b}; }
};
static_assert(sizeof(Hit)==20);

struct Site {
    std::string name;
    int index;
    double distance,altitude,height;
    V3 eye,sun,glint;
};

Site site(std::string line) {
    std::replace(line.begin(),line.end(),',',' ');
    std::istringstream input(line);
    Site out{};
    double x,y,nu,mu;
    input>>out.name>>out.index>>x>>y>>out.distance>>out.altitude
         >>out.eye.x>>out.eye.y>>out.eye.z>>out.sun.x>>out.sun.y>>out.sun.z
         >>nu>>out.height>>mu>>out.glint.x>>out.glint.y>>out.glint.z;
    if(!input || std::abs(nu-dot(out.eye,out.sun))>.001)throw std::runtime_error("Bad site geometry");
    out.eye=unit(out.eye);
    out.sun=unit(out.sun);
    return out;
}

V3 finitePath(V3 p,V3 dir,double distance) {
    constexpr double u[]{.0694318442029737,.330009478207572,.669990521792428,.930568155797026};
    constexpr double w[]{.173927422568727,.326072577431273,.326072577431273,.173927422568727};
    V3 tau{};
    for(int i=0;i<4;i++) {
        double h=std::max(0.,length(p+dir*(u[i]*distance))-radius);
        tau+=clear.at(h).extinction*w[i];
    }
    return expMinus(tau*distance);
}

struct Accumulator {
    V3 surface{},skyDirect{},skyLater{},air{},glint{};
    double occupied{};
    V3 total() const { return surface+skyDirect+skyLater+air+glint; }
};

void print(const char *label,V3 v) {
    v=hadamard(tint,v)*1000.;
    std::printf("  %-12s  %8.5f %8.5f %8.5f\n",label,v.x,v.y,v.z);
}

Accumulator sample(const std::array<Site,points> &s,const Hit *map,
                   const SolarMap<512> &beam,double albedo,Samples &random) {
    Profile p=clear;
    p.ground=albedo;
    Transport solvers[]{{p,beam,0},{p,beam,1},{p,beam,2}};
    Accumulator out{};
    V3 through=white;
    for(int i=0;i<points;i++){
        auto &c=s[i];
        double dt=c.distance/points;
        V3 position=fly::zenith*(radius+c.altitude)+c.eye*((i+.5)*dt);
        if(std::abs(length(position)-radius-c.height)>.0005 || c.index!=i)
            throw std::runtime_error("Bad sample placement");
        auto m=p.at(c.height);
        auto tr=expMinus(m.extinction*dt);
        auto base=hadamard(through,divide(white-tr,m.extinction));
        V3 left=unit(V3{c.sun.x,c.sun.y,0.});
        V3 side=cross(fly::zenith,left);
        V3 mirror{c.sun.x,c.sun.y,-c.sun.z};
        auto glint=phase(dot(c.eye,mirror),p.g).apply(m);
        out.glint+=hadamard(base,hadamard(glint,c.glint));
        for(int a=0;a<directions;++a) {
            double phi=2*pi*a/directions;
            V3 lateral=std::cos(phi)*left+std::sin(phi)*side;
            for(int j=0;j<bins;++j){
                auto &hit=map[(i*directions+a)*bins+j];
                double mu=2.*(j+.5)/bins-1.;
                V3 d=lateral*horizontal(mu)+mu*fly::zenith;
                auto scale=hadamard(base,phase(dot(c.eye,d),p.g).apply(m))*solidAngle;
                if(hit.distance>=0) {
                    out.occupied+=1./(points*directions*bins);
                    auto transfer=finitePath(position,d,hit.distance);
                    out.surface+=hadamard(scale,hadamard(transfer,hit.radiance()));
                }
                V3 first{},later{};
                for(int k=0;k<3;++k){
                    auto r=solvers[k].walk(random,position,d,c.sun,hit.distance);
                    (k==0?first.x:k==1?first.y:first.z)=r.first;
                    (k==0?later.x:k==1?later.y:later.z)=r.later;
                }
                if(hit.distance>=0)out.air+=hadamard(scale,first+later);
                else {
                    out.skyDirect+=hadamard(scale,first);
                    out.skyLater+=hadamard(scale,later);
                }
            }
        }
        through=hadamard(through,tr);
    }
    return out;
}
} // namespace

int main(int argc,char **argv)try{
    if(argc<2)throw std::runtime_error("skylocal PREFIX [replicates] [distant albedo]");
    std::string base=argv[1];
    int repeats=argc>2 ? std::atoi(argv[2]):4;
    double albedo=argc>3 ? std::atof(argv[3]):.18;
    if(repeats<2 || repeats>64 || albedo<0 || albedo>1)
        throw std::runtime_error("Bad replication count or albedo");
    std::ifstream csv(base+".csv");
    std::ifstream binary(base+".f32",std::ios::binary);
    std::string line;
    std::getline(csv,line);
    std::vector<Hit> map(points*directions*bins);
    auto sun=std::make_unique<SolarMap<512>>();
    solar(*sun,clear);
    Samples rng{4151};
    std::printf("Olden from © Kartverket CC BY 4.0 · %d × %d × %d × %d samples/band/path · "
                "background albedo %.3f\n",repeats,points,directions,bins,albedo);
    for(int path=0;path<paths;path++){
        std::array<Site,points> sites;
        for(auto &s:sites) {
            if(!std::getline(csv,line))throw std::runtime_error("Missing site");
            s=site(line);
        }
        if(!binary.read(reinterpret_cast<char*>(map.data()),map.size()*sizeof(Hit)))
            throw std::runtime_error("Missing angular bins");
        Moment stats[3];
        Accumulator mean{};
        for(int i=0;i<repeats;++i) {
            auto result=sample(sites,map.data(),*sun,albedo,rng);
            for(int k=0;k<3;k++)stats[k].add(band(result.total(),k));
            mean.skyDirect+=result.skyDirect/repeats;
            mean.skyLater+=result.skyLater/repeats;
            mean.surface+=result.surface/repeats;
            mean.air+=result.air/repeats;
            mean.glint+=result.glint/repeats;
            mean.occupied=result.occupied;
        }
        std::printf("%s angular terrain %.2f %%\n",sites[0].name.c_str(),100*mean.occupied);
        print("surface",mean.surface);
        print("lower air",mean.air);
        print("upper first",mean.skyDirect);
        print("upper later",mean.skyLater);
        print("water glint",mean.glint);
        print("secondary",mean.total());
        print("std error",{stats[0].error(),stats[1].error(),stats[2].error()});
    }
}catch(const std::exception &e) {
    std::fprintf(stderr,"%s\n",e.what());return 2;
}
