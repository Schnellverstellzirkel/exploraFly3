#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
#include "bough_atlas_axes.glsl"
layout(std430,binding=0) readonly buffer Mesh { uvec4 vertices[]; };
layout(location=0) out vec3 details;
layout(location=1) out vec4 gradient;
layout(location=2) out vec2 location;
void main(){
    BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
    vec3 q=vec3(v.point.xy,v.point.z*2.-1.);
    uint i=uint(gl_InstanceIndex);
    vec3 p=q*boughAxes(i&31u);
    location=p.xy;
    vec2 cell=vec2(i&15u,i>>4);
    vec2 center=cell+.5+p.xy*boughScale;
    gl_Position=vec4(center*vec2(2./16.,2./8.)-1.,.5+p.z/boughDepthSpan,1.);
    bool wood=v.tint<0.;
    details=vec3(v.uv,v.tint);
    gradient=vec4(wood?v.normal:v.slope*v.normal,v.sky);
}
