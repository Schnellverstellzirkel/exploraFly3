#include "projection.hpp"
namespace {
std::vector<Receiver> receivers(const Model &m,const CpuTree &tree,unsigned n) {
    std::mt19937 g(937642);
    auto rand=[&](){return (g()+.5)/4294967296.;};
    std::vector<Receiver> out;
    while(out.size()<n) {
        auto &f=tree.faces[size_t(rand()*tree.faces.size())];
        double u=std::sqrt(rand()),v=rand();
        V3 w{1.-u,u*v,u*(1.-v)};
        V3 p=f.a*w.x+f.b*w.y+f.c*w.z;
        V3 geo=unit(f.n);
        auto normal=[&](int j){return m.vertices[m.indices[f.first+j]].normal.xyz();};
        V3 smooth=unit(normal(0)*w.x+normal(1)*w.y+normal(2)*w.z);
        bool interior=std::abs(p.x)<.55&&std::abs(p.y)<1.55 && p.z>0.;
        for(int i=0;i<32;++i) {
            double z=(i+.5)/16.-1.,a=2.39996323*i,R=std::sqrt(1.-z*z);
            V3 d{R*std::cos(a),R*std::sin(a),z};
            if(dot(d,geo)>0.&&!tree.hit({p+geo*4.e-6,d,{1./d.x,1./d.y,1./d.z}})) {
                out.push_back({p,smooth,geo,interior});
                break;
            }
        }
    }
    return out;
}
std::vector<Site> exact(const CpuTree &tree,const std::vector<Receiver>&points,V3 L) {
    V3 x=unit(cross(zenith,L),east),y=cross(x,L);
    std::vector<Site> sites;
    for(auto &p:points) {
        double mu=dot(L,p.normal);
        if(mu<.01) continue;
        double sunny=0.;
        constexpr int rays=13;
        for(int i=0;i<rays;i++) {
            double phi=2.39996323*i,radius=.00465*std::sqrt((i+.5)/rays);
            V3 d=unit(L+(x*std::cos(phi)+y*std::sin(phi))*radius);
            if(dot(d,p.facet)>0.&&!tree.hit({p.p+p.facet*4.e-6,d,{1./d.x,1./d.y,1./d.z}}))sunny+=1./rays;
        }
        sites.push_back({p,sunny,mu});
    }
    return sites;
}
struct Record {
    Metric all,cockpit;
    void add(const Site &s,double value) {
        all.add((value-s.visible)*s.weight);
        if(s.r.interior) cockpit.add((value-s.visible)*s.weight);
    }
};
struct Study {
    const char *name;
    int size;
    double width;
    bool shellOnly=false;
    Record old,tiny,light,offset0,offset1,averaged,smooth008,smooth012,smooth016,smooth018,smooth020,smooth025,packed;
    void run(const CpuTree &tree,const std::vector<Site>&sites,V3 sun,uint32_t end) {
        Projection p(sun,size,width,width<5.?V3{0.,-.1,1.1}:V3{},tree,shellOnly?end:UINT32_MAX);
        for(auto &s:sites) {
            auto r=s.r;
            V3 q=p.uvw(r.p);
            if(q.x<2.||q.y<2.||q.x>size-3.||q.y>size-3.)continue;
            old.add(s,p.old(r));
            tiny.add(s,p.plane(r,.01,0.));
            light.add(s,p.plane(r,.025,.4));
            offset0.add(s,p.plane(r,.025,.4,.25));
            offset1.add(s,p.plane(r,.025,.4,.35));
            averaged.add(s,p.plane(r,.025,.4,.25,true));
            smooth008.add(s,p.plane(r,.08,0.,.25,true));
            smooth012.add(s,p.plane(r,.12,0.,.25,true));
            smooth016.add(s,p.plane(r,.16,0.,.25,true));
            smooth018.add(s,p.plane(r,.18,0.,.25,true));
            smooth020.add(s,p.plane(r,.20,0.,.25,true));
            smooth025.add(s,p.plane(r,.25,0.,.25,true));
        }
        for(float &v:p.z) {
            if(v<-1.e5)continue;
            double q=std::round((v*p.step/15.75+.5)*65535.);
            v=float((q/65535.-.5)*15.75/p.step);
        }
        for(auto &s:sites) {
            auto r=s.r;
            V3 q=p.uvw(r.p);
            if(q.x<2.||q.y<2.||q.x>size-3.||q.y>size-3.)continue;
            packed.add(s,p.plane(r,.16,0.,.25,true));
        }
    }
    void show() const {
        for(int area:{0,1}) {
            printf("%s %s ·",name,area?"cockpit":"all");
            for(auto &r:{old,tiny,light,offset0,offset1,averaged,smooth008,smooth012,smooth016,smooth018,smooth020,smooth025,packed}) {
                auto &m=area?r.cockpit:r.all;
                printf(" %.4f (%+.4f)",m.rmse(),m.bias());
            }
            printf(" n=%zu\n",area?old.cockpit.n:old.all.n);
        }
    }
};
}
int main(int argc,char **argv){
    auto mesh=build();
    CpuTree bvh(mesh);
    auto points=receivers(mesh,bvh,argc>1?std::atoi(argv[1]):6400);
    Study studies[]={{"shell",1024,15.75,true},{"1024",1024,15.75},{"1440",1440,15.75},{"1536",1536,15.75},{"2048",2048,15.75},
                     {"in384",384,3.8},{"in640",640,3.8},{"in1024",1024,3.8}};
    for(V3 dir: {V3{0,1,.42},V3{-.23,-1,.38},V3{1,-.28,.17},V3{-1,.5,1.7},V3{.1,.07,1},V3{.05,-1,1.25},V3{1,1,-1.7},V3{.25,-.28,-1.}}){
        V3 sun=unit(dir);
        auto sites=exact(bvh,points,sun);
        for(auto &s:studies)s.run(bvh,sites,sun,mesh.pilot);
    }
    puts("baseline, plane (tiny bias), plane (curve), offset .25, offset .35, smooth normal offset .25, smooth normal with uniform bias .08 .12 .16 .18 .20 .25, D16 .16");
    for(auto &s:studies)s.show();
}
