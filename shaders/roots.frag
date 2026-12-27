#version 460
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "branches.glsl"
#include "foliage.glsl"
layout(binding=9) uniform sampler2D strips;
layout(location=0) in vec4 details;
layout(location=1) in vec3 grain;
layout(location=2) in vec3 surface;
layout(location=0) out vec4 color;

#include "cambium.glsl"

void main(){
    float pitch=max(length(dFdx(grain)),length(dFdy(grain)));
    color=trunkResponse(grain,surface,details,pitch);
}
