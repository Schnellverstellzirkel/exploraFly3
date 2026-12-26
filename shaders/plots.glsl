#ifndef FLY_PLOTS_GLSL
#define FLY_PLOTS_GLSL
#include "plots_layout.glsl"
#ifdef MIRRORED
layout(binding=23) uniform sampler2D plotsAtlas;
#else
layout(binding=27) uniform sampler2D plotsAtlas;
#endif

// Premultiplied linear diffuse reflectance and the fraction of managed
// grass. xy is measured from the SW terrain node in metres. The lidar origin
// (E382000 N6846000) is 2800 m east and 1000 m north of this island centre.
vec4 sampleFarm(int region,vec2 xy,float footprint,float pitchSquared) {
#ifdef FLY_PLOTS_CONTROL
    // Benchmark control. Use the same pipeline layout with regional grass.
    return vec4(0.);
#else
    const vec2 origin=vec2(23280.,21480.);
    const vec2 west=vec2(plotWestW,plotWestH)*(.5*plotPitch);
    const vec2 east=vec2(plotEastW,plotEastH)*(.5*plotPitch);
    const vec2 westCentre=origin+vec2(plotWestX,plotWestY)*plotPitch+west;
    const vec2 eastCentre=origin+vec2(plotEastX,plotEastY)*plotPitch+east;
    const float gapCentre=origin.x+.5*plotPitch*(plotWestX+plotWestW+plotEastX);
    bool sw=xy.x<gapCentre;
    vec2 p=xy-(sw?westCentre:eastCentre);
    if(region!=OLDEN || footprint>=48. || any(greaterThan(abs(p),sw?west:east)))return vec4(0.);
    // The survey consists of two disjoint rectangles along the easting
    // axis. The larger one is packed at the left of the texture.
    const vec2 westAt=west+vec2(plotWestOffset*plotPitch,0.);
    const vec2 invSize=1./(vec2(plotWidth,plotHeight)*plotPitch);
    vec2 uv=(p+(sw?westAt:east))*invSize;
    float lod=.5*log2(clamp(pitchSquared*(1./(plotPitch*plotPitch)),1.,64.));
    vec4 s=textureLod(plotsAtlas,uv,lod);
    return vec4(.2*s.rgb,s.a)*(1.-smoothstep(16.,48.,footprint));
#endif
}

vec4 farmReflectance(int region,vec2 xy,float footprint,float cosine) {
    // The projected pixel has side lengths F*sqrt(c) and F/sqrt(c).
    // Match its average axis variance to a bilinear tent of pitch P
    // using P²/6 = F²(c + 1/c)/24. The caller clamps c away from zero.
    float pitchSquared=.25*footprint*footprint*(cosine+1./cosine);
    return sampleFarm(region,xy,footprint,pitchSquared);
}

vec4 farmReflectance(int region,vec2 xy,float footprint) {
    return sampleFarm(region,xy,footprint,footprint*footprint);
}
#endif
