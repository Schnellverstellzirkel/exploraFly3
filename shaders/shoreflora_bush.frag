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
layout(binding=6) uniform sampler2D branchAtlas;
layout(push_constant) uniform Shore {PageEye eye; vec4 limits;};
layout(location=0) in vec3 point;
layout(location=1) in vec3 radiance;
layout(location=2) in vec3 tex;
layout(location=0) out vec4 result;

void main() {
    vec4 spray=texture(branchAtlas,tex.xy);
    if(tex.z>0. && spray.a<branchCut)discard;
    vec3 colour=radiance*(tex.z>0.?branchTint(spray,tex.z):vec3(1.));
    vec2 uv=gl_FragCoord.xy*limits.zw;
    result=shoreAtmosphere(point,uv,colour);
}
