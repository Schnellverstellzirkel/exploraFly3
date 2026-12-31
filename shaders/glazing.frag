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
// Ultra-lean, low-VGPR curved-canopy interior ghost reflection:
// glare-shield cowling ridge, warm-ivory dial highlights, port moving-map LCD glow,
// and rear dome helmet/seat silhouette. Accumulates 3 scalars instead of multiple vec3s
// so peak VGPR usage stays below the SM occupancy cliff.
vec3 interiorGhost(vec3 lp,vec3 rLoc,float canopyVis){
    float brow=0.,dial=0.,mapW=0.,mapBar=0.;
    if(rLoc.z<-.20){
        float invZ=1./rLoc.z;
        // 1) Sunlit arched glare-shield cowling ridge & padded leather brow roll (z = 1.32).
        float tC=(1.32-lp.z)*invZ;
        if(tC>.03&&tC<1.55){
            vec2 hc=lp.xy+rLoc.xy*tC;
            float sx=hc.x*3.1546;
            float dy=hc.y-(.625-.102*sx*sx);
            float sMask=clamp(2.95-2.5*abs(sx),0.,1.);
            float b=max(0.,1.-dy*dy*135.);
            brow=sMask*(.11*clamp((dy+.05)*11.,0.,1.)*clamp((.50-dy)*3.1,0.,1.)+.40*b*b);
        }
        // 2) Faint warm-ivory circular instrument dial highlights (blind panel z ~ 1.12, y ~ 0.57).
        float tD=(1.12-lp.z)*invZ;
        if(tD>.10&&tD<1.65){
            vec2 hd=lp.xy+rLoc.xy*tD;
            if(abs(hd.x)<.17&&abs(hd.y-.57)<.14){
                vec2 gd=vec2(min(abs(hd.x),abs(abs(hd.x)-.098)),hd.y-.57);
                float r2=dot(gd,gd);
                float ring=max(0.,1.-abs(r2-.0014)*1050.);
                dial=ring*ring*.62+max(0.,1.-r2*380.)*.24;
            }
        }
        // 3) Localized cyan-green backlit ghost of the port moving map LCD on port curve.
        if(lp.x<-.06){
            float denomCh=dot(rLoc,vec3(.3511,-.8272,.4384));
            if(denomCh<-.05){
                vec3 c0=vec3(-.218,.355,1.280)-lp;
                float tCh=dot(c0,vec3(.3511,-.8272,.4384))/denomCh;
                if(tCh>.02&&tCh<1.25){
                    vec3 dCh=rLoc*tCh-c0;
                    vec2 auv=abs(vec2(dot(dCh.xy,vec2(.9205,.3907))*23.15,
                                      dot(dCh,vec3(-.1713,.4035,.8988))*17.36));
                    vec2 mE=clamp((1.62-auv)*.86,0.,1.);
                    mapW=mE.x*mE.x*mE.y*mE.y;
                    mapBar=clamp((auv.y-.60)*5.5,0.,1.);
                }
            }
        }
    }
    // 4) Faint pilot helmet crown & seat-top silhouette on the rear/overhead dome.
    if(lp.y<.08&&rLoc.y<-.05){
        vec3 toH=vec3(0.,-.21,1.49)-lp;
        float tH=dot(toH,rLoc);
        if(tH>.06&&tH<1.45){
            vec3 mH=(toH-rLoc*tH)*vec3(1.,1.,.82);
            float hMask=max(0.,1.-dot(mH,mH)*34.);
            brow+=mix(.09,.32,clamp((-mH.z+.05)*8.,0.,1.))*(hMask*hMask*.65);
        }
    }
    vec3 res=vec3(0.);
    if(brow+dial>.001){
        float cabinSunWt=canopyVis*max(.10,dot(sun.xyz,craft.up.xyz));
        res=(vec3(1.,.95,.88)*brow+vec3(1.,.93,.76)*dial)*(ambient.rgb*.34+direct.rgb*(cabinSunWt*.42));
    }
    if(mapW>.003){
        float illum=ambient.g*3.14159+direct.g*max(0.,sun.z);
        float lcdW=clamp(.19*illum,.00017,.023)+.035*illum*.75;
        res+=mix(vec3(.20,.66,.76),vec3(.32,.82,.92),mapBar)*(lcdW*1.45*mapW);
    }
    return res;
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
    // The cockpit blocks sky lighting from below the sill. Skip the panorama
    // fetch entirely when the reflected ray sees only the interior bounce.
    vec3 reflection=ambient.rgb*.045;
    if(inside){
        float up=dot(reflected,craft.up.xyz);
        float opening=smoothstep(-.44,.09,up);
        if(opening<.96){
            vec3 rLoc=vec3(dot(reflected,craft.right.xyz),dot(reflected,craft.forward.xyz),up);
            reflection+=interiorGhost(localPos,rLoc,canopyMacroVis);
        }
        if(opening>0.)reflection=mix(reflection,environment(reflected,front?.054:.082),opening);
    }else{
        reflection=environment(reflected,front?.054:.082);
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
    // `front` is driven by flat `material`, so fwidth stays in primitive-uniform flow.
    float uvFp=front?max(1e-4,length(fwidth(details.xy))):1e-4;
    // Windscreen wiper arcs + coastal sea-salt mist film & sparse peripheral dried insect specks (#62).
    vec2 frontFilm=vec2(0.);
    if(front){
        bool centerPane=abs(localPos.x)<.156;
        if(centerPane&&canopyMacroVis>.001){
            // Subtle aperiodic hash-jittered wiper-blade rubber grit micro-arcs pivoted from spindle.
            vec2 wp=details.xy-vec2(.62,1.08);
            float wr=length(wp);
            float arcBand=smoothstep(.26,.34,wr)*(1.-smoothstep(.84,.94,wr))*smoothstep(-.05,.45,-wp.y);
            if(arcBand>0.){
                float rS=wr*62.;
                vec2 rRnd=weatherHash2(vec2(floor(rS)*2.31,7.4));
                if(rRnd.y>.56){
                    float dW=abs(fract(rS)-(.2+.6*rRnd.x));
                    float wP=.010;
                    float wE=max(wP,uvFp*62.*.95);
                    float wGroove=(1.-smoothstep(0.,wE*1.5,dW))*(wP/wE);
                    if(wGroove>0.){
                        float angFade=smoothstep(.2,.8,weatherNoise2(vec2(atan(wp.y,wp.x)*4.5,floor(rS)*1.7)));
                        wiperArc=arcBand*wGroove*angFade*(.04+.96*f4);
                    }
                }
            }
        }
        vec2 los=(details.xy-vec2(.50,.54))*vec2(1.,1.15);
        float losMask=centerPane?clamp((dot(los,los)-.048)*9.5,0.,1.):clamp((edgeDist-.022)*10.,0.,1.);
        float periph=clearFrame*losMask;
        // Delicate grazing sea-salt mist film modulated by existing paneMarks dust/area (zero trig/noise).
        float saltZone=clearFrame*(centerPane?.18+.82*losMask:1.)*clamp(1.12-edgeDist*1.85,.42,1.);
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
        vec3 specTerm=nlSun>0.?nlSun*specular(n,v,vec3(.041),.13+roughDelta*.5):vec3(0.);
        vec3 scratchTerm=vec3(glint)*(inside?.44:.68)
                        +vec3(wiperArc*(inside?.12:.18))
                        +vec3(.96,.98,1.03)*(haze*(inside?.13:.07));
        float dustDirect=(.055*grit+.016*patina+.042*craze)*(inside?1.:.75);
        vec3 saltDirect=vec3(.93,.96,1.00)*(frontFilm.x*.055*min(2.,cone))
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
            float vapor=exp(-pow((mach-1.02)/.24,2.))*rho*(.45+.55*sin(localPos.y*12.-t*54.));
            vec3 mist=vec3(.74,.84,.96)*vapor*(.28+.72*fres)*viewGain*.22;
            float heat=smoothstep(1.25,3.,mach)*rho;
            float shimmer=.88+.12*sin(localPos.y*24.+abs(localPos.x)*14.-t*64.);
            vec3 edgeGlow=mix(vec3(.35,.60,1.05),vec3(1.65,.62,.14),bow*smoothstep(1.8,3.,mach))
                          *heat*(fres*.68+bow*.42)*shimmer*viewGain*.42;
            aeroGlaze=mist+edgeGlow;
        }
    }
    float alpha=1.-rt.y;
    float patinaAlpha=clamp(patina*.12+craze*.10+grit*.030
                           +glint*.022+haze*.065+wiperArc*.015
                           +frontFilm.x*.032,0.,.30);
    float outAlpha=clamp(alpha+patinaAlpha+frontFilm.y*.58+min(.45,dot(aeroGlaze,vec3(.25))),alpha,1.);
    color=vec4((rt.x*reflection+directResp+dustAmbient+aeroGlaze)/max(.001,outAlpha),outAlpha);
}
