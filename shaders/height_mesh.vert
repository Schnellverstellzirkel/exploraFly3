#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
layout(push_constant) uniform Grid { vec4 lattice; };
layout(binding=1,std430) readonly buffer Survey { uvec2 points[]; };
void main() {
    uvec2 v=points[gl_VertexIndex];
    vec2 grid=vec2(v.x & 65535u,v.x >> 16);
    vec3 position=vec3(lattice.xy+lattice.z*grid,uintBitsToFloat(v.y));
    gl_Position=project(lens,position-observer.xyz);
}
