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

#include "windscreen.glsl"
#include "traveler_wind.inc"
layout(binding=11) uniform sampler2D windshieldShape;

// Integrable surface coordinates in metres and the same chart's response
// to the tangential change in propagation direction.
vec2 windCoordinate(vec3 p,vec3 change,vec3 a,mat3 b,vec3 c) {
    vec3 curvature=b*p;
    float t=dot(c,p);
    float uv=dot(a+.5*curvature,p)+(t*t)*(t/3.);
    vec3 gradient=a+curvature+c*(t*t);
    return vec2(uv,dot(change,gradient));
}

Pane frontScreen(ScreenHit hit,vec3 d,vec3 lamp,float pitch,out vec2 q,out float vertical) {
    vec3 p=hit.position-chartCentre;
    float cosine=abs(dot(hit.normal,d));
    vec3 change=lamp-d;
    change-=hit.normal*dot(hit.normal,change);
    // The local meridian is cabin up projected onto the tangent plane.
    vertical=change.z*inversesqrt(max(.05,1.-hit.normal.z*hit.normal.z));
    vec2 u=windCoordinate(p,change,linearU,bendU,cubicU);
    vec2 v=windCoordinate(p,change,linearV,bendV,cubicV);
    q=vec2(u.y,v.y);
    return Pane(vec2(u.x,v.x),cosine,hit.distanceMetres*pitch/max(.16,cosine));
}

#include "traveler_screen.glsl"

vec3 windshieldScatter(vec3 worldRay,vec3 cabinRay,vec3 radiance,float pixelWidth,vec2 scan,
                       float depth) {
    float mu=clamp(dot(worldRay,sunlight.xyz),-1.,1.);
    vec3 lamp=sunlight.xyz*cabinAxes();
    vec3 eye=pilot();
    ScreenHit hit=screenHit(windshieldShape,eye,cabinRay);
    vec2 q;
    float vertical;
    Pane p=frontScreen(hit,cabinRay,lamp,pixelWidth,q,vertical);
    // Horizontal wear broadens vertical scatter. The angular term
    // 1 - mu is half the squared chord. Scale its vertical part by .36.
    float dz=lamp.z-cabinRay.z;
    float chord=max(0.,1.-mu-.32*dz*dz);
    float through=sheetThrough(p.cosine);
    float incidence=dot(hit.normal,lamp);
    float escape=through*max(0.,incidence);
    float halo;
    AirColumn veil=frontVeil(mu,chord,vertical,p.cosine,escape,halo);
    vec3 passing=transmit(veil,radiance*through);
    float edge=archScatter(hit,cabinRay,lamp,mu,p.footprint);

    float joint=0.;
    if(cabinRay.x<-.14){
        // Resolve the joint in cabin space behind the moulding.
        float rate=max(.10,dot(cabinRay,portNormal));
        vec3 impact=eye+cabinRay*(dot(portBend-eye,portNormal)/rate);
        // The post runs down to the sill below the curved arch.
        // Its lower separator passes through the midpoints of the
        // surveyed trim/flange and the two feet on the cabin wall.
        float arch=dot(vec3(-1.,-.46,.72),impact);
        float post=dot(vec3(-.77450,-.62701,-.08374),impact);
        joint=smoothstep(-.012,.022,max(arch,post));
        if(joint>0.){
            Pane side=flatScreen(eye,cabinRay,pixelWidth,portBend,portNormal,portRight,portUp);
            vec3 change=lamp-cabinRay;
            vec2 sideQ=vec2(dot(change,portRight),dot(change,portUp));
            passing=mix(passing,portLight(side,lamp,mu,sideQ,radiance),joint);
            if(joint>.5){
                p=side;
                q=sideQ;
            }
        }
    }
    if(cabinRay.x>.32){
        passing=starboardLight(eye,cabinRay,lamp,mu,pixelWidth,radiance,passing,p,q,joint);
    }
    // Each pane has its own metre chart. Fade wear across their joint
    // and account for light collected by the worn side returns.
    float exposed=smoothstep(.62,.8,mu)*(1.-4.*joint*(1.-joint));
    float beam=forwardLobe(1.-chord,18.)*(1.+.68*joint)*exposed;
    if(joint<.5){
        passing=frontWear(p,q,beam,edge,incidence,halo,passing);
        if(p.uv.y<-.13&&p.uv.x>.02)
            passing=lowerWear(p,q,hit.position,lamp,incidence,scan,passing,depth,pixelWidth);
    }
    if(mu>.62) {
        float cone=sqrt(p.footprint*p.footprint+1.4e-6+.64e-6*joint);
        Abrasion marks=abrasion(paneMarks,p.uv,cone,q);
        float direct=beam*((21.-6.*joint)*marks.glint+(13.-6.*joint)*marks.dust+.35*marks.area);
        passing*=1.-min(.27,marks.area+marks.dust)*joint*exposed;
        passing+=vec3(.98,1.,1.)*direct;
        passing+=vec3(.82,.99,.96)*edge*(1.-joint)*(.96+32.*min(.012,marks.area));
    }
    return passing;
}

// Both rasterized objects and the landscape see the same rotor in front of
// the world and behind the windshield. The short camera exposure can
// resolve an opaque blade. A translucent sweep in daylight still shows
// terrain whose depth we need for temporal reconstruction.
vec4 throughCabin(vec3 dir, vec2 scan, vec3 radiance, float z, float pixelWidth){
    if(sunlight.w<.5)return vec4(sceneScale*radiance,z);
    vec3 cr=dir*cabinAxes();
    // Negative signed distance identifies exterior aircraft skin. It sees
    // the glass but the propeller sits behind it along the viewing ray.
    vec3 point;
    float coverage=z>0.?blade(pilot(),cr,scan,pixelWidth,point):0.;
    if(coverage>0.){
        vec3 back=bladeFace(point);
        radiance=mix(radiance,back,coverage);
        if(lens.offset.w>=0.||coverage>=.5)z=0.;
    }
    vec3 passing=windshieldScatter(dir,cr,radiance,pixelWidth,scan,z);
    return vec4(sceneScale*passing,z);
}
#endif
