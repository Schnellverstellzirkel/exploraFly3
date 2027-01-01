#version 460
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "pages.glsl"
#include "branches.glsl"
#include "mist.glsl"
#define CLOUD_LIGHT_BINDING 5
#include "cloudlight.glsl"

layout(binding=3) uniform sampler3D scatter;
layout(binding=4) uniform sampler3D through;
#include "shoreflora_air.glsl"
layout(push_constant) uniform Shore {PageEye eye; vec4 limits;};
layout(location=0) in vec3 point;
layout(location=1) in vec3 radiance;
layout(location=2) in vec3 tex;
layout(location=3) in vec4 sunray;
layout(location=4) in vec4 viewer;
layout(location=0) out vec4 result;

#include "shoreflora_lamina.glsl"

layout(location=5) in vec3 bladeNormal;
layout(location=6) in float coating;
void main() {
    vec2 dx=dFdx(tex.xy),dy=dFdy(tex.xy);
    float footprint=min(1.,.125*(dot(dx,dx)+dot(dy,dy)));
    float gain=tex.z;
    if(tex.z>0. && dot(tex.xy,tex.xy)>1.) {
        if(tex.y>-.84 || abs(tex.x)>.052)discard;
        gain=-1.;
    }
    vec3 colour=dwarfLeaf(normalize(bladeNormal),gain>0.?gain:.145,coating,footprint);
    result=shoreAtmosphere(point,gl_FragCoord.xy*limits.zw,colour);
}
