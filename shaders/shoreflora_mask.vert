#version 460
#extension GL_GOOGLE_include_directive : require
#define SHORE_BUSH 1
#include "shoreflora.glsl"
#include "branches.glsl"

layout(location=0) out vec3 tex;

void main() {
    Clast plant=clasts[bushAddress(uint(gl_InstanceIndex))];
    if((plant.data.w>>24u)==0u || (plant.data.w&0xff00u)==0u) {
        gl_Position=vec4(0.,0.,-1.,1.);
        tex=vec3(0.);
        return;
    }
    uint variant=shrubVariant(plant.data);
    BranchVertex bud=unpackBranch(twigs[variant*234u+uint(gl_VertexIndex)]);
    mat3 axes=growth(support(plant.data),plant.data);
    vec3 point=windBend(bud.point,plant.data.z,axes)*axes;
    point.z-=(variant&8u)!=0u?.34:.24;
    vec2 uv=leafMask((plant.data.z>>4u)&2047u,point,sun.xyz*axes);
    gl_Position=vec4(2.*uv-1.,.5,1.);
    tex=vec3(bud.uv,bud.tint);
}
