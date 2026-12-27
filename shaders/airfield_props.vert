#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
struct Vertex { float x,y,z; uint surface,uv,parameters; };
layout(binding=1,std430) readonly buffer PropsMesh { Vertex mesh[]; };
layout(location=0) out vec3 worldPos;
layout(location=1) out vec3 worldRel;
layout(location=2) out vec3 worldNormal;
layout(location=3) out vec4 coords;
layout(location=4) flat out int part;
void main(){
    Vertex v=mesh[gl_VertexIndex];
    worldPos=vec3(v.x,v.y,v.z);
    worldRel=worldPos-observer.xyz;
    worldNormal=unpackSnorm4x8(v.surface).xyz;
    coords=vec4(unpackHalf2x16(v.uv),unpackHalf2x16(v.parameters));
    part=int(v.surface>>24);
    gl_Position=project(lens,worldRel);
}
