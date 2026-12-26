#ifndef EXPLORA_EROSION_FILTER_GLSL
#define EXPLORA_EROSION_FILTER_GLSL
#include "erosion_cache.glsl"

// The depth part of a projected pixel differential is radial on the XY
// plane. Its two axes are parallel and combine by adding their variances.
// At a silhouette use the smaller secant on each side of the pixel.
vec2 erosionSpread(sampler2D depth,vec4 nw,ivec2 pixel,vec2 pitch,vec2 p) {
    vec2 back=abs(nw.xz-nw.yy);
    float z=nw.y;
    if(z<=0.||dot(p,p)*dot(back,back)<=.09*z*z)return vec2(0.);
    vec2 front=abs(textureGather(depth,(vec2(pixel)+1.)*pitch,0).zx-nw.yy);
    return p*(length(min(front,back))/z);
}

vec2 erosionSweep(sampler2DArray atlas,GridFrame grid,vec2 rel,int ring,
                  float side,vec2 offset,bool stretched) {
    vec2 a=erosionRing(atlas,grid,rel-offset,ring,side);
    if(!stretched)return a;
    return .5*(a+erosionRing(atlas,grid,rel+offset,ring,side));
}

vec3 erosionFiltered(sampler2DArray atlas,GridFrame grid,vec3 point,
                     vec2 broad,vec3 macro,vec3 material,float pitch,vec2 spread) {
    float side=float(textureSize(atlas,0).x);
    float stretch=length(spread);
    float k=.2886751346*smoothstep(.3,.75,stretch);
    // Expand the ring selection to include both probes. The 1/sqrt(12)
    // offset matches the second moment of the projected pixel interval.
    float level=erosionLevel(grid,side,length(point)+k*stretch,pitch*pitch);
    float weight=erosionWeight(level,pitch*pitch)*(1.-smoothstep(6.,12.,stretch));
    if(weight<=0.)return material;
    vec2 rel=(point.xy+grid.eye.xy)/grid.eye.w;
    vec2 offset=spread*(k/grid.eye.w);
    int first=int(level);
    vec2 a=erosionSweep(atlas,grid,rel,first,side,offset,k>0.);
    if(level>0. && first<3) {
        vec2 b=erosionSweep(atlas,grid,rel,first+1,side,offset,k>0.);
        a=mix(a,b,smoothstep(0.,1.,fract(level)));
    }
    return erosionRotate(material,macro,erosionDecode(mix(broad,a,weight)));
}
#endif
