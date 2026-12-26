#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
layout(binding=1) uniform sampler2D strips;
layout(location=0) in vec3 tint;
#if BOTANICS_RAY >= 2
layout(binding=2) uniform sampler2D incident;
layout(location=1) in vec3 shadow;
layout(location=2) in vec4 signal;
layout(location=3) in vec3 estimated;
#if BOTANICS_RAY == 3
layout(location=4) in vec3 sky;
layout(location=5) in vec3 baked;
#endif
#elif BOTANICS_RAY == 0
layout(location=1) in vec3 beam;
layout(location=2) in vec3 sky;
layout(location=3) flat in vec2 stand;
#endif
layout(location=0) out vec4 measurement;

void main(){
    vec4 texel=texture(strips,tint.xy);
#if BOTANICS_RAY == 1
    float z=gl_FragCoord.z;
    vec2 gradient=vec2(dFdx(z),dFdy(z));
    if(texel.a<branchCut) discard;
    measurement=vec4(z,gradient,1.);
#else
    if(texel.a<branchCut) discard;
    vec3 y=vec3(.2126,.7152,.0722)*branchTint(texel,tint.z);
#if BOTANICS_RAY >= 2
    // Wood blocks both paths but the statistics are for foliage alone.
    if(tint.z<0.){ measurement=vec4(0.);return; }
    vec2 pixel=shadow.xy*textureSize(incident,0);
    vec3 plane=texelFetch(incident,ivec2(pixel),0).xyz;
    // Evaluate the stored depth plane at this point, removing first-order
    // slope bias. Remaining tolerance is 0.9 mm over the 30 m depth range.
    float z=plane.x+dot(plane.yz,fract(pixel)-.5);
    float clear=step(z-.00003,shadow.z);
#if BOTANICS_RAY == 3
    measurement=vec4(clear*dot(y,signal.xyz),dot(y,estimated),dot(y,sky),dot(y,baked));
#else
    measurement=vec4(clear,dot(y,estimated),dot(y,signal.xyz),1.+signal.w);
#endif
#else
    measurement=vec4(dot(y,beam),dot(y,sky),stand);
#endif
#endif
}
