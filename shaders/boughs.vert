#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"
#include "branches.glsl"
#include "botanics.glsl"

layout(binding=8,std430) readonly buffer Wood { uvec4 vertices[]; };
layout(location=0) out vec3 details;
layout(location=1) out vec3 relative;
layout(location=2) out vec3 sunlightTerm;
layout(location=3) out vec3 domeTerm;
layout(location=4) flat out float treeFade;

void main() {
    uvec2 entry=groups[gl_InstanceIndex];
    Stem t=rootAt(entry.x&0x7fffffu,entry.y);
    treeFade=forestFadeFactor(length(t.base),forestLimit(t.seed));
    uint dz=(entry.x>>23)|((entry.y>>22)<<9);
    t.base.z+=float(bitfieldExtract(int(dz),0,16))*(1./256.);
    BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
    vec3 offset=v.point*vec3(t.extent,t.extent,t.height);
    float angle=float((t.seed>>16)&2047u)*(6.28318530718/2048.);
    vec2 axis=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    offset.xy=yaw*offset.xy;
    v.normal.xy=yaw*v.normal.xy;
    relative=t.base+offset;
    relative.z-=dropAt(relative.xy);
    gl_Position=project(lens,relative);
    details=vec3(v.uv,v.tint);
    float beam=branchSun(v,branchRay(sun.xyz,t.kind,t.extent,t.height));
    vec3 n=normalize(v.normal);
    if(v.tint<0.) {
        vec3 bark=branchBark(int(t.kind),v.point.z,v.tint);
        sunlightTerm=bark*(beam*max(0.,dot(sun.xyz,n)));
        domeTerm=bark*(v.sky*(.54+.43*n.z));
    }else{
        Botanical b=botanicsBranch(n,normalize(-relative),sun.xyz,t.kind,v.sky,beam,v.slope);
        sunlightTerm=b.beam;
        domeTerm=b.sky;
    }
}
