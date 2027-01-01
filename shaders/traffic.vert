#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "traffic.glsl"
struct Vertex { vec4 point,normal; };
layout(binding=1,std430) readonly buffer Bodies { Vertex mesh[]; };
layout(location=0) out vec3 local;
layout(location=1) flat out vec3 normal;
layout(location=2) flat out int part;
layout(location=3) flat out int instance;
void main() {
    Vertex v=mesh[gl_VertexIndex];
    instance=gl_InstanceIndex;
    Pose p=poses[instance];
    local=v.point.xyz;
    normal=v.normal.xyz;
    part=int(v.point.w);
    vec3 sprung=local;
    if(part==4||part==5) sprung.z+=sign(local.x*local.y)*p.origin.w;
    gl_Position=project(lens,p.origin.xyz+basis(p)*sprung);
}
