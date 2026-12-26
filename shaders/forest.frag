#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "bough_atlas.glsl"
layout(binding=10) uniform sampler2D boughSurface;
layout(binding=11) uniform sampler2D boughDetail;
layout(location=5) flat in vec2 treeFade;
layout(location=0) out vec4 color;
layout(depth_less) out float gl_FragDepth;

// Blend seamlessly across the atlas/detailed-branch transition instead of
// switching sharply at boughTile.w == 0.5. Harmonize bark beam lighting with
// the 3D branch shader (boughs.vert).
Botanical boughShadeSmooth(BoughHit hit,vec3 worldV,vec3 worldL){
    mat2 yaw=mat2(boughTree.xy,vec2(-boughTree.y,boughTree.x));
    vec3 V=vec3(worldV.xy*yaw,worldV.z);
    vec3 L=vec3(worldL.xy*yaw,worldL.z);
    uint kind=uint(boughTile.z);
    vec2 gradient=2.*hit.surface.xy-1.;
    float sky=hit.surface.z;
    float w=smoothstep(0.,1.,boughTile.w);
    if(w<=0.)
        return botanicsAtlas(vec3(0.,0.,hit.z),V,L,kind,gradient,sky);
    vec3 g=vec3(gradient,2.*hit.detail.x-1.);
    float slope=max(1e-4,length(g));
    vec3 n=g/slope;
    vec3 S=branchRay(L,kind,boughTree.z,boughTree.w);
    S.z=S.z*S.z*S.z-.25;
    float beam=clamp(sky+dot(g,S),0.,1.);
    Botanical nearB;
    if(hit.detail.z>.36){
        vec3 bark=branchBark(int(kind),.5+.5*hit.z,hit.detail.z>.72?-.8:-.4);
        nearB=Botanical(bark*beam*max(0.,dot(n,L)),bark*sky*(.54+.43*n.z));
    }else{
        nearB=botanicsBranch(n,V,L,kind,sky,beam,slope);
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
    BoughHit hit=boughRead(boughSurface,boughDetail);
    gl_FragDepth=gl_FragCoord.z*min(1.,boughNearFactor(boughTile.w,boughView.w)/hit.factor);
    Botanical b=boughShadeSmooth(hit,normalize(-boughPosition),sun.xyz);
    color=forestLight(boughPosition*hit.factor,b.beam,b.sky);
}
