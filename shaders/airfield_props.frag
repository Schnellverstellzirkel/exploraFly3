#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "approach_optics.glsl"
#include "blade.glsl"
layout(location=0) in vec3 worldPos;
layout(location=1) in vec3 worldRel;
layout(location=2) in vec3 worldNormal;
layout(location=3) in vec4 coords;
layout(location=4) flat in int part;
layout(location=5) noperspective in vec2 scan;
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
    }else if(part==4){
        // Multi-lobe Texas Hill Country live-oak & juniper crown (band-limited leaf clump shading).
        float fp=max(.02,length(fwidth(worldPos.xy)));
        float f1=inversesqrt(1.+2.5*fp*fp*.55);
        float f2=inversesqrt(1.+2.5*fp*fp*3.2);
        float clump=(vnoise(rot37*worldPos.xy*.48+worldPos.z*.35+h*13.1)-.5)*f1
                   +(vnoise(rotN41*worldPos.xy*1.45-worldPos.z*.85)-.5)*.65*f2;
        vec3 darkLeaf=vec3(.048,.076,.038);
        vec3 warmOlive=vec3(.108,.142,.068);
        vec3 leafBase=mix(darkLeaf,warmOlive,clamp(.22+.65*h+.45*clump,0.,1.));
        // Wrapped canopy diffuse + warm sun-facing crown translucency + deep under-crown AO.
        float wrapSun=clamp((dot(n,l)+.32)/1.32,0.,1.);
        float crownTop=smoothstep(.15,.95,ao);
        float rimLit=pow(1.-ndv,2.5)*max(0.,dot(dir,l))*.14*crownTop;
        vec3 skyFill=vec3(.34,.44,.52)*(.42+.58*crownTop);
        vec3 sunFill=vec3(.88,.92,.82)*wrapSun*(.28+.72*crownTop);
        col=leafBase*(skyFill+sunFill)+vec3(.14,.18,.09)*rimLit;
    }else if(part==5){
        // Shaded live-oak trunk / under-crown bark cavity.
        vec3 bark=vec3(.052,.048,.040)*(.75+.35*ao);
        col=bark*(vec3(.38,.44,.50)+vec3(.55,.58,.52)*ndl);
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

    col=aerialPerspective(col,dir,dist);

    // Exact propeller-blade occlusion & acrylic windshield scatter matching approach.comp!
    vec3 cabinRay=dir*cabinAxes();
    float coverage=blade(pilot(),cabinRay,scan);
    float outZ=1./max(1e-5,gl_FragCoord.w);
    if(coverage>0.){
        vec3 bladeCol=vec3(.074,.102,.126)+vec3(.012,.016,.020)*clamp(-cabinRay.z*.8+.4,0.,1.);
        col=mix(col,bladeCol,coverage);
        outZ=0.;
    }
    col=windshieldScatter(dir,cabinRay,col);
    hdr=vec4(col*sceneScale,outZ);
}
