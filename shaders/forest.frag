#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "bough_atlas.glsl"
layout(binding=10) uniform sampler2DArray boughSurface;
layout(binding=11) uniform sampler2DArray boughDetail;
layout(location=3) flat in uvec4 treeEnv;
layout(location=0) out vec4 color;
#ifdef CROWN_COVERAGE
layout(location=0,index=1) out vec4 coverage;
#endif
layout(depth_less) out float gl_FragDepth;

#include "bough_radiance.glsl"
#include "crown_light.glsl"

void main(){
    vec4 trFade=unpackUnorm4x8(treeEnv.x);
    vec4 wcf=unpackUnorm4x8(boughPack.y);
    float fade=trFade.w;
#ifdef CROWN_COVERAGE
    // Past the mesh transition the background is a continuous stand.
    // Fade against its radiance instead of screening a perforated image.
    bool outer=(boughPack.y&0x80000000u)!=0u;
    if(outer)fade=min(1.,trFade.w*8.);
#endif
    if(fade<1.&&forestDither(gl_FragCoord.xy)>=fade)discard;
    float viewNoise=(boughPack.x&(1u<<20))==0u?forestDither(gl_FragCoord.xy+vec2(19.,31.)):0.;
    BoughHit hit=boughRead(boughSurface,boughDetail,viewNoise,true);
    gl_FragDepth=gl_FragCoord.z*min(1.,boughEye.w/hit.factor);

    // Reconstruct yaw-space view vector and world-relative hit position directly from
    // crown coordinates (q - e) * scale (zero smooth boughPosition interpolator needed!).
    vec2 rh=unpackHalf2x16(boughPack.w);
    vec3 scale=vec3(rh.x,rh.x,rh.y*.5);
    vec3 localPos=(boughCrown.xyz-boughEye.xyz)*scale;
    vec2 axis=unpackSnorm2x16(boughPack.z);
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    vec3 V=normalize(-localPos);
    Botanical b=boughShadeSmooth(hit,V,yaw,rh,wcf.z,sun.xyz,int((boughPack.x>>18)&3u));

    vec2 ambRG=unpackHalf2x16(treeEnv.y);
    vec2 ambBScR=unpackHalf2x16(treeEnv.z);
    vec2 scGB=unpackHalf2x16(treeEnv.w);
    vec3 ambTr=vec3(ambRG,ambBScR.x);
    vec3 inscatter=vec3(ambBScR.y,scGB);
    vec3 dirTr=direct.rgb*((.318309886/stemScale)*boughCrown.w)*trFade.rgb;
    vec3 pos=vec3(yaw*localPos.xy,localPos.z)*hit.factor;
    float relativeHeight=float(boughPack.x>>25)*(1./64.);
    float density=float((boughPack.y>>24)&127u)*(1./127.);
    crownLight(b,pos,rh,hit,density,relativeHeight,vec3(sun.xy*yaw,sun.z),V);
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
#ifdef CROWN_COVERAGE
    // Bound the weight winning depth to at least 1/8 of the silhouette.
    // For f<1/8 keep 8*f of the samples at weight 1/8, preserving the mean.
    coverage=vec4(hit.surface.a*(outer?max(.125,trFade.w):1.));
#endif
    color=vec4(light,min(65000.,axial));
}
