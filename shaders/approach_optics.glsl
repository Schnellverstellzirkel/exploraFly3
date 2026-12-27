#ifndef APPROACH_OPTICS_GLSL
#define APPROACH_OPTICS_GLSL

// Common optical path for the terrain, sky and every rasterized exterior object.

float hash21(vec2 p){
    vec3 q=fract(vec3(p.xyx)*.1031);
    q+=dot(q,q.yzx+33.33);
    return fract((q.x+q.y)*q.z);
}

vec2 hash22(vec2 p){
    vec3 q=fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));
    q+=dot(q,q.yzx+33.33);
    return fract((q.xx+q.yz)*q.zy);
}

float vnoise(vec2 p){
    vec2 i=floor(p);
    vec2 f=fract(p);
    vec2 u=f*f*(3.-2.*f);
    float a=hash21(i);
    float b=hash21(i+vec2(1.,0.));
    float c=hash21(i+vec2(0.,1.));
    float d=hash21(i+vec2(1.,1.));
    return mix(mix(a,b,u.x),mix(c,d,u.x),u.y);
}

const mat2 rot37=mat2(.798636,.601815,-.601815,.798636);
const mat2 rotN41=mat2(.754710,-.656059,.656059,.754710);
const mat2 rot67=mat2(.390731,.920505,-.920505,.390731);

#include "airfield_light.glsl"
#include "windshield.glsl"
#include "blade.glsl"

vec3 windshieldScatter(vec3 worldRay, vec3 cabinRay, vec3 radiance, float pixelWidth) {
    float mu=clamp(dot(worldRay,sunlight.xyz),-1.,1.);
    Pane p=curvedScreen(pilot(),cabinRay,pixelWidth,.55,.72,.44,.32);
    float transmission=paneTransmission(p.cosine);
    float film=1.-.42*p.side;
    vec3 scatter=paneVeil(mu,film,vec3(.044,.052,.062),vec3(.125,.222,.224));
    return radiance*transmission+scatter;
}

// Both rasterized objects and the landscape see the same rotor in front of
// the world and behind the windshield. Mark the blade as non-reprojectable.
vec4 throughCabin(vec3 dir, vec2 scan, vec3 radiance, float z, float pixelWidth){
    vec3 cr=dir*cabinAxes();
    float coverage=blade(pilot(),cr,scan);
    if(coverage>0.){
        vec3 back=vec3(.061,.087,.110)+vec3(.010,.014,.017)*clamp(-cr.z*.8+.4,0.,1.);
        radiance=mix(radiance,back,coverage);
        z=0.;
    }
    return vec4(sceneScale*windshieldScatter(dir,cr,radiance,pixelWidth),z);
}
#endif
