#include "lanes.glsl"

// Integrate the periodic paint mask over the longitudinal filter width.
// Whole periods cancel, including for fences thinner than one pixel.
float laneDash(float metres,float width,float period,float fraction) {
    vec2 x=(metres+vec2(.5,-.5)*width)/period;
    vec2 v=floor(x)*fraction+min(fract(x),vec2(fraction));
    return clamp((v.x-v.y)*period/width,0.,1.);
}

// Input pixel scale is d*2*tan(vfov/2)/height before grazing-angle inflation.
// Shading happens on the actual terrain hit. Near details, the two angular
// derivatives carry a full anisotropic footprint, including camera bank.
float laneSurface(int region,vec2 p,vec3 point,vec3 macro,float pixelScale,float snow,
                  inout vec3 albedo,inout vec3 normal) {
    uint header=laneHeader(region,p);
    if(header==0u)return 0.;
    vec2 q=mod(p,32.);
    uvec2 segment;
    float gap=laneNearest(header,q,false,segment);
    if(gap>=6.6)return 0.;
    vec4 ab=laneEnds(segment);
    vec2 t=normalize(ab.zw-ab.xy);
    vec2 across=vec2(-t.y,t.x);
    vec3 ray=normalize(point);
#ifdef MIRRORED
    Lens camera=mirrorLens;
#else
    Lens camera=lens;
#endif
    float scale=pixelScale*max(.001,dot(ray,camera.forward.xyz));
    vec2 alongRay=ray.xy/max(.025,-dot(ray,macro));
    vec2 dx=scale*(camera.right.xy+alongRay*dot(camera.right.xyz,macro));
    vec2 dy=scale*(camera.up.xy+alongRay*dot(camera.up.xyz,macro));
    vec2 spans=abs(vec2(dot(across,dx),dot(across,dy)));
    LaneFilter filterBox=laneFilter(spans);
    if(gap>filterBox.halfSpan+.56)return 0.;
    float radius=laneRadius(segment);
    float d=radius+gap;
    uint kind=laneKind(segment);
    float contribution=(1.-smoothstep(8.,20.,spans.x+spans.y))*(1.-snow);
    float jagged=0.;
    float gravel=1.;
#ifndef MIRRORED
    if(pixelScale<1.6) {
        float grit=landNoise(p*1.72)-.5;
        float wear=landNoise(p*.24)-.5;
        grit*=1.-smoothstep(.15,.55,pixelScale);
        wear*=1.-smoothstep(.4,1.6,pixelScale);
        jagged=(wear+.6*grit)*(kind<=2u||kind>=6u?.27:.038);
        gravel+=.14*wear+.23*grit;
        if(pixelScale<.14)gravel+=.30*(landNoise(p*7.7)-.5)*(1.-smoothstep(.03,.14,pixelScale));
    }
#endif
    float core=laneStrip(filterBox,d,radius+jagged);
    float alpha=core;
    vec3 tint;
    if(kind>=6u) {
        // Stream renderers may supply a shallower, partly aerated surface.
        float grade=clamp(abs(dot(macro.xy,t)),0.,1.);
        float froth=smoothstep(.04,.40,grade);
        tint=mix(clamp(albedo,vec3(.045),vec3(.195))*vec3(.43,.64,.70),
                 vec3(.43,.51,.56),froth*.74);
    } else if(kind<=2u) {
        // Compacted wheel strips let a grassy strip show through between
        // them. Integrate both borders before compositing at altitude.
        float wheel=laneStrip(filterBox,d,.76*radius)-laneStrip(filterBox,d,.37*radius);
        if(kind==0u) {
            tint=vec3(.176,.15,.107);
            alpha*=.72;
        } else if(kind==1u) {
            tint=vec3(.226,.193,.143);
            alpha=.40*core+.60*min(core,wheel);
        } else {
            tint=vec3(.221,.206,.177);
            alpha=.86*core+.14*min(core,wheel);
        }
    } else {
        float verge=laneStrip(filterBox,d,radius+.34);
        alpha=verge;
        float asphalt=core/max(.0001,verge);
        tint=mix(vec3(.182,.162,.126),vec3(.112,.111,.106),asphalt);
#ifndef MIRRORED
        if(kind==5u&&core>0.) {
            float phase=float((segment.y>>22u)&511u)*(12./512.)+dot(q-ab.xy,t);
            float span=max(.01,abs(dot(dx,t))+abs(dot(dy,t)));
            bool two=radius>=3.;
            float edge=laneStrip(filterBox,d,radius-.20)-laneStrip(filterBox,d,radius-.30);
            edge*=two?1.:laneDash(phase,span,4.,.5);
            float centre=two?laneStrip(filterBox,d,.05)*laneDash(phase,span,12.,.75):0.;
            tint+=(vec3(.47,.47,.45)*edge+vec3(.50,.29,.018)*centre)/max(.0001,verge);
        }
#endif
    }
    alpha=clamp(alpha*contribution,0.,1.);
    albedo=mix(albedo,tint*gravel,alpha);
    normal=normalize(mix(normal,macro,alpha*(kind>=3u?.88:.51)));
    return alpha;
}
