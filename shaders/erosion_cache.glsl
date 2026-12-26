#ifndef EXPLORA_EROSION_CACHE_GLSL
#define EXPLORA_EROSION_CACHE_GLSL
#include "erosion.glsl"

// Four nested square fields with fixed dyadic pitch share one portable
// RGBA8 display image. World sample addresses wrap independently per scale.
vec2 erosionEncode(vec3 n) {
    return (n.xy*(127.*inversesqrt(1.+n.z))+128.)/255.;
}
vec3 erosionDecode(vec2 code) {
    vec2 p=(code*255.-128.)/127.;
    float z=1.-dot(p,p);
    return vec3(p*sqrt(1.+z),z);
}

float erosionLevel(GridFrame grid,float side,float d,float pitch2) {
    // Reserve half a cell for the grid anchor and a full texel for the
    // filter. Select a coarser level at a grazing projected footprint.
    float extent=max(d+.5*grid.eye.w,64.*sqrt(pitch2));
    return max(0.,log2(extent*64./(grid.eye.w*(.5*side-1.))));
}
float erosionWeight(float level,float pitch2) {
    return (1.-smoothstep(.75,3.,sqrt(pitch2)))*(1.-smoothstep(3.,4.,level));
}
vec2 erosionRing(sampler2DArray atlas,GridFrame grid,vec2 rel,int ring,float side) {
    float scale=float(32>>ring)/side;
    vec2 uv=fract(grid.anchor.xy*scale)+rel*scale+.5/side;
    vec4 packed=textureLod(atlas,vec3(uv,ring>>1),0.);
    return (ring&1)==0?packed.rg:packed.ba;
}
vec3 erosionCached(sampler2DArray atlas,GridFrame grid,vec3 point,
                   vec2 broad,vec3 macro,vec3 material,float pitch2) {
    float side=float(textureSize(atlas,0).x);
    float level=erosionLevel(grid,side,length(point),pitch2);
    float weight=erosionWeight(level,pitch2);
    if(weight<=0.)return material;
    vec2 rel=(point.xy+grid.eye.xy)/grid.eye.w;
    int first=int(level);
    vec2 a=erosionRing(atlas,grid,rel,first,side);
    if(level>0. && first<3) {
        vec2 b=erosionRing(atlas,grid,rel,first+1,side);
        a=mix(a,b,smoothstep(0.,1.,fract(level)));
    }
    return erosionRotate(material,macro,erosionDecode(mix(broad,a,weight)));
}
#endif
