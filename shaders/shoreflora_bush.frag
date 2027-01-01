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

// The last atlas cell carries the upper normal in a Lambert disc.
// The two signs of the source/view product distinguish transmission
// and reflection without classifying an entire shoot at once.
vec3 dwarfLeaf(vec4 spray,float footprint) {
    vec2 d=spray.rg*2.-1.;
    float z=max(0.,1.-dot(d,d));
    vec3 n=vec3(d*sqrt(max(0.,1.+z)),z);
    float nl=dot(n,sunray.xyz),nv=dot(n,viewer.xyz);
    float facing=nl*nv;
    float depth=abs(nl);
    float openness=viewer.w;
    float wax=smoothstep(.15,.32,spray.b);
    vec3 tint=mix(vec3(.108,.083,.035),vec3(.084,.128,.029),openness);
    tint*=spray.b*2.5*tex.z*(.98+.50*openness);
    vec3 scatter=tint*depth*mix(mix(vec3(.32,.43,.13),vec3(1.),step(0.,facing)),vec3(.76),min(.75,footprint));
    // Finite glints broaden as one pixel approaches a whole blade.
    vec3 h=sunray.xyz+viewer.xyz;
    float nh=dot(n,h);
    float hh=max(.015,dot(h,h));
    float a2=.034+.42*footprint;
    float den=1.-(1.-a2)*clamp(nh*nh/hh,0.,1.);
    float f=.035+.17*pow(max(0.,1.-.25*hh),5.);
    float highlight=step(0.,facing)*f*a2/(4.*max(.19,abs(nv))*den*den);
    return radiance*tint+sunray.w*direct.rgb*(scatter+wax*highlight);
}

void main() {
    vec2 dx=dFdx(tex.xy),dy=dFdy(tex.xy);
    // The projected 10–15 mm blades span roughly 11 atlas texels in
    // both directions. Average the two squared footprint radii.
    const float blade=11./1024.;
    float footprint=min(1.,(dot(dx,dx)+dot(dy,dy))*(.5/(blade*blade)));
    vec4 spray=texture(branchAtlas,tex.xy);
    if(tex.z>0. && spray.a<branchCut)discard;
    vec3 colour;
    if(viewer.w>0.)colour=dwarfLeaf(spray,footprint);
    else colour=radiance*(tex.z>0.?branchTint(spray,tex.z):vec3(1.));
    vec2 uv=gl_FragCoord.xy*limits.zw;
    result=shoreAtmosphere(point,uv,colour);
}
