#pragma once
#include "transmit.hpp"
namespace {
struct Receiver {
    V3 p,normal,facet;
    double visible{},through{};
};
struct SheetMap {
    V3 L,x,y;
    static constexpr V3 origin{0.,-.12,1.3};
    static constexpr double extent=3.2;
    int side;
    std::vector<Passage> data;
    explicit SheetMap(V3 sun,int dim,const Canopy &canopy):L(sun),x(unit(cross(zenith,L),east)),y(cross(x,L)),side(dim) {
        for(int j=0;j<side;++j)for(int i=0;i<side;++i) {
            V3 p=origin+extent*(L*.5+x*((i+.5)/side-.5)+y*((j+.5)/side-.5));
            data.push_back(canopy.trace(p,-L));
        }
    }
    double shade(V3 p,bool both)const{
        V3 r=p-origin;
        double u=side*(.5+dot(r,x)/extent)-.5,v=side*(.5+dot(r,y)/extent)-.5,d=.5*extent-dot(r,L);
        if(u<0.||v<0.||u>=side-1.||v>=side-1.)return 1.;
        int i=int(u),j=int(v);
        auto layer=[&](bool reverse){
            double opacity=0.,depth=0.;
            for(int a:{0,1})for(int b:{0,1}) {
                auto &record=data[(j+b)*side+i+a];
                if(record.front>extent||(reverse&&record.front==record.back))continue;
                double w=(a?u-i:1.-(u-i))*(b?v-j:1.-(v-j));
                double through=reverse?record.furthest:record.nearest;
                double z=reverse?record.back:record.front;
                opacity+=(1.-through)*w;
                depth+=(1.-through)*z*w;
            }
            return opacity*d>depth?1.-opacity:1.;
        };
        return layer(false)*(both?layer(true):1.);
    }
};
std::vector<Receiver> receivers(const Model &m,const CpuTree &bvh,const Canopy &canopy,int count,int rays) {
    std::mt19937 gen(458784278);
    auto rand=[&](){return (double(gen())+.5)/4294967296.;};
    std::vector<Receiver> probes;
    std::vector<V3> directions;
    for(int k=0;k<2*rays;k++) {
        double z=(k+.5)/rays-1.,radius=std::sqrt(1.-z*z),angle=1.223 + k*pi*(3.-std::sqrt(5.));
        directions.push_back({radius*std::cos(angle),radius*std::sin(angle),z});
    }
    while(int(probes.size())<count) {
        auto &t=bvh.faces[size_t(rand()*bvh.faces.size())];
        if(std::abs(t.centre.x)>.55||std::abs(t.centre.y)>1.55||t.centre.z<.1)continue;
        Receiver r{};
        auto normal=[&](int i){return m.vertices[m.indices[t.first+i]].normal.xyz();};
        double x=std::sqrt(rand()),y=rand();
        r.facet=unit(t.n);
        r.p=(1.-x)*t.a+x*(1.-y)*t.b+x*y*t.c+4.e-6*r.facet;
        r.normal=unit((1.-x)*normal(0)+x*(1.-y)*normal(1)+x*y*normal(2));
        double normalizer=0.;
        for(auto d:directions) {
            double w=dot(d,r.normal);
            if(w<=0.)continue;
            normalizer+=w;
            if(dot(d,r.facet)<=0.||bvh.hit({r.p,d,{1./d.x,1./d.y,1./d.z}}))continue;
            r.visible+=w;
            r.through+=w*canopy.trace(r.p,d).flux;
        }
        if(r.visible<=0.)continue;
        r.visible/=normalizer;
        r.through/=normalizer;
        probes.push_back(r);
    }
    return probes;
}
} // namespace
