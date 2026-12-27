#version 460
#extension GL_GOOGLE_include_directive : require
#define SOLAR_CAPTURE
#include "solar.glsl"
layout(binding=0,std430) readonly buffer Survey { uvec2 points[]; };
void main(){
    uvec2 p=points[gl_VertexIndex];
    vec2 grid=vec2(p.x&65535u,p.x>>16);
    gl_Position=lightSpace(vec3(lattice.xy+lattice.z*grid,uintBitsToFloat(p.y)));
}
