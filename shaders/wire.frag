#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "airfield_light.glsl"
#include "coverage.glsl"

layout(location=0) in vec3 worldPos;
layout(location=1) in vec3 worldRel;
layout(location=2) in vec3 worldNormal;
layout(location=3) in vec4 coords;
layout(location=4) flat in int part;
layout(location=0) out vec4 hdr;

void main(){
    vec2 uv=coords.xy;
    vec2 footprint=fwidth(uv);
    float h=coords.z;
    vec2 thread=vec2(uv.x+uv.y,uv.x-uv.y)*12.86;
    vec2 fw=fwidth(thread);
    float a=stripes(thread.x,.052,fw.x);
    float b=stripes(thread.y,.052,fw.y);
    float post=stripes(uv.x/coords.w,.075/coords.w,footprint.x/coords.w);
    float rail=segment(uv.y,h-.064,h,footprint.y);
    float cover=1.-(1.-a)*(1.-b)*(1.-post)*(1.-rail);
    float d=length(worldRel);
    vec3 n=normalize(worldNormal);
    vec3 wire=vec3(.055,.058,.061)*(.68+.74*abs(dot(n,sunlight.xyz)));
    hdr=vec4(aerialPerspective(wire,worldRel/max(.0001,d),d),cover);
}
