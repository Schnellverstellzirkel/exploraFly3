#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "bough_atlas.glsl"
layout(binding=10) uniform sampler2DArray boughSurface;
layout(binding=11) uniform sampler2DArray boughDetail;
layout(location=3) flat in uvec4 treeEnv;
layout(location=0) out vec4 color;
layout(depth_less) out float gl_FragDepth;

// Blend seamlessly across the far-atlas / near-octahedral shading transition and
// across the leaf/bark boundary for zero mid-range luminance or color pops.
Botanical boughShadeSmooth(BoughHit hit,vec3 V,mat2 yaw,vec2 rh,float w){
    vec3 L=vec3(sun.xy*yaw,sun.z);
    uint kind=(boughPack.x>>18)&3u;
    vec2 gradient=2.*hit.surface.xy-1.;
    float sky=hit.surface.z;
    if(w<=0.)
        return botanicsAtlas(vec3(0.,0.,hit.z),V,L,kind,gradient,sky);
    vec3 g=vec3(gradient,2.*hit.detail.x-1.);
    float slope=max(1e-4,length(g));
    vec3 n=g/slope;
    vec3 S=branchRay(L,kind,rh.x,rh.y);
    S.z=S.z*S.z*S.z-.25;
    float beam=clamp(sky+dot(g,S),0.,1.);
    Botanical nearB;
    float wood=hit.detail.z;
    if(wood<.54){
        nearB=botanicsBranch(n,V,L,kind,sky,beam,slope);
    }
    if(wood>.18){
        float relH=.5+.5*hit.z;
        vec3 bark=branchBark(int(kind),relH,-.4);
        if(wood>=.54){
            vec3 barkStem=branchBark(int(kind),relH,-.8);
            bark=mix(bark,barkStem,smoothstep(.56,.86,wood));
            nearB=Botanical(bark*beam*max(0.,dot(n,L)),bark*sky*(.54+.43*n.z));
        }else{
            Botanical barkB=Botanical(bark*beam*max(0.,dot(n,L)),bark*sky*(.54+.43*n.z));
            float wb=smoothstep(.18,.54,wood);
            nearB=Botanical(mix(nearB.beam,barkB.beam,wb),mix(nearB.sky,barkB.sky,wb));
        }
    }
    float tint=2.*hit.detail.a;
    nearB=Botanical(nearB.beam*tint,nearB.sky*tint);
    if(w>=1.)
        return nearB;
    Botanical farB=botanicsAtlas(vec3(0.,0.,hit.z),V,L,kind,gradient,sky);
    return Botanical(mix(farB.beam,nearB.beam,w),mix(farB.sky,nearB.sky,w));
}

void main(){
    vec4 trFade=unpackUnorm4x8(treeEnv.x);
    vec4 wcf=unpackUnorm4x8(boughPack.y);
    if(trFade.w<1.||wcf.w<1.){
        float ign=forestDither(gl_FragCoord.xy);
        if(ign>=trFade.w||ign>=wcf.w)discard;
    }
    float viewNoise=(boughPack.x&(1u<<20))==0u?forestDither(gl_FragCoord.xy+vec2(19.,31.)):0.;
    BoughHit hit=boughRead(boughSurface,boughDetail,viewNoise);
    gl_FragDepth=gl_FragCoord.z*min(1.,boughEye.w/hit.factor);

    // Reconstruct yaw-space view vector and world-relative hit position directly from
    // crown coordinates (q - e) * scale (zero smooth boughPosition interpolator needed!).
    vec2 rh=unpackHalf2x16(boughPack.w);
    vec3 scale=vec3(rh.x,rh.x,rh.y*.5);
    vec3 localPos=(boughCrown.xyz-boughEye.xyz)*scale;
    vec2 axis=unpackSnorm2x16(boughPack.z);
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    Botanical b=boughShadeSmooth(hit,normalize(-localPos),yaw,rh,wcf.z);

    vec2 ambRG=unpackHalf2x16(treeEnv.y);
    vec2 ambBScR=unpackHalf2x16(treeEnv.z);
    vec2 scGB=unpackHalf2x16(treeEnv.w);
    vec3 ambTr=vec3(ambRG,ambBScR.x);
    vec3 inscatter=vec3(ambBScR.y,scGB);
    vec3 dirTr=direct.rgb*(.318309886*boughCrown.w)*trFade.rgb;
    vec3 pos=vec3(yaw*localPos.xy,localPos.z)*hit.factor;
    vec3 light=inscatter+dirTr*b.beam+ambTr*b.sky;
    float axial=dot(lens.forward.xyz,pos);
    if(weather.w>0.){
        float h=grid.eye.z+pos.z+dropAt(pos.xy);
        if(grid.eye.z>=weather.z||h>=weather.z){
            float d=length(pos);
            float hitD=d;
            cloudView(gl_FragCoord.xy*pixel.xy,pos/d,light,hitD);
            axial*=hitD/d;
        }
    }
    color=vec4(light,min(65000.,axial));
}
