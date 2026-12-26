#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <random>

// Intersect the actual screen-space unit pixel with the two edges of
// an infinite straight pointer. Shoelace area is an independent oracle.
struct Vertex {
    double x,y;
};
double reference(double nx,double ny,double c,double radius) {
    std::array<Vertex,8> p{{{-.5,-.5},{.5,-.5},{.5,.5},{-.5,.5}}},out;
    int count=4;
    for(double sign:{-1.,1.}) {
        int n=0;
        auto d=[&](Vertex v){return radius-sign*(c+nx*v.x+ny*v.y);};
        for(int i=0;i<count;++i) {
            Vertex a=p[i],b=p[(i+1)%count];
            double da=d(a),db=d(b);
            if(da>=0.)out[n++]=a;
            if((da>=0.)!=(db>=0.)) {
                double t=da/(da-db);
                out[n++]={std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)};
            }
        }
        count=n;
        for(int i=0;i<n;++i)p[i]=out[i];
    }
    double area=0.;
    for(int i=0;i<count;++i) {
        auto a=p[i],b=p[(i+1)%count];
        area+=a.x*b.y-a.y*b.x;
    }
    return .5*area;
}

float box(float d,float r,float w) {
    return std::clamp(.5f+(r-std::abs(d))/w,0.f,std::min(1.f,2*r/w));
}

float exact(float d,float r,float a,float b) {
    float hi=std::max(std::abs(a),std::abs(b)),lo=std::min(std::abs(a),std::abs(b));
    float inv=1.f/hi;
    float slope=.5f*inv/std::max(lo,1e-10f);
    auto tail=[&](float t) {
        float s=std::clamp(.5f*(hi+lo)-std::abs(t),0.f,lo);
        return (std::max(.5f*(hi-lo)-std::abs(t),0.f)*inv+s*s*slope);
    };
    float u=std::abs(d);
    float t=tail(r-u);
    return (u<r?1.f-t:t)-tail(u+r);
}
struct Error {
    double max{},sum{},sq{},bias{};
    void add(double d) {
        max=std::max(max,std::abs(d));
        sum+=std::abs(d);
        sq+=d*d;
        bias+=d;
    }
    void report(const char *id,int count) {
        std::printf("%s,%u,%.9g,%.9g,%.9g,%.9g\n",id,count,std::sqrt(sq/count),max,sum/count,bias/count);
    }
};
int main() {
    std::mt19937 rnd(0x743c9u);
    auto random=[&](){return float(rnd()>>8)*0x1p-24f;};
    constexpr int n=1<<18;
    std::puts("kernel,n,rms,max,meanAbs,bias");
    for(bool oblique:{false,true}) {
        Error base,width,norm,trapezoid;
        for(int i=0;i<n;++i) {
            float angle=random()*6.283185f;
            float radius=.015625f*std::exp2(7.f*random());
            float d=(2.f*random()-1.f)*(1.f+radius);
            float a=std::cos(angle),b=std::sin(angle)*(oblique?.1f+.9f*random():1.f);
            if(i%257==0){a=1.f;b=0.f;}
            if(i%509==0){a=0.f;b=1.f;}
            float w=std::abs(a)+std::abs(b),p=std::hypot(a,b);
            double correct=reference(a,b,d,radius);
            base.add(box(d,radius,1.f)-correct);
            width.add(box(d,radius,w)-correct);
            norm.add(box(d,radius,p)-correct);
            trapezoid.add(exact(d,radius,a,b)-correct);
        }
        std::puts(oblique?"oblique":"orthogonal");
        base.report("max-derivative",n);
        width.report("fwidth",n);
        norm.report("l2",n);
        trapezoid.report("trapezoid",n);
        if(trapezoid.max>1e-5)return 1;
    }
}
