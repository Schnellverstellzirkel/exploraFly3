#include "stem.glsl"
// Blend seamlessly across the far-atlas / near-octahedral shading transition and
// across the leaf/bark boundary for zero mid-range luminance or color pops.
Botanical boughShadeSmooth(BoughHit hit,vec3 V,mat2 yaw,vec2 rh,float w,vec3 solar,int barkKind){
    vec3 L=vec3(solar.xy*yaw,solar.z);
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
        vec3 bark=branchBark(barkKind,relH,-.4);
        if(wood>=.54){
            vec3 barkStem=branchBark(barkKind,relH,-.8);
            float radius=stemVariantRadius(rh.x,(boughPack.x>>21)&3u);
            barkStem*=stemBark(uint(barkKind),radius,relH);
            float stem=smoothstep(.54,.91,wood);
            bark=mix(bark,barkStem,stem);
            vec3 woodN=mix(n,vec3(2.*g.xy,0.),stem);
            float woodBeam=clamp(sky+g.z*(4./3.)*S.z,0.,1.);
            nearB=Botanical(bark*mix(beam,woodBeam,stem)*max(0.,dot(woodN,L)),
                            bark*sky*(.54+.43*woodN.z));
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
