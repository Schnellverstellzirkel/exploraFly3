#pragma once
// Orthogonal, double-precision CPU reference for GPU transfer estimates.
// Separate median builder, barycentric intersection and sample sets.
#include "../../tests/aircraftlight_check.hpp"
#include <array>
#include <random>
#include <string>
namespace {
struct CpuRay {
    V3 p, d, inv;
};
struct CpuTriangle {
    V3 a,b,c,n,centre;
    uint32_t first;
    CpuTriangle(const Model &m,uint32_t i):first(i) {
        auto pos=[&](uint32_t j){return m.vertices[m.indices[j]].point.xyz();};
        a=pos(i);
        b=pos(i+1);
        c=pos(i+2);
        centre=(a+b+c)/3.;
        n=cross(b-a,c-a);
    }
    bool blocks(const CpuRay &r) const {
        double side=dot(n,r.d);
        if(std::abs(side)<1e-22) return false;
        double distance=dot(n,a-r.p)/side;
        if(distance<=1.e-6)return false;
        V3 q=r.p+distance*r.d;
        return dot(cross(b-a,q-a),n)>=0. && dot(cross(c-b,q-b),n)>=0. && dot(cross(a-c,q-c),n)>=0.;
    }
};
struct CpuNode {
    V3 lo{9,9,9},hi{-9,-9,-9};
    uint32_t left{},right{},begin{},end{};
    void add(V3 q) {
        lo={std::min(q.x,lo.x),std::min(q.y,lo.y),std::min(q.z,lo.z)};
        hi={std::max(q.x,hi.x),std::max(q.y,hi.y),std::max(q.z,hi.z)};
    }
    bool hit(const CpuRay &r) const {
        V3 a=hadamard(lo-r.p,r.inv),b=hadamard(hi-r.p,r.inv);
        return std::max({std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z),0.})<=
               std::min({std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)});
    }
};
struct CpuTree {
    std::vector<CpuNode> nodes;
    std::vector<CpuTriangle> faces;
    explicit CpuTree(const Model &m){
        faces.reserve(m.inside/3);
        for(uint32_t i=0;i<m.inside;i+=3) {
            if(m.vertices[m.indices[i]].point.w==float(prop))continue;
            CpuTriangle t(m,i);
            if(norm2(t.n)>1.e-22)faces.push_back(t);
        }
        divide(0,faces.size());
    }
    uint32_t divide(uint32_t a,uint32_t b) {
        uint32_t i=nodes.size();
        nodes.emplace_back();
        CpuNode node;
        node.begin=a;
        node.end=b;
        for(uint32_t j=a;j<b;j++){
            auto &t=faces[j];
            node.add(t.a);
            node.add(t.b);
            node.add(t.c);
        }
        if(b-a>5) {
            V3 size=node.hi-node.lo;
            double V3::*axis=size.x>size.z&&size.x>=size.y?&V3::x:size.y>size.z?&V3::y:&V3::z;
            uint32_t mid=(a+b)/2;
            std::nth_element(faces.begin()+a,faces.begin()+mid,faces.begin()+b,[&](auto &s,auto &t){return s.centre.*axis<t.centre.*axis;});
            node.left=divide(a,mid);
            node.right=divide(mid,b);
        }
        nodes[i]=node;
        return i;
    }
    bool hit(const CpuRay &r,uint32_t i=0) const {
        auto &node=nodes[i];
        if(!node.hit(r))return false;
        if(node.left) return hit(r,node.left)||hit(r,node.right);
        for(uint32_t j=node.begin;j<node.end;++j) if(faces[j].blocks(r))return true;
        return false;
    }
};
struct Metric {
    double sum=0.,sumAbs=0.,sum2=0.,maxAbs=0.;
    size_t n=0;
    void add(double d) {sum+=d;sumAbs+=std::abs(d);sum2+=d*d;maxAbs=std::max(maxAbs,std::abs(d));++n;}
    double rmse() const {return std::sqrt(sum2/n);}
    double bias() const {return sum/n;}
};
} // namespace
