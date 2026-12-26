#include "oracle.hpp"
#include "aircraftlight_cache.hpp"
namespace {
struct Receiver {
    uint32_t first;
    V3 bary;
};
std::vector<Receiver> sample(const Model &m, int n) {
    std::vector<uint32_t> triangles;
    std::vector<double> areas;
    for (uint32_t i = 0; i < m.inside; i += 3) {
        if (!lighting::airbrake(m.vertices[m.indices[i]].param.z)) continue;
        CpuTriangle t(m,i);
        if(norm2(t.n)<1e-22)continue;
        triangles.push_back(i);
        areas.push_back(fly::length(t.n));
    }
    std::mt19937 gen(458784278);
    auto rand=[&](){return (double(gen())+.5)/4294967296.;};
    std::discrete_distribution<size_t> byArea(areas.begin(),areas.end());
    std::vector<Receiver> probes;
    for(int i=0;i<n;i++) {
        double x=std::sqrt(rand()),y=rand();
        probes.push_back({triangles[byArea(gen)],{1.-x,x*(1.-y),x*y}});
    }
    return probes;
}
Model deflect(const Model &m,double control) {
    auto posed=m;
    for (auto &v:posed.vertices){
        int part=int(v.param.z);
        if(!lighting::airbrake(v.param.z)) continue;
        auto h=part<17 ? brakeUpper:brakeLower;
        double angle=rad(part<17?brakeUpperDegrees:brakeLowerDegrees)*control;
        double side=part%2?-1.:1.;
        V3 axis=unit({1.,side*h.sweep,side*h.rise}),pin{side*h.start,h.y,h.z};
        auto rotate=[&](V3 p){
            auto parallel=dot(p,axis)*axis;
            return parallel+std::cos(angle)*(p-parallel)+std::sin(angle)*cross(axis,p);
        };
        v.point=pack(pin+rotate(v.point.xyz()-pin),v.point.w);
        v.normal=pack(rotate(v.normal.xyz()),v.normal.w);
    }
    return posed;
}
constexpr V3 ups[]{east,north,zenith,-east,-north,-zenith};
struct Pair {
    Metric vis,sky;
    void print() {
        printf(" %6.4f(%+.4f) / %.4f",vis.rmse(),vis.bias(),sky.rmse());
    }
};
void assess(const Model &m,const std::vector<Receiver>& probes,int rays,double command) {
    auto posed=deflect(m,command);
    CpuTree bvh(posed);
    Pair staticPose,linear,sine,twoSegments,quadratic;
    Metric weight,actual,upperBound;
    std::vector<V3> directions;
    for(int k=0;k<2*rays;k++) {
        double z=(k+.5)/rays-1.,radius=std::sqrt(1.-z*z),angle=1.223 + k*pi*(3.-std::sqrt(5.));
        directions.push_back({radius*std::cos(angle),radius*std::sin(angle),z});
    }
    for(auto &probe:probes) {
        CpuTriangle t(posed,probe.first);
        auto &a=posed.vertices[posed.indices[t.first]],&b=posed.vertices[posed.indices[t.first+1]],&c=posed.vertices[posed.indices[t.first+2]];
        auto [x,y,z]=probe.bary;
        V3 p=x*t.a+y*t.b+z*t.c+4e-6*unit(t.n);
        V3 n=unit(x*a.normal.xyz()+y*b.normal.xyz()+z*c.normal.xyz());
        double normalizer=0,visible=0,sky[6]{};
        for(V3 d:directions) {
            double l=dot(d,n);
            if(l<=0.)continue;
            normalizer+=l;
            if(bvh.hit({p,d,{1./d.x,1./d.y,1./d.z}})) continue;
            visible+=l;
            for(int j=0;j<6;j++)if(dot(d,ups[j])>0.)sky[j]+=l;
        }
        visible/=normalizer;
        auto blend=[&](F4 i,F4 j,F4 k){
            return pack(x*i.xyz()+y*j.xyz()+z*k.xyz(),x*i.w+y*j.w+z*k.w);
        };
        F4 closed=blend(unpackLight(a.normal.w),unpackLight(b.normal.w),unpackLight(c.normal.w));
        F4 open=blend(unpackBrake(a.param.z),unpackBrake(b.param.z),unpackBrake(c.param.z));
        auto estimate=[&](Pair &out,double w,double vis=-1.){
            if(vis<0.)vis=std::lerp(double(closed.w),double(open.w),w);
            V3 delta=(1.-w)*closed.xyz()+w*open.xyz();
            out.vis.add(vis-visible);
            for(int j=0;j<6;j++){
                double direct=.5+.5*dot(n,ups[j]);
                double value=std::clamp(vis*direct+.75*dot(delta,ups[j]),std::max(0.,direct+vis-1.),std::min(direct,vis));
                out.sky.add(value-sky[j]/normalizer);
            }
        };
        estimate(staticPose,0.);
        estimate(linear,command);
        estimate(sine,std::sin(.5*pi*command));
        auto curve=[&](const Vertex &v,bool parabolic) {
            double first=unpackLight(v.normal.w).w,last=unpackBrake(v.param.z).w,mid=unpackMidpoint(v.param.z);
            double error=mid-.5*(first+last);
            double factor=parabolic ? 4.*command*(1.-command):2.*std::min(command,1.-command);
            return std::clamp(std::lerp(first,last,command)+factor*error,0.,1.);
        };
        auto interpolate=[&](bool parabolic){return x*curve(a,parabolic)+y*curve(b,parabolic)+z*curve(c,parabolic);};
        estimate(twoSegments,command,interpolate(false));
        estimate(quadratic,command,interpolate(true));
        if(command==1. && std::abs(open.w-visible)>.4&&std::getenv("BRAKE_OUTLIERS"))
            printf("site part %d x %.3f y %.3f z %.3f normal (%+.2f,%+.2f,%+.2f), truth %.4f, fit %.4f\n",int(a.param.z),p.x,p.y,p.z,n.x,n.y,n.z,visible,open.w);
        if(std::abs(open.w-closed.w)>.25) weight.add((visible-closed.w)/(open.w-closed.w));
        actual.add(visible);
        upperBound.add(std::min(0.,std::max(open.w,closed.w)-visible));
    }
    printf("%.2f V %.3f effective weight %.3f minErr %.4f",command,actual.bias(),weight.bias(),upperBound.rmse());
    for(Pair *p:{&staticPose,&linear,&sine,&twoSegments,&quadratic})p->print();
    puts("");
}
} // namespace
int main(int argc,char **argv)try{
    auto m=build();
    if(!lighting::read(m,argc>1?argv[1]:"assets/aircraftlight.efa"))
        throw std::runtime_error("Need updated light cache");
    auto probes=sample(m,argc>2?std::atoi(argv[2]):600);
    int rays=argc>3?std::atoi(argv[3]):384;
    printf("%zu receivers by area, %d rays per pose, five estimates A(bias)/S, static, linear, sin(pi*t/2), two segments, quadratic\n",probes.size(),rays);
    for(double c:{0.,.05,.1,.2,.3,.4,.5,.6,.7,.8,.9,1.})assess(m,probes,rays,c);
}catch(const std::exception &e) {
    fprintf(stderr,"%s\n",e.what());return 2;
}
