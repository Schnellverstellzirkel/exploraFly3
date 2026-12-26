#version 460
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"
#include "sights.glsl"
#include "weathering.glsl"
layout(location=5) in float skyShift;

// Average unpolarised light AFTER the multiple internal reflections
// of the clear canopy sheet. Evaluate both faces at once, from either
// side. Surface roughness is independent of the thickness of the sheet.
vec2 sheet(float cosine,float index,float extinction){
    float eta2=index*index;
    float ct=sqrt(eta2-1.+cosine*cosine);
    vec2 k=vec2(1.,eta2)*cosine;
    vec2 r=(k-ct)/(k+ct);
    r*=r;
    float tau=exp(-extinction*index/ct);
    vec2 t=(1.-r)*(1.-r)*tau/(1.-r*r*tau*tau);
    return vec2(dot(r+r*tau*t,vec2(.5)),dot(t,vec2(.5)));
}
void main(){
    vec3 v=normalize(-relative);
    if(material==GLASS&&details.w>.5){
        vec3 fn=faceforward(normalize(normal),-v,normal);
        color=vec4(sightReflection(reflect(-v,fn)),sightReflectance(max(0.,dot(fn,v))));
        return;
    }
    bool inside=craft.origin.w>.5;
    if(inside==gl_FrontFacing)discard;
    vec3 n=normalize(normal)*(inside?-1.:1.);
    float nv=clamp(dot(n,v),0.,1.);
    bool front=material==WINDSCREEN;
    vec2 rt=sheet(nv,front?1.52:1.49,front?.044:.011);
    vec3 reflected=reflect(-v,n);
    // Perform long-latency texture reads BEFORE weathering ALU to keep VGPR occupancy maximal.
    vec3 reflection=environment(reflected,front?.054:.082);
    // The cockpit blocks sky lighting from below the sill. The interior
    // is still approximated by a diffuse bounce until local reflections.
    if(inside){
        float up=dot(reflected,craft.up.xyz);
        float opening=smoothstep(-.44,.09,up);
        reflection=mix(ambient.rgb*.032,reflection,opening);
    }
    float sunVis=visibility();
    // Trig-free algebraic metric canopy coordinates & frame-sill proximity.
    vec2 archXZ=vec2(localPos.x,max(.05,localPos.z-.95));
    vec2 glassUv=front
        ?vec2(localPos.x*1.15,localPos.y*.85+localPos.z*.72)
        :vec2(archXZ.x*inversesqrt(dot(archXZ,archXZ))*.62,localPos.y);
    float edgeDist=front
        ?(abs(localPos.x)<.156
            ?min(min(details.x,1.-details.x),min(details.y,1.-details.y))
            :min(min(details.x,details.y),max(0.,1.-details.x-details.y)))
        :min(min(details.x,1.-details.x)*1.12,min(details.y,1.-details.y)*1.32);
    // Perspex sliding hood carries dense chamois wipe swirls; laminated armoured glass
    // carries lighter swirls plus subtle concentric wiper-blade micro-arc wear.
    AcrylicImperfection acr=acrylicScratches(glassUv,v,sun.xyz,n,max(0.,edgeDist),front?.42:1.);
    float wiperArc=0.;
    float uvFp=max(1e-4,length(fwidth(details.xy)));
    if(front&&abs(localPos.x)<.156){
        // Aperiodic hash-jittered wiper-blade rubber grit micro-arcs pivoted from spindle.
        vec2 wp=details.xy-vec2(.62,1.08);
        float wr=length(wp);
        float arcBand=smoothstep(.26,.34,wr)*(1.-smoothstep(.84,.94,wr))*smoothstep(-.05,.45,-wp.y);
        float rS=wr*54.;
        vec2 rRnd=weatherHash2(vec2(floor(rS)*2.31,7.4));
        if(rRnd.y>.42){
            float dW=abs(fract(rS)-(.2+.6*rRnd.x));
            float wP=.024;
            float wE=max(wP,uvFp*54.*.9);
            float wGroove=(1.-smoothstep(0.,wE*1.5,dW))*(wP/wE);
            float sunFwd=max(0.,dot(-v,sun.xyz));
            wiperArc=arcBand*wGroove*(.25+.75*sunFwd*sunFwd);
        }
    }
    reflection=mix(reflection,ambient.rgb*.30,acr.roughDelta*1.25);
    vec3 glint=direct.rgb*max(0.,dot(n,sun.xyz))*sunVis*specular(n,v,vec3(.041),.13+acr.roughDelta*.5);
    // Velinov/Werner anisotropic wave-optical sunlit scratch & swirl glints + wiper arcs.
    vec3 scratchGlint=direct.rgb*sunVis*(acr.glintRGB*(inside?.62:.82)
                                        +vec3(wiperArc*(inside?.28:.35))
                                        +vec3(acr.forwardHaze*(inside?.18:.09)));
    // Sparkling backlit dust motes + sill perimeter dust patina + subsurface stress crazing.
    vec3 dustPatina=(direct.rgb*sunVis*(.085*acr.dust+.065*acr.edgePatina+.14*acr.crazing)
                    +ambient.rgb*(.024*acr.dust+.072*acr.edgePatina+.11*acr.crazing))*(inside?1.:.80);
    vec3 aeroGlaze=vec3(0.);
    float boost=clamp(craft.instruments.x,0.,1.);
    float drive=boost*boost*(3.-2.*boost);
    float alt=max(0.,craft.instruments.y);
    float tempRatio=clamp(1.-2.25577e-5*alt,.75,1.);
    float casMach=craft.engine.x*(.514444/(340.294*sqrt(tempRatio)));
    float mach=max(casMach,mix(.37,3.,drive));
    if(mach>.75){
        float rho=clamp(exp(-alt/8500.),.18,1.);
        float fres=pow5(1.-nv);
        float t=options.x;
        vec3 localN=transpose(bodyAxes())*n;
        float bow=pow(max(0.,localN.y),1.8);
        // Keep interior cockpit view clear while giving exterior glazing bow-shock & frost cues.
        float viewGain=inside?.22:1.;
        float vapor=exp(-pow((mach-1.02)/.24,2.))*rho*(.45+.55*sin(localPos.y*12.-t*54.));
        vec3 mist=vec3(.74,.84,.96)*vapor*(.28+.72*fres)*viewGain*.22;
        float heat=smoothstep(1.25,3.,mach)*rho;
        float shimmer=.88+.12*sin(localPos.y*24.+abs(localPos.x)*14.-t*64.);
        vec3 edgeGlow=mix(vec3(.35,.60,1.05),vec3(1.65,.62,.14),bow*smoothstep(1.8,3.,mach))
                      *heat*(fres*.68+bow*.42)*shimmer*viewGain*.42;
        aeroGlaze=mist+edgeGlow;
    }
    float alpha=1.-rt.y;
    float patinaAlpha=clamp(acr.edgePatina*.115+acr.crazing*.095+acr.dust*.028
                           +acr.glint*.022+wiperArc*.015,0.,.18);
    float outAlpha=clamp(alpha+patinaAlpha+min(.45,dot(aeroGlaze,vec3(.25))),alpha,1.);
    color=vec4((rt.x*reflection+glint+scratchGlint+dustPatina+aeroGlaze)/max(.001,outAlpha),outAlpha);
}
