#version 460
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"
#include "sights.glsl"
#include "weathering.glsl"
#include "abrasion.glsl"
#include "scattering.glsl"
layout(binding=18) uniform sampler2D paneMarks;
layout(location=5) flat in float canopyMacroVis;
layout(early_fragment_tests) in;

#include "optical_sheet.glsl"
#include "cabin_optics.glsl"
// Derivative-free 1-gather bilinear PCF aircraft self-shadowing for the
// translucent canopy sheet (2048x2048 cockpitMap = 1.2 mm texels, plus full
// movingOcclusion behind the spinning propeller).
float glazingAircraftSun(vec3 p,vec3 n){
    vec2 coordinate=lightSpace(p).xy;
    float local=1.,outer=1.;
    if(focusWeight()>0.&&textureSize(cockpitMap,0).x>1){
        vec2 d=abs(cockpitProjection(coordinate)-.5);
        float radius=max(d.x,d.y);
        if(radius<.49){
            local=aircraftSunAt(cockpitMap,p,n,1.,focusScale());
            outer=1.-focusWeight()*(1.-smoothstep(.43,.49,radius));
            if(outer<=0.)return local;
        }
    }
    return mix(local,aircraftSunAt(aircraftMap,p,n,1.,1.),outer);
}

// Reflect the local cockpit radiance before applying the sheet Fresnel.
// The coaming lip follows the parabola in cockpit.cpp, with the finite
// width of the wrapped leather covering and a short deck behind it.
vec3 reflectedCabin(vec3 p,vec3 ray){
    vec3 incoming=ambient.rgb+direct.rgb*(canopyMacroVis*max(0.,dot(sun.xyz,craft.up.xyz))/pi);
    vec3 result=.021*ambient.rgb;
    if(ray.z<0.){
        const float k=.275/(.317*.317);
        float a=k*ray.x*ray.x,b=ray.z+2.*k*p.x*ray.x,c=p.z-1.34+k*p.x*p.x;
        float det=b*b-4.*a*c;
        if(det>0.&&b<0.&&c>0.){
            float t=2.*c/(-b+sqrt(det));
            vec2 q=p.xy+t*ray.xy;
            float dx=q.x/.317;
            float dy=q.y-(.625-.102*dx*dx);
            float rim=1.-smoothstep(.006,.037,abs(dy));
            float deck=smoothstep(-.01,.028,dy)*(1.-smoothstep(.18,.42,dy));
            float width=1.-smoothstep(.92,1.04,abs(dx));
            result+=incoming*(width*(.019*deck+.034*rim));
        }
    }

    // Only the active 86.4 x 115.2 mm face can emit. Intersect its
    // actual plane, feathering the edge by the reflected cone width.
    // Approximate the map and ribbons by their average display drives.
    vec3 centre=chartCentre+.00052*chartN;
    float cosine=-dot(chartN,ray);
    if(cosine>.02){
        float t=dot(chartN,p-centre)/cosine;
        if(t>0.&&t<1.6){
            vec3 q=p+t*ray-centre;
            vec2 hit=abs(chartOffset(q));
            vec2 edge=hit-chartHalf;
            float blur=.001+.023*t;
            vec2 area=1.-smoothstep(vec2(-blur),vec2(blur),edge);
            if(area.x*area.y>0.){
                float band=smoothstep(.042-blur,.042+blur,hit.y);
                vec3 drive=mix(vec3(.21,.32,.20),vec3(.081,.105,.093),band);
                vec3 light=pi*ambient.rgb+direct.rgb*(max(0.,sun.z)*canopyMacroVis);
                float white=chartBacklight(light)*(1.-.55*(1.-cosine)*(1.-cosine));
                result=mix(result,drive*white,area.x*area.y);
            }
        }
    }
    return result;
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
    float glassRough=front?.054:.082;
    float opening=1.;
    vec3 reflection=vec3(0.);
    if(inside){
        vec3 ray=transpose(bodyAxes())*reflected;
        opening=cabinOpening(localPos,ray,glassRough);
        if(opening<1.)reflection=reflectedCabin(localPos,ray);
    }
    // A cabin ray that escapes passes through the opposite pane first.
    if(opening>0.){
        vec3 exterior=environment(reflected,glassRough);
        reflection=mix(reflection,exterior*(inside?.89:1.),opening);
    }
    // Metric arc-length canopy coordinates + exact UV-aligned world tangent basis (T, B)
    // so concentric chamois swirls always align radially around the sun at every bank/pitch.
    vec2 archXZ=vec2(localPos.x,max(.05,localPos.z-1.02));
    vec2 glassUv=front
        ?vec2(localPos.x,dot(localPos.yz,vec2(-.83269,.55374)))
        :vec2(atan(archXZ.x,archXZ.y)*.56,localPos.y);
    // The front plate is nearly perpendicular to the aircraft's forward
    // direction. Use its horizontal edge as the chart axis there.
    vec3 tanT=front ? normalize(craft.right.xyz-outN*dot(outN,craft.right.xyz))
                    : normalize(cross(craft.forward.xyz,outN));
    vec3 tanB=cross(outN,tanT);
    if(front && dot(tanB,craft.up.xyz)<0.)tanB=-tanB;
    float edgeDist=front
        ?(abs(localPos.x)<.156
            ?min(min(details.x,1.-details.x),min(details.y,1.-details.y))
            :min(min(details.x,details.y),max(0.,1.-details.x-details.y)))
        :min(min(details.x,1.-details.x)*1.12,min(details.y,1.-details.y)*1.32);
    float fp=length(fwidth(glassUv));
    float clearFrame=smoothstep(.008,.045,edgeDist);
    float patina=1.-smoothstep(.0,.02,edgeDist);
    if(edgeDist<.02)patina*=.22+.13*weatherNoise2(glassUv*48.);
    vec3 q=v+sun.xyz;
    vec2 change=vec2(dot(q,tanT),dot(q,tanB));
    Abrasion layer=abrasion(paneMarks,glassUv,fp,change);
    float mu=clamp(dot(-v,sun.xyz),-1.,1.);
    float forward=max(0.,mu);
    float f2=forward*forward,f4=f2*f2,f8=f4*f4;
    float cone=f4*.45+f8*1.35+f8*f8*2.2;
    float grazing=(1.-nv)*(1.-nv);
    float strength=clearFrame*(front?.72:1.);
    float energy=(.012+.055*grazing)*(.25+.75*abs(dot(outN,sun.xyz)))+cone;
    float glint=layer.glint*strength*energy;
    float grit=layer.dust*clearFrame*(.08+.95*min(2.,cone)+.15*grazing);
    float craze=layer.area*patina;
    float veil=(min(.32,4.135*forwardLobe(mu,624.79))+.665*forwardLobe(mu,40.))
              *(.72+.55*grazing)*strength;
    if(veil>.015)veil*=.80+.20*weatherNoise2(glassUv*vec2(9.5,4.8)+vec2(2.3,-4.1))
                               +.09*weatherNoise2(weatherRotN41*glassUv*22.);
    float haze=min(.8,veil+(.14*layer.area+.18*grit+.12*patina+.16*craze)*min(1.8,cone));
    float roughDelta=layer.area*.025+layer.dust*.015+patina*.05+craze*.04+veil*.07;
    float wiperArc=0.;
    vec2 frontFilm=vec2(0.);
    if(front){
        bool centerPane=abs(localPos.x)<.156;
        float wiped=0.;
        if(centerPane){
            // Distances on the raked pane in metres, from the spindle at
            // the lower rim. The blade sweeps from the parked starboard
            // edge, leaving both a hub and an outer ring untouched.
            vec2 wp=glassUv-vec2(.030,-.155);
            float r=length(wp);
            wiped=smoothstep(.117,.158,r)*(1.-smoothstep(.516,.553,r))
                 *smoothstep(.034,.12,wp.y);
            if(wiped>0.&&canopyMacroVis>.001){
                float row=r*112.;
                vec2 seed=weatherHash2(vec2(floor(row)*2.31,7.4));
                if(seed.y>.56){
                    float offset=abs(fract(row)-(.2+.6*seed.x));
                    float width=max(.010,fp*112.);
                    float arc=(1.-smoothstep(0.,width,offset))*(.010/width);
                    float broken=smoothstep(.2,.8,weatherNoise2(vec2(atan(wp.y,wp.x)*4.5,floor(row)*1.7)));
                    wiperArc=wiped*arc*broken*(.04+.96*f4);
                }
            }
        }
        float periph=clearFrame*(1.-.93*wiped);
        float saltZone=periph*clamp(1.12-edgeDist*1.85,.42,1.);
        frontFilm.x=saltZone*(.58+min(.42,layer.dust*3.4+layer.area*1.6))*(.30+.70*grazing);
        roughDelta+=frontFilm.x*.022;
        if(periph>.02){
            vec2 bugP=glassUv*15.5;
            vec2 bh=weatherHash2(floor(bugP)*3.17+11.3);
            if(bh.y>.83){
                vec2 d=fract(bugP)-(vec2(.20)+.60*vec2(bh.x,fract(bh.y*17.3)));
                if(dot(d,d)<.024){
                    float rC=.024+.018*fract(bh.x*31.7);
                    float rEff=max(rC,fp*14.7);
                    vec2 ds=vec2(d.x+(bh.x-.5)*.35*d.y,d.y*.74);
                    float cFall=max(0.,1.-dot(ds,ds)/(rEff*rEff*1.44));
                    float core=cFall*cFall*((rC*rC)/(rEff*rEff))*periph;
                    float hFall=max(0.,1.-dot(d,d)/(rEff*rEff*7.5));
                    frontFilm.y=core;
                    frontFilm.x+=hFall*hFall*max(0.,periph-core)*.75;
                }
            }
        }
    }
    reflection=mix(reflection,ambient.rgb*.32,roughDelta*1.15);
    // Combine all direct-sun glass responses BEFORE sampling cockpitMap/aircraftMap so
    // off-sun dome pixels with negligible (< 0.1/255) direct sunlight skip shadow fetches.
    vec3 directResp=vec3(0.);
    if(canopyMacroVis>.001){
        float nlSun=max(0.,dot(n,sun.xyz));
        vec3 specTerm=nlSun>0.?opening*nlSun*specular(n,v,vec3(.041),.13+roughDelta*.5):vec3(0.);
        vec3 scratchTerm=vec3(glint)*(inside?.44:.68)
                        +vec3(wiperArc*(inside?.12:.18))
                        +vec3(.96,.98,1.03)*(haze*(inside?.13:.07));
        float dustDirect=(.055*grit+.016*patina+.042*craze)*(inside?1.:.75);
        vec3 saltDirect=vec3(.93,.96,1.00)*(frontFilm.x*.043*forwardLobe(mu,32.))
                       +vec3(.24,.16,.08)*(frontFilm.y*.32*f4);
        vec3 unshadowed=direct.rgb*(specTerm+scratchTerm+vec3(dustDirect)+saltDirect);
        float directNeed=max(unshadowed.r,max(unshadowed.g,unshadowed.b))*canopyMacroVis;
        float sunVis=canopyMacroVis;
        if(directNeed>.0016){
            // Thin transmissive Perspex receives direct sun on whichever face points sunward
            // (never self-occluded across the inward dome terminator!), while still receiving
            // true shadows from opaque canopy arches, fuselage, wings, clouds and mountains.
            vec3 sunFaceN=dot(outN,sun.xyz)>=0.?outN:-outN;
            vec3 shadowN=normalize(mix(sunFaceN,sun.xyz,.25));
            sunVis*=glazingAircraftSun(relative,shadowN);
        }
        directResp=unshadowed*sunVis;
    }
    vec3 dustAmbient=ambient.rgb*((.008*grit+.018*patina+.030*craze)*(inside?1.:.75)
                                  +vec3(.93,.96,1.00)*(frontFilm.x*.032)
                                  +vec3(.045,.038,.026)*frontFilm.y);
    vec3 aeroGlaze=vec3(0.);
    if(craft.instruments.x>.01||craft.engine.x>400.){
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
            float dm=(mach-1.02)/.24;
            float vapor=exp(-dm*dm)*rho*(.66+.34*sin(localPos.y*12.+t*54.));
            vec3 mist=(ambient.rgb+.10*canopyMacroVis*direct.rgb)
                     *vapor*(.28+.72*fres)*viewGain*.42;
            float heat=smoothstep(1.25,3.,mach)*rho;
            float shimmer=.88+.12*sin(localPos.y*24.+abs(localPos.x)*14.-t*64.);
            vec3 edgeGlow=mix(vec3(.35,.60,1.05),vec3(1.65,.62,.14),bow*smoothstep(1.8,3.,mach))
                          *heat*(fres*.68+bow*.42)*shimmer*viewGain*.42;
            aeroGlaze=mist+edgeGlow;
        }
    }
    float alpha=1.-rt.y;
    // Coverage attenuates transmission independently of sun alignment.
    // Looking into a glint changes the source term, not the dirt mass.
    float patinaAlpha=clamp(patina*.12+craze*.10+layer.dust*clearFrame*.030
                           +strength*(.012+layer.area*.022)+frontFilm.x*.018,0.,.30);
    float outAlpha=clamp(alpha+rt.y*(patinaAlpha+frontFilm.y*.58)+min(.45,dot(aeroGlaze,vec3(.25))),alpha,1.);
    color=vec4((rt.x*reflection+directResp+dustAmbient+aeroGlaze)/max(.001,outAlpha),outAlpha);
}
