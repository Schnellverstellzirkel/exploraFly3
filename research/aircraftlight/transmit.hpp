#pragma once
#include "oracle.hpp"
namespace {
double slab(double mu,bool laminated){
    double eta=laminated?1.52:1.49;
    double opticalDepth=laminated?.044:.011;
    double cosT=std::sqrt(1.-(1.-mu*mu)/(eta*eta));
    double tau=std::exp(-opticalDepth/cosT);
    auto through=[&](double v,double w) {
        double f=(v-w)/(v+w);
        double r=f*f;
        return tau*(1.-r)*(1.-r)/(1.-r*r*tau*tau);
    };
    return .5*(through(mu,eta*cosT)+through(eta*mu,cosT));
}
struct Passage {
    double flux{1.},nearest{1.},furthest{1.},front{1e8},back{-1e8};
    void add(double distance,double transmission){
        flux*=transmission;
        if(distance<front){front=distance;nearest=transmission;}
        if(distance>back){back=distance;furthest=transmission;}
    }
};
struct Canopy {
    static Model filter(const Model &m) {
        Model glassMesh;
        glassMesh.vertices=m.vertices;
        for(uint32_t i=m.inside;i<m.transparent;i+=3){
            auto &v=m.vertices[m.indices[i]];
            if(int(v.point.w)==windscreen||(int(v.point.w)==glass&&v.param.w<.5f))
                glassMesh.indices.insert(glassMesh.indices.end(),m.indices.begin()+i,m.indices.begin()+i+3);
        }
        glassMesh.inside=uint32_t(glassMesh.indices.size());
        return glassMesh;
    }
    Model model;
    CpuTree bvh;
    explicit Canopy(const Model &m):model(filter(m)),bvh(model){}
    void intersect(const CpuRay &r,Passage &path,uint32_t i)const{
        auto &node=bvh.nodes[i];
        if(!node.hit(r))return;
        if(node.left) {
            intersect(r,path,node.left);
            intersect(r,path,node.right);
            return;
        }
        for(uint32_t j=node.begin;j<node.end;++j) {
            auto &t=bvh.faces[j];
            if(!t.blocks(r))continue;
            double distance=dot(t.n,t.a-r.p)/dot(t.n,r.d);
            int kind=int(model.vertices[model.indices[t.first]].point.w);
            path.add(distance,slab(std::abs(dot(unit(t.n),r.d)),kind==windscreen));
        }
    }
    Passage trace(V3 p,V3 d)const {
        Passage path;
        intersect({p,d,{1./d.x,1./d.y,1./d.z}},path,0);
        return path;
    }
};
} // namespace
