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
#include "traveler_glass.glsl"
#include "blade.glsl"
#include "abrasion.glsl"
layout(binding=5) uniform sampler2D paneMarks;

vec3 windshieldScatter(vec3 worldRay, vec3 cabinRay, vec3 radiance, float pixelWidth) {
    float mu=clamp(dot(worldRay,sunlight.xyz),-1.,1.);
    Pane p=curvedScreen(pilot(),cabinRay,pixelWidth,.55,.72,.44,.32);
    float transmission=paneTransmission(p.cosine);
    float film=1.-.42*p.side;
    AirColumn veil=paneVeil(mu,film,vec3(.0502,.0698,.1018),
                            vec3(.2624,.3548,.2847),vec3(.125,.222,.224));
    vec3 passing=transmit(veil,radiance*transmission);
    vec3 lamp=sunlight.xyz*cabinAxes();
    float paneMix=0.;
    if(cabinRay.x<-.14){
        // The soft transition lies behind the moulding. Project the
        // physical dividing line from the moving eye.
        vec3 divide=vec3(-1.,-.46,.72);
        float rate=max(.10,dot(cabinRay,portNormal));
        float region=dot(divide,pilot()+cabinRay*dot(portBend-pilot(),portNormal)/rate);
        paneMix=smoothstep(-.003,.032,region);
        if(paneMix>0.){
            Pane side=flatScreen(pilot(),cabinRay,pixelWidth,portBend,
                                 portNormal,portRight,portUp);
            float glimmer=rolledEdgeLight(side,lamp);
            // Effective contrast through forward glare, with clear
            // transmission restored when the sun moves off axis.
            float glare=forwardLobe(mu,4.5);
            float tint=exp2(-(.14+1.93*glare)/max(.3,side.cosine));
            vec3 coated=radiance*(paneTransmission(side.cosine)*tint)
                       +.20*veil.inscatter+glare*vec3(.435,.365,.424)
                       +glimmer*vec3(2.35,4.85,4.98);
            passing=mix(passing,coated,paneMix);
            p.uv=mix(p.uv,side.uv,paneMix);
            p.footprint=mix(p.footprint,side.footprint,paneMix);
        }
    }
    if(mu>.62) {
        vec3 change=lamp-cabinRay;
        // Dual of the chart on the raked sheet. Its along-height tangent
        // changes at the shoulder where the side window meets the bow.
        vec2 q=vec2(change.x-.88*p.uv.x*change.y,
                    (change.z-.72*change.y)*.811534);
        q=mix(q,vec2(-sign(p.uv.x)*change.y,change.z),p.side);
        q=mix(q,vec2(dot(change,portRight),dot(change,portUp)),paneMix);
        // Finite entrance pupil focused outside the cabin.
        float cone=sqrt(p.footprint*p.footprint+1.3e-6);
        Abrasion marks=abrasion(paneMarks,p.uv,cone,q);
        float beam=forwardLobe(mu,18.)*film*smoothstep(.62,.8,mu);
        float direct=beam*(24.*marks.glint+17.*marks.dust+.45*marks.area);
        passing+=vec3(.98,1.,1.)*direct;
    }
    return passing;
}

// Both rasterized objects and the landscape see the same rotor in front of
// the world and behind the windshield. Mark the blade as non-reprojectable.
vec4 throughCabin(vec3 dir, vec2 scan, vec3 radiance, float z, float pixelWidth){
    if(sunlight.w<.5)return vec4(sceneScale*radiance,z);
    vec3 cr=dir*cabinAxes();
    float coverage=blade(pilot(),cr,scan,pixelWidth);
    if(coverage>0.){
        vec3 back=vec3(.023,.037,.0567)+vec3(.007,.009,.012)*clamp(-cr.z*.8+.4,0.,1.);
        radiance=mix(radiance,back,coverage);
        z=0.;
    }
    return vec4(sceneScale*windshieldScatter(dir,cr,radiance,pixelWidth),z);
}
#endif
