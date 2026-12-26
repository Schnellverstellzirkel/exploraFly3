#ifndef EXPLORA_VILLAGES_APRON
#define EXPLORA_VILLAGES_APRON
#include "villages_clearance.glsl"

// Deposit loose aggregate at the eave and show worn earth just outside
// steps and vehicle doors. Mapped roads and approach surfaces go on top.
float villageApron(int region,vec2 metres,vec3 macro,float footprint,float snow,
                   inout vec3 albedo,inout vec3 normal){
    if(footprint>2.25 || snow>=1.)return 0.;
    vec3 gap=villageFootprint(region,metres);
    if(gap.x>2.45)return 0.;
    float aggregate=1.,rake=0.,drift=0.;
    vec3 rough=macro;
#ifndef MIRRORED
    // Reuse prefiltered local stone heights and normals. Saturate high
    // frequencies at their mip means before the projected grain vanishes.
    float lod=log2(max(.01,1024.*footprint));
    const vec4 mean=vec4(130,127,126,147)/255.;
    vec4 mixStone=textureLod(stone,metres/23.1,lod-log2(23.1))-mean;
    drift=clamp(mixStone.a*1.52,-.19,.19)*(1.-smoothstep(.39,1.4,footprint));
    aggregate+=1.17*mixStone.b;
    if(footprint<.24){
        float fine=1.-smoothstep(.044,.24,footprint);
        vec4 chips=(textureLod(stone,metres.yx/4.73,lod-log2(4.73))-mean)*fine;
        aggregate+=2.35*chips.b;
        rake+=.38*chips.a;
        vec3 n=vec3(chips.gr*.89,0.);
        rough+=n-macro*dot(n,macro);
    }
#endif
    float span=.61*footprint;
    float skirt=1.-smoothstep(-.13-span,.26+span,gap.x-drift*.56-rake);
    float landing=1.-smoothstep(-.31-span,.13+span,gap.y-drift);
    float path=1.-smoothstep(.08-span,.77+span,gap.z-drift-rake);
    // Keep an irregular fringe of grass at the sides of each porch.
    float fade=(1.-snow)*(1.-smoothstep(.65,2.25,footprint));
    float disturbed=max(.57*skirt*(1.-.41*landing),.91*path)*fade;
    vec3 tint=mix(vec3(.103,.087,.064),vec3(.161,.141,.111),path);
    albedo=mix(albedo,tint*clamp(aggregate,.43,1.75),disturbed);
    normal=normalize(mix(normal,rough,disturbed));
    return disturbed;
}
#endif
