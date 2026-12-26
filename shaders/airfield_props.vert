#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
struct Vertex { vec4 point, normal, coordinates; };
layout(binding=1,std430) readonly buffer PropsMesh { Vertex mesh[]; };
layout(location=0) out vec3 worldPos;
layout(location=1) out vec3 worldRel;
layout(location=2) out vec3 worldNormal;
layout(location=3) out vec4 coords;
layout(location=4) flat out int part;
layout(location=5) noperspective out vec2 scan;
void main(){
    Vertex v=mesh[gl_VertexIndex];
    worldPos=v.point.xyz;
    worldRel=worldPos-observer.xyz;
    worldNormal=v.normal.xyz;
    coords=v.coordinates;
    part=int(round(v.point.w));
    gl_Position=project(lens,worldRel);
    scan=.5*gl_Position.xy/gl_Position.w;
}
