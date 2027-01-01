#version 460
#extension GL_GOOGLE_include_directive : require
#define STRIPS 0
#define STRIPS_ACCESS readonly
#include "view.glsl"
#include "grid.glsl"
#include "strips.glsl"
layout(push_constant) uniform View { Lens lens; GridFrame grid; vec4 limits; vec4 detail; };
#define JOINT_BINDING 1
#include "joint.glsl"
#include "ridge_projection.glsl"

// All active triangles share the same light-space subdivision level.
// No observer-dependent edge birth or distance morph.
void main(){
    int k=gl_VertexIndex>>16;
    Triangle t=strips[address[maxStrips*k+gl_InstanceIndex]];
    int i=gl_VertexIndex&255, j=(gl_VertexIndex>>8)&255;
    precise vec4 q=(float(32-i-j)*t.a+float(i)*t.b+float(j)*t.c)*(1./32.);
    gl_Position=projectRidge(q);
}
