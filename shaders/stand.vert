#version 460
#extension GL_GOOGLE_include_directive : require
#include "stand.glsl"
#include "airfield_light.glsl"
#include "branches.glsl"
#include "botanics.glsl"
#include "stand_light.glsl"
#include "solar.glsl"
layout(binding=3,std430) readonly buffer Wood { uvec4 vertices[]; };
layout(location=0) out vec3 detail;
layout(location=1) out vec3 light;
layout(location=2) flat out float fade;
layout(location=3) out vec4 air;
void main(){
    Tree t=instance(gl_InstanceIndex,fade);
    uint kind=t.seed&3u;
    BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
    vec3 offset=v.point*vec3(t.radius,t.radius,t.height);
    float angle=float((t.seed>>16)&2047u)*(6.28318530718/2048.);
    vec2 axis=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    offset.xy=yaw*offset.xy;
    vec3 pos=t.base+offset;
    gl_Position=project(lens,pos);
    air=interpolatedAir(pos);
    detail=vec3(v.uv,v.tint);
    vec3 l=sunlight.xyz;
    float beam=branchSun(v,branchRay(vec3(l.xy*yaw,l.z),kind,t.radius,t.height));
    beam*=beamVisibility(pos+observer.xyz,vec3(0.,0.,1.),.10+.16*t.radius);
    vec3 n=vec3(yaw*v.normal.xy,v.normal.z);
    if(v.tint<0.){
        // The inverse transpose of a yaw and axial stretch is the same
        // transform as the inverse ray scale followed by the yaw.
        n=branchRay(n,kind,t.radius,t.height);
        vec3 bark=kind==0u?branchBark(0,v.point.z,v.tint):hardwood(kind,float(v.tint<-.5));
        light=woodLight(bark*(beam*max(0.,dot(l,n))),bark*(v.sky*(.54+.43*n.z)),t.seed,v.point.z);
    }else{
        Botanical b=botanicsBranch(normalize(n),normalize(-pos),l,kind,v.sky,beam,v.slope);
        light=woodLight(b.beam,b.sky,t.seed,v.point.z);
    }
}
