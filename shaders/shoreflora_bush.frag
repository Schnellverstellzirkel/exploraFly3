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
layout(location=3) in vec4 sunray;
layout(location=4) in vec4 viewer;
layout(location=0) out vec4 result;

#include "shoreflora_lamina.glsl"

void main() {
    vec2 dx=dFdx(tex.xy),dy=dFdy(tex.xy);
    // The projected 10–15 mm blades span roughly 11 atlas texels in
    // both directions. Average the two squared footprint radii.
    const float blade=11./1024.;
    float footprint=min(1.,(dot(dx,dx)+dot(dy,dy))*(.5/(blade*blade)));
    vec4 spray=texture(branchAtlas,tex.xy);
    if(tex.z>0. && spray.a<branchCut)discard;
    vec3 colour;
    if(viewer.w>0.) {
        // The last atlas cell carries the upper normal in a Lambert disc.
        vec2 d=spray.rg*2.-1.;
        float z=max(0.,1.-dot(d,d));
        vec3 n=vec3(d*sqrt(max(0.,1.+z)),z);
        colour=dwarfLeaf(n,spray.b,tex.z,footprint);
    }
    else colour=radiance*(tex.z>0.?branchTint(spray,tex.z):vec3(1.));
    vec2 uv=gl_FragCoord.xy*limits.zw;
    result=shoreAtmosphere(point,uv,colour);
}
