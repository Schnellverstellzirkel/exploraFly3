#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "bough_atlas.glsl"
layout(binding=10) uniform sampler2DArray boughSurface;
layout(binding=11) uniform sampler2DArray boughDetail;
layout(location=6) flat in vec2 treeFade;
layout(location=0) out vec4 color;
layout(depth_less) out float gl_FragDepth;

// Blend seamlessly across the far-atlas / near-octahedral shading transition and
// across the leaf/bark boundary for zero mid-range luminance or color pops.
Botanical boughShadeSmooth(BoughHit hit,vec3 worldV,vec3 worldL){
    mat2 yaw=mat2(boughTree.xy,vec2(-boughTree.y,boughTree.x));
    vec3 V=vec3(worldV.xy*yaw,worldV.z);
    vec3 L=vec3(worldL.xy*yaw,worldL.z);
    uint kind=(boughPack.x>>18)&3u;
    vec2 gradient=2.*hit.surface.xy-1.;
    float sky=hit.surface.z;
    float w=boughBlend.z;
    if(w<=0.)
        return botanicsAtlas(vec3(0.,0.,hit.z),V,L,kind,gradient,sky);
    vec3 g=vec3(gradient,2.*hit.detail.x-1.);
    float slope=max(1e-4,length(g));
    vec3 n=g/slope;
    vec3 S=branchRay(L,kind,boughTree.z,boughTree.w);
    S.z=S.z*S.z*S.z-.25;
    float beam=clamp(sky+dot(g,S),0.,1.);
    Botanical nearB;
    float wood=hit.detail.z;
    if(wood<=.18){
        nearB=botanicsBranch(n,V,L,kind,sky,beam,slope);
    }else if(wood>=.54){
        float relH=.5+.5*hit.z;
        vec3 barkBranch=branchBark(int(kind),relH,-.4);
        vec3 barkStem=branchBark(int(kind),relH,-.8);
        vec3 bark=mix(barkBranch,barkStem,smoothstep(.56,.86,wood));
        nearB=Botanical(bark*beam*max(0.,dot(n,L)),bark*sky*(.54+.43*n.z));
    }else{
        Botanical leafB=botanicsBranch(n,V,L,kind,sky,beam,slope);
        float relH=.5+.5*hit.z;
        vec3 bark=branchBark(int(kind),relH,-.4);
        Botanical barkB=Botanical(bark*beam*max(0.,dot(n,L)),bark*sky*(.54+.43*n.z));
        float wb=smoothstep(.18,.54,wood);
        nearB=Botanical(mix(leafB.beam,barkB.beam,wb),mix(leafB.sky,barkB.sky,wb));
    }
    float tint=2.*hit.detail.a;
    nearB=Botanical(nearB.beam*tint,nearB.sky*tint);
    if(w>=1.)
        return nearB;
    Botanical farB=botanicsAtlas(vec3(0.,0.,hit.z),V,L,kind,gradient,sky);
    return Botanical(mix(farB.beam,nearB.beam,w),mix(farB.sky,nearB.sky,w));
}

void main(){
    if(treeFade.x<1.||treeFade.y<1.){
        float ign=forestDither(gl_FragCoord.xy);
        if(ign>=treeFade.x||ign>=treeFade.y)discard;
    }
    float viewNoise=(boughPack.x&(1u<<20))==0u?forestDither(gl_FragCoord.xy+vec2(19.,31.)):0.;
    BoughHit hit=boughRead(boughSurface,boughDetail,viewNoise);
    gl_FragDepth=gl_FragCoord.z*min(1.,uintBitsToFloat(boughPack.y)/hit.factor);
    Botanical b=boughShadeSmooth(hit,normalize(-boughPosition),sun.xyz);
    color=forestLight(boughPosition*hit.factor,b.beam,b.sky);
}
