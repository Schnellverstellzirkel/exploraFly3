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
    vec3 outN=normalize(normal);
    vec3 n=outN*(inside?-1.:1.);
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
        reflection=mix(ambient.rgb*.045,reflection,opening);
    }
    // Thin transmissive Perspex receives direct sun on whichever face points sunward
    // (never self-occluded across the inward dome terminator!), while still receiving
    // true shadows from opaque canopy arches, fuselage, wings, clouds and mountains.
    vec3 sunFaceN=dot(outN,sun.xyz)>=0.?outN:-outN;
    vec3 shadowN=normalize(mix(sunFaceN,sun.xyz,.25));
    vec2 cell=gridPoint(grid,relative.xy);
    float sunVis=cloudLight(relative.xy,grid.eye.z+relative.z)
                *airLight(occlusion,cell,grid.eye.z+relative.z)
                *aircraftSun(aircraftMap,relative,shadowN);
    // Metric arc-length canopy coordinates + exact UV-aligned world tangent basis (T, B)
    // so concentric chamois swirls always align radially around the sun at every bank/pitch.
    vec2 archXZ=vec2(localPos.x,max(.05,localPos.z-1.02));
    vec2 glassUv=front
        ?vec2(localPos.x*1.15,localPos.y*.85+localPos.z*.72)
        :vec2(atan(archXZ.x,archXZ.y)*.56,localPos.y);
    vec3 tanB=normalize(craft.forward.xyz-outN*dot(outN,craft.forward.xyz));
    vec3 tanT=normalize(cross(tanB,outN));
    float edgeDist=front
        ?(abs(localPos.x)<.156
            ?min(min(details.x,1.-details.x),min(details.y,1.-details.y))
            :min(min(details.x,details.y),max(0.,1.-details.x-details.y)))
        :min(min(details.x,1.-details.x)*1.12,min(details.y,1.-details.y)*1.32);
    // Perspex sliding hood carries dense chamois wipe swirls; laminated armoured glass
    // carries lighter swirls plus subtle concentric wiper-blade micro-arc wear.
    AcrylicImperfection acr=acrylicScratches(glassUv,v,sun.xyz,outN,tanT,tanB,max(0.,edgeDist),front?.45:1.);
    float wiperArc=0.;
    float uvFp=max(1e-4,length(fwidth(details.xy)));
    if(front&&abs(localPos.x)<.156){
        // Subtle aperiodic hash-jittered wiper-blade rubber grit micro-arcs pivoted from spindle.
        vec2 wp=details.xy-vec2(.62,1.08);
        float wr=length(wp);
        float arcBand=smoothstep(.26,.34,wr)*(1.-smoothstep(.84,.94,wr))*smoothstep(-.05,.45,-wp.y);
        float rS=wr*62.;
        vec2 rRnd=weatherHash2(vec2(floor(rS)*2.31,7.4));
        if(rRnd.y>.56){
            float dW=abs(fract(rS)-(.2+.6*rRnd.x));
            float wP=.010;
            float wE=max(wP,uvFp*62.*.95);
            float wGroove=(1.-smoothstep(0.,wE*1.5,dW))*(wP/wE);
            float sunFwd=max(0.,dot(-v,sun.xyz));
            float angFade=smoothstep(.2,.8,weatherNoise2(vec2(atan(wp.y,wp.x)*4.5,floor(rS)*1.7)));
            wiperArc=arcBand*wGroove*angFade*(.04+.96*pow(sunFwd,4.));
        }
    }
    reflection=mix(reflection,ambient.rgb*.32,acr.roughDelta*1.15);
    vec3 glint=direct.rgb*max(0.,dot(n,sun.xyz))*sunVis*specular(n,v,vec3(.041),.13+acr.roughDelta*.5);
    // Velinov/Werner anisotropic wave-optical sunlit scratch glints + silky Perspex forward Mie veil.
    vec3 scratchGlint=direct.rgb*sunVis*(acr.glintRGB*(inside?.44:.68)
                                        +vec3(wiperArc*(inside?.12:.18))
                                        +vec3(.96,.98,1.03)*(acr.forwardHaze*(inside?.13:.07)));
    // Pinpoint sunlit dust motes + subtle warm-tinted gasket edge crazing (no bright white sill fog).
    vec3 dustPatina=(direct.rgb*sunVis*(.055*acr.dust+.016*acr.edgePatina+.042*acr.crazing)
                    +ambient.rgb*(.008*acr.dust+.018*acr.edgePatina+.030*acr.crazing))*(inside?1.:.75);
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
    float patinaAlpha=clamp(acr.edgePatina*.12+acr.crazing*.10+acr.dust*.030
                           +acr.glint*.022+acr.forwardHaze*.065+wiperArc*.015,0.,.26);
    float outAlpha=clamp(alpha+patinaAlpha+min(.45,dot(aeroGlaze,vec3(.25))),alpha,1.);
    color=vec4((rt.x*reflection+glint+scratchGlint+dustPatina+aeroGlaze)/max(.001,outAlpha),outAlpha);
}
