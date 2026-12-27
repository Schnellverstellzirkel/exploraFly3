#version 460
#extension GL_GOOGLE_include_directive : require
#define SOLAR_CAPTURE
#include "solar.glsl"
#include "site.glsl"
layout(binding=0,std430) readonly buffer Buildings { Vertex vertices[]; };
void main(){
    Vertex v=vertices[gl_VertexIndex];
    gl_Position=lightSpace(vec3(v.x,v.y,v.z));
}
