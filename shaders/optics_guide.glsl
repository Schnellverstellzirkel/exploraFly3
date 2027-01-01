#include "wearable.glsl"

// Compress only the unresolved highlight energy. The wide solar pass
// accounts separately for the part above this shoulder.
vec3 guideLight(vec3 rgb,float exposure) {
    vec3 e=max(vec3(0.),rgb*exposure);
    float lum=dot(e,weights);
    if(lum>10.)e*=(10.+4.*log2(1.+(lum-10.)*.25))/lum;
    return e;
}

#ifdef SENSOR_HISTORY
layout(binding=3,rgba16f) uniform writeonly image2D extract;
shared vec4 tile[256];
shared vec4 quad[64];

// When all guide taps lie at 2x2 quad centres, collect their samples
// before evicting this history tile. Match the FP16 history conversion,
// then integrate light in FP32. Every participating lane, including the
// unused edge of the final workgroup, reaches both barriers.
void extractGuide(vec3 light,float depth) {
    uint i=gl_LocalInvocationIndex;
    uvec2 pitch=uvec2(sensor.zw);
    vec2 rg=unpackHalf2x16(packHalf2x16(light.rg));
    vec2 bz=unpackHalf2x16(packHalf2x16(vec2(light.b,depth)));
    tile[i]=vec4(rg,bz.x,guideCoC(bz.y,sensor.x,1.,sensor.y));
    barrier();
    if(i<64u){
        // At higher source resolutions the same four quads are farther
        // apart. The guide and its optical footprint remain fixed.
        uvec2 p=(2u*uvec2(i&7u,i>>3u)+1u)*pitch-1u;
        if(all(lessThan(p,uvec2(16)))){
            uint j=p.x+16u*p.y;
            vec4 a=tile[j],b=tile[j+1u],c=tile[j+16u],d=tile[j+17u];
            vec3 rgb=.25*((a.rgb+b.rgb)+(c.rgb+d.rgb));
            quad[i]=vec4(guideLight(rgb,max(1e-5,taps.w)),max(max(a.w,b.w),max(c.w,d.w)));
        }
    }
    barrier();
    if(i<16u){
        uvec2 span=uvec2(4)/pitch;
        uvec2 p=uvec2(i&3u,i>>2u);
        ivec2 cell=ivec2(gl_WorkGroupID.xy*span+p);
        if(all(lessThan(p,span))&&all(lessThan(cell,imageSize(extract)))){
            uint j=2u*p.x+16u*p.y;
            vec4 a=quad[j],b=quad[j+1u],c=quad[j+8u],d=quad[j+9u];
            imageStore(extract,cell,vec4(.25*(a.rgb+b.rgb+c.rgb+d.rgb),
                                         max(max(a.w,b.w),max(c.w,d.w))));
        }
    }
}
#endif
