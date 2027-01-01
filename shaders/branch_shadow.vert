#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
// Each transform is relative to the snapped projection. The camera, yaw,
// zoom and visibility budget of the eye never enter this draw.
struct Projection { vec4 x,y,z; };
layout(binding=0,std430) readonly buffer Blockers { Projection shadow[]; };
layout(binding=1,std430) readonly buffer Wood { uvec4 vertices[]; };
layout(location=0) out vec2 uv;
layout(location=1) flat out float tint;
void main(){
    Projection m=shadow[gl_InstanceIndex];
    BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
    vec4 p=vec4(v.point,1.);
    gl_Position=vec4(dot(m.x,p),dot(m.y,p),dot(m.z,p),1.);
    uv=v.uv;
    tint=v.tint;
}
