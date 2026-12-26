#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "traveler.inc"
layout(location=0) in vec3 local;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 tex;
layout(location=3) flat in int part;
layout(location=0) out vec4 hdr;

vec3 finishPart(vec3 n,vec3 v,vec3 light){
    float facing=abs(dot(v,n));
    float high=smoothstep(-.13,.14,local.z);
    if(part==Gasket){
        float bevel=1.-tex.y;
        float ridge=exp2(-abs(tex.y-.31)*37.);
        vec3 lip=mix(vec3(.00038,.00074,.00092),vec3(.008,.015,.025),high);
        return lip*(.65+.74*bevel+.45*ridge)+high*vec3(.021,.048,.104)*pow(bevel,6.);
    }
    if(part==FrameLiner){
        vec3 vinyl=mix(vec3(.141,.167,.18),vec3(.205,.233,.236),high);
        float edge=smoothstep(0.,.042,tex.y);
        float returnLip=smoothstep(.04,.10,tex.y)*(1.-smoothstep(.10,.18,tex.y));
        return vinyl*(.72+.28*edge+.069*returnLip+.037*(1.-facing));
    }
    if(part==Reveal){
        return mix(vec3(.046,.075,.103),vec3(.254,.397,.462),
                   smoothstep(.08,.38,tex.y))*(1.-.33*tex.y);
    }
    if(part==PadStitch || part==PadPiping){
        float band=part==PadStitch?.81+.19*smoothstep(0.,.76,tex.y):1.-.10*tex.y;
        return vec3(.228,.255,.261)*band;
    }
    if(part==Headliner){
        return vec3(.158,.159,.138)*((.56+.44*smoothstep(.0,.07,tex.y))*(.67+.33*smoothstep(.10,.39,tex.x)));
    }
    vec3 h=normalize(v+light);
    if(part==Fastener){
        float r=tex.y;
        vec2 uv=r*vec2(cos(6.283185*tex.x),sin(6.283185*tex.x));
        float hole=1.-smoothstep(.04,.12,min(abs(uv.x),abs(uv.y)));
        float slot=hole*(1.-smoothstep(.21,.41,r));
        float surface=.025+.085*smoothstep(.79,.98,r)+.055*(1.-smoothstep(.42,.64,r));
        surface+=.38*max(0.,-uv.y)*exp2(-abs(r-.76)*22.);
        float spec=pow(max(0.,dot(n,h)),32.);
        return vec3(.94,1.,1.02)*(surface+spec*.6)*(1.-slot*.75);
    }
    return vec3(.027,.051,.098)+vec3(.087)*pow(max(0.,dot(n,h)),13.);
}

void main(){
    vec3 v=normalize(pilot()-local);
    vec3 n=normalize(normal);
    vec3 l=sunlight.xyz*cabinAxes();
    hdr=vec4(sceneScale*finishPart(n,v,l),-1./gl_FragCoord.w);
}
