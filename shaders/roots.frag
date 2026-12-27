#version 460
#extension GL_GOOGLE_include_directive : require
#include "foliage.glsl"
layout(binding=9) uniform sampler2D strips;
layout(location=0) in vec2 tex;
layout(location=1) in vec3 shade;
layout(location=2) in vec3 light;
layout(location=0) out vec4 color;

void main(){
    vec3 albedo=texture(strips,tex).rgb*2.;
    color=vec4(packFoliage(light*albedo),packFoliage(shade*albedo));
}
