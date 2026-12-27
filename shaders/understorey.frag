#version 460
#extension GL_GOOGLE_include_directive : require
#include "foliage.glsl"
layout(location=0) in vec3 beam;
layout(location=1) in vec3 diffuse;
layout(location=0) out vec4 color;
void main(){
    color=vec4(packFoliage(beam),packFoliage(diffuse));
}
