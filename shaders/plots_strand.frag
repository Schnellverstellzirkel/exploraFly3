#version 460
#extension GL_GOOGLE_include_directive : require
#include "plots_frame.glsl"
#include "plots_strip.glsl"
#include "plots_light.glsl"
layout(location=0) flat in vec4 equation;
layout(location=1) flat in vec4 crossSection;
layout(location=2) flat in vec4 dye;
layout(location=3) in vec3 relative;
layout(location=4) flat in vec2 incidence;
layout(location=0) out vec4 color;

void main(){
    vec2 p=gl_FragCoord.xy-equation.xy,t=equation.zw;
    float along=dot(p,t), across=dot(p,vec2(-t.y,t.x));
    float radiusPx=mix(crossSection.y,crossSection.z,sat(along/crossSection.x));
    vec2 widths=vec2(crossSection.w,min(abs(t.x),abs(t.y)));
    float coverage=stripCoverage(across,radiusPx,widths);
    coverage*=stripCDF(along,widths)*stripCDF(crossSection.x-along,widths);
    float mpp=pixel.z/gl_FragCoord.w;
    coverage*=1.-smoothstep(.70*dye.w,dye.w,mpp);
    if(coverage<.001)discard;
    Irradiance env=illumination(relative);
    vec3 indirect=mix(env.bounce,env.sky,incidence.y);
    vec3 light=dye.rgb*(indirect+env.solar*(incidence.x*invPi));
    color=vec4(aerial(relative,light,gl_FragCoord.w,gl_FragCoord.xy).rgb,coverage);
}
