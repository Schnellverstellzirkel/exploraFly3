#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "approach_optics.glsl"
layout(location=0) in vec3 worldPos;
layout(location=1) in vec3 worldRel;
layout(location=2) in vec3 worldNormal;
layout(location=3) in vec4 coords;
layout(location=4) flat in int part;
layout(location=0) out vec4 hdr;

void main(){
    vec3 n=normalize(worldNormal);
    float dist=length(worldRel);
    vec3 dir=worldRel/max(1e-4,dist);
    vec3 v=-dir;
    vec3 l=sunlight.xyz;
    float ndl=max(0.,dot(n,l));
    float ndv=max(0.,dot(n,v));
    float ao=clamp(coords.z,.12,1.);
    float h=coords.w;
    vec2 uv=coords.xy;

    vec3 col;
    if(part==0){
        // Corrugated metal Texas aviation hangar siding (band-limited standing ribs + grime).
        float fu=max(.01,length(fwidth(uv.x)));
        float rib=sin(uv.x*20.94)*inversesqrt(1.+12.*fu*fu);
        float panel=vnoise(uv*vec2(.35,.22)+h*17.3);
        vec3 paintCol=mix(vec3(.36,.39,.41),vec3(.64,.66,.65),smoothstep(.22,.88,h));
        paintCol*=(.90+.16*panel+.045*rib)*mix(.76,1.,ao);
        vec3 halfV=normalize(v+l);
        float spec=pow(max(0.,dot(n,halfV)),24.)*.18*ndl;
        col=paintCol*(vec3(.44,.53,.62)*(.70+.30*n.z)+vec3(.92,.96,.94)*ndl)+vec3(.88,.93,.98)*spec;
    }else if(part==1){
        // Galvanized standing-seam industrial hangar roof.
        float fu=max(.01,length(fwidth(uv.x)));
        float seam=sin(uv.x*10.47)*inversesqrt(1.+8.*fu*fu);
        float weath=vnoise(worldPos.xy*.09+h*11.7);
        vec3 roofCol=mix(vec3(.24,.27,.30),vec3(.52,.55,.57),smoothstep(.25,.85,h));
        roofCol*=(.88+.20*weath+.04*seam);
        vec3 halfV=normalize(v+l);
        float spec=pow(max(0.,dot(n,halfV)),18.)*.28*ndl;
        col=roofCol*(vec3(.50,.58,.66)+vec3(.95,.98,.95)*ndl)+vec3(.92,.96,1.)*spec;
    }else if(part==2){
        // Recessed dark charcoal sliding hangar bay doors (iconic horizon silhouette).
        float track=sin(uv.x*3.14159)*.05;
        vec3 doorCol=vec3(.075,.092,.112)*(1.+track)*mix(.65,1.,ao);
        col=doorCol*(vec3(.55,.65,.78)+vec3(.75,.80,.82)*ndl);
    }else if(part==3){
        // Dark steel fascia / eave gutter trim.
        vec3 trimCol=vec3(.11,.13,.15);
        col=trimCol*(vec3(.50,.60,.70)+vec3(.82,.86,.88)*ndl);
    }else{
        // Runway edge light stanchions & PAPI-4 lenses.
        if(h<.30){
            col=vec3(.58,.46,.08)*(vec3(.50,.58,.66)+vec3(.92,.95,.90)*ndl);
        }else if(h<.70){
            col=vec3(1.15,.18,.12);
        }else{
            col=vec3(1.10,1.06,.92);
        }
    }

    // Leave atmosphere, propeller and transmission to the nearest-hit pass.
    hdr=vec4(col,1.);
}
