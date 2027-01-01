#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "foliage.glsl"
#include "botanics.glsl"

layout(binding=9) uniform sampler2D sections;
layout(location=0) in vec3 worldNormal;
layout(location=1) in vec3 toEye;
layout(location=2) in vec4 details;
layout(location=3) in vec4 visibility;
layout(location=4) flat in uint kind;
layout(location=5) flat in uvec3 boundary;
layout(location=6) in vec2 variation;
layout(location=7) flat in vec3 leafGain;
layout(location=0) out vec4 color;

void main(){
    float vein=abs(details.x);
    float pitch=max(fwidth(details.x),.0001);
    vec3 V=normalize(toEye);
    vec3 n=normalize(worldNormal);
    bool section=kind>=3u;
    uint species=section?kind-3u:kind;
    float light=details.z;
    vec3 L=sun.xyz;
    if(section){
        vec4 mask=texture(sections,details.xy);
        if(mask.a<.5)discard;
        // Reconstruct the visible generator on the cylinder. The map
        // stores its tangent, averaged with coverage weights at each mip.
        vec2 tilt=mask.rg*2.-1.;
        vec3 axis=vec3(tilt,sqrt(max(0.,1.-dot(tilt,tilt))));
        light=mask.b*2.;
        L=n;
        n=V-axis*dot(V,axis);
        n*=inversesqrt(max(1.e-10,dot(n,n)));
    }else if(dot(V,n)<0.)n=-n;
    float mu=dot(n,L);
    vec3 r,t;
    botanicalMaterial(species,r,t);
    float sunAccess=visibility.w;
    float skyAccess=visibility.z;
    if(section){
        sunAccess*=.63;
        skyAccess*=.65;
    }
    float gloss=0.;
    if(light<0.){
        vec3 wood=species==2u?vec3(.118,.067,.034)
                 :species==1u?vec3(.1975,.1369,.0858):vec3(.2127,.1281,.0709);
        r=wood*abs(light);
        t=vec3(0.);
    }else{
        // The needle and woody spectra are per-surface measurements.
        // Aggregated shoots use botanicalMaterial through the parent.
        if(species<2u){
            r=species==1u?vec3(.0844,.1116,.0672):vec3(.0865,.1160,.0609);
            t=species==1u?vec3(.0536,.0825,.0188):vec3(.0483,.1031,.0082);
        }
        float center=species==2u?max(0.,1.-vein/max(.043,pitch))*.043/max(.043,pitch):0.;
        vec3 pigment=leafGain*vec3(1.+details.w,1.,1.-.53*details.w)*(light*visibility.y);
        r*=pigment*(1.+.21*center);t*=pigment*(1.-.59*center);
        vec3 H=normalize(V+L);
        float nh=max(0.,dot(H,n));
        float a2=species==2u?.068:section?.24:mix(.075,.24,min(1.,pitch*.5));
        float q=1.+nh*nh*(a2-1.);
        float nv=abs(dot(V,n));
        float F=.031+.969*pow(max(0.,1.-dot(V,H)),5.);
        float k=.5*sqrt(a2);
        // GGX, multiplied by pi and the incident cosine.
        gloss=F*.25*a2*max(0.,mu)/(q*q*max(.0001,(k+nv*(1.-k))*(k+max(0.,mu)*(1.-k))));
    }
    vec3 directTerm=(r*max(0.,mu)+t*max(0.,-mu)+vec3(gloss))*sunAccess;
    vec3 ambientTerm=(.5*(r+t)+.5*(section?0.:n.z)*(r-t))*skyAccess;
    if(visibility.x>=1.){
        color=vec4(packFoliage(directTerm),packFoliage(ambientTerm));
        return;
    }
    vec2 blue=unpackHalf2x16(boundary.z);
    vec3 transfer=leafGain*(1.25*visibility.y*abs(light))*vec3(1.+details.w,1.,1.-.54*details.w);
    vec3 previousBeam=vec3(unpackHalf2x16(boundary.x),blue.x)*transfer*variation.x;
    vec3 previousSky=vec3(unpackHalf2x16(boundary.y),blue.y)*transfer*variation.y;
    vec3 beam=mix(sqrt(max(vec3(0.),previousBeam)),sqrt(max(vec3(0.),directTerm)),visibility.x);
    vec3 dome=mix(sqrt(max(vec3(0.),previousSky)),sqrt(max(vec3(0.),ambientTerm)),visibility.x);
    color=vec4(packFoliage(beam*beam),packFoliage(dome*dome));
}
