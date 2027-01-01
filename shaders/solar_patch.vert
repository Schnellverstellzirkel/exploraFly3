#version 460
#extension GL_GOOGLE_include_directive : require
#define SOLAR_CAPTURE
#include "solar.glsl"
#include "solar_write.glsl"
#include "site.glsl"
layout(binding=0,std430) readonly buffer Caster { uvec2 refs[]; };
layout(binding=1,std430) readonly buffer Buildings { Vertex vertices[]; };
layout(binding=2,std430) readonly buffer Survey { uvec2 points[]; };
layout(binding=3,std430) readonly buffer Faces { uint indices[]; };
layout(location=0) out vec4 cloth;
layout(location=1) flat out vec3 normal;
void main(){
    cloth=vec4(0.);
    normal=vec3(0.);
    uvec2 ref=refs[gl_VertexIndex/3];
    uint i=(ref.x&0x7fffffffu)+(uint(gl_VertexIndex)%3u);
    vec3 p;
    if((ref.x&0x80000000u)!=0u){
        Vertex v=vertices[i];
        p=vec3(v.x,v.y,v.z);
        if((v.surface>>24)==4u){ // Finish::chain in engine/site.cpp
            normal=unpackSnorm4x8(v.surface).xyz;
            cloth=vec4(unpackHalf2x16(v.uv),unpackHalf2x16(v.parameters));
        }
    }else{
        // Per-page address and 16-bit index stream share one SSBO.
        uint entry=(i>>16u)*2u;
        uint address=indices[entry]+(i&65535u);
        uint pair=indices[address>>1u];
        uint id=indices[entry+1u]+((pair>>(16u*(address&1u)))&65535u);
        uvec2 a=points[id];
        vec2 grid=vec2(a.x&65535u,a.x>>16);
        p=vec3(lattice.xy+lattice.z*grid,uintBitsToFloat(a.y));
    }
    gl_Position=tilePosition(ref.y,p);
    // Each span has two opposite windings, with mirrored fabric coordinates.
    if(dot(normal,light.xyz)<0.)gl_ClipDistance[0]=-1.;
}
