#pragma once
#include "oracle.hpp"
namespace {
struct Receiver {
    V3 p, normal, facet;
    bool interior;
};
struct Site {
    Receiver r;
    double visible{},weight{};
};
struct Projection {
    V3 x,y,L,centre;
    int size;
    double step;
    std::vector<float> z;
    V3 uvw(V3 p) const {
        p=p-centre;
        return {dot(p,x)/step+size*.5-.5,dot(p,y)/step+size*.5-.5,dot(p,L)/step};
    }
    void cover(const CpuTriangle &tri) {
        V3 a=uvw(tri.a),b=uvw(tri.b),c=uvw(tri.c);
        int x0=std::max(0,int(std::ceil(std::min({a.x,b.x,c.x}))));
        int y0=std::max(0,int(std::ceil(std::min({a.y,b.y,c.y}))));
        int x1=std::min(size-1,int(std::floor(std::max({a.x,b.x,c.x}))));
        int y1=std::min(size-1,int(std::floor(std::max({a.y,b.y,c.y}))));
        b=b-a;
        c=c-a;
        double det=b.x*c.y-b.y*c.x;
        if(std::abs(det)<1.e-10) return;
        for(int j=y0;j<=y1;++j) for(int i=x0;i<=x1;i++) {
            double e=(i-a.x)*c.y-(j-a.y)*c.x,f=(j-a.y)*b.x-(i-a.x)*b.y;
            double s=e/det,t=f/det;
            if(s>=0.&&t>=0.&&s+t<=1.) {
                auto &depth=z[j*size+i];
                depth=std::max(depth,float(a.z+s*b.z+t*c.z));
            }
        }
    }
    Projection(V3 sun,int dim,double span,V3 focus,const CpuTree &tree,uint32_t last):L(sun),centre(focus),size(dim),step(span/dim),z(dim*dim,-1.e6) {
        x=unit(cross(zenith,L),east);
        y=-cross(L,x);
        for(auto &face:tree.faces)if(face.first<last)cover(face);
    }
    template<class F> double gather(V3 p,F sample) const {
        int i=int(floor(p.x)),j=int(floor(p.y));
        double w=p.x-i,h=p.y-j;
        auto at=[&](int a,int b){return sample(z[std::clamp(j+b,0,size-1)*size+std::clamp(i+a,0,size-1)]-p.z,a-w,b-h);};
        return std::lerp(std::lerp(at(0,0),at(1,0),w),std::lerp(at(0,1),at(1,1),w),h);
    }
    static double blend(double a,double b,double v) {
        double f=std::clamp((v-a)/(b-a),0.,1.);
        return f*f*(3.-2.*f);
    }
    double old(Receiver r)const {
        double ndotl=std::max(0.,dot(r.normal,L));
        V3 p=uvw(r.p+r.normal*(step*1.46*std::sqrt(1.-ndotl*ndotl)));
        auto tap=[&](double dz,double,double){return blend(.00021*15.75/step,.00052*15.75/step,dz);};
        V3 a{.57,.57*.29,0},b{-a.y,a.x,0};
        return 1.-.25*(gather(p+a,tap)+gather(p-a,tap)+gather(p+b,tap)+gather(p-b,tap));
    }
    double plane(Receiver r,double bias,double bend,double offset=0.,bool averaged=false) const {
        V3 g=averaged?r.normal:r.facet;
        double nl=dot(g,L);
        if(nl<=0.) return 0.;
        double threshold=bias+bend*fly::length(r.normal-r.facet);
        auto tap=[&](double dz,double i,double j){
            return blend(threshold,threshold*2.,dz*nl+dot(g,x)*i+dot(g,y)*j);
        };
        return 1.-gather(uvw(r.p+r.normal*(step*offset*std::sqrt(std::max(0.,1.-nl*nl)))),tap);
    }
};
}
