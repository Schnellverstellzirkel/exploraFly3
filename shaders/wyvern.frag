#version 460
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"
#include "rearview.glsl"
#include "livery.glsl"
#include "skin.glsl"
#include "stencil.glsl"
#define PILOT_YARN
#include "aviator.glsl"
#include "rigging.glsl"
#include "weathering.glsl"
layout(location=5) in float skyShift;

// Derivative-safe aircraft self-shadowing: uses 1.0-mm 2048x2048 cockpitMap
// bilinear PCF + full movingOcclusion on the close-up cockpit arch/sills (avoiding
// 9-gather shadowContour VGPR bloat), and full shadowContour on exterior aircraftMap.
float aircraftSunFast(vec3 p,vec3 n,vec2 coordinate,float size,float area){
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
    return mix(local,aircraftSunAt(aircraftMap,p,n,area,1.),outer);
}

void main(){
    bool rearPass=craft.engine.w>1.5;
    mat3 axes=bodyAxes();
    vec3 from=rearPass?craft.origin.xyz+axes*rear.centre.xyz:vec3(0.);
    vec3 rawN=normalize(normal);
    vec3 geomN=rawN*(gl_FrontFacing?1.:-1.);
    vec3 n=rawN,v=normalize(from-relative);
    bool rearGlass=material==STEEL&&details.w<-.5&&!rearPass&&rear.centre.w>.5;
    if(rearGlass) {
        // Solve the optical surface on the eye ray. Interpolated
        // normals otherwise trace the chords of the tessellated lens.
        vec3 direction=transpose(axes)*(-v);
        vec3 origin=rear.eye.xyz-rear.sphere.xyz;
        vec3 h=origin-dot(origin,direction)*direction;
        float s=sqrt(max(0.,rear.sphere.w*rear.sphere.w-dot(h,h)));
        n=axes*normalize(h-s*direction);
    }
    vec3 p=localPos;
    float rough=.35,metal=0.;
    vec3 localN=transpose(axes)*n;
    vec3 base=localN.z>0.?deck:pale;
    vec3 pixel=fwidth(localPos);
    float crownPixel=fwidth(details.w);
    vec3 emitted=vec3(0.);
    float ao=details.z;
    if(material==BODY)base=bodyPaint(p,pixel,details.w,crownPixel);
    else if(material==WING)base=wingPaint(p,pixel,details.w==0.?localN.z>0.:details.w>0.);
    else if(material==SPINNER){base=p.y>=4.99?white:vec3(.009,.013,.022);rough=p.y>=4.99?.29:.31;}
    else if(material==FIN||material==FINLET||material==HOOD)base=pale;
    else if(material==TAIL){
        float strip=paintEdge(details.x-.123,fwidth(details.x));
        base=mix(pale,deck,max(strip,step(0.,localN.z)));
    }
    else if(material==PROP){base=length(p.xz)>1.884?vec3(.84,.49,.032):vec3(.012,.014,.016);rough=.43;}
    else if(material==RAIL)base=deck;
    else if(material==DARK){base=vec3(.007,.009,.011);rough=.63;}
    else if(material==STEEL){
        if(details.w<-.5){base=vec3(.807,.828,.828);metal=1.;rough=.09;}
        else{base=vec3(.42,.46,.49);metal=.94;rough=.255;}
    }
    else if(material==PAINT){
        const vec3 enamel[]=vec3[](pale,deck,black,vec3(.115,.125,.139),
            vec3(.51,.52,.52),vec3(.54,.32,.11),red,vec3(.82,.48,.034),
            vec3(.009,.011,.013),vec3(.082,.092,.057));
        int finish=clamp(int(details.w+.5),0,9);
        base=enamel[finish];
        metal=finish>=3&&finish<=5?.88:0.;
        rough=finish>=8?.71:finish==3?.47:finish==4?.29:finish==5?.32:.355;
    }
    else if(material==BEACON)emitted=airframeLights(details.w,transpose(axes)*v,pixel,base,rough);
    else if(material==EXHAUST){
        // Rolled burnished lip -> iridescent straw-bronze-violet-blue thermal-oxide
        // tempering on the hot turboprop shroud -> dark carbonized inner bore.
        float s=details.w;
        float t=details.y;
        float aftHeat=.5-.5*cos(details.x*6.2831853);
        float mottle=weatherNoise2(vec2(details.x*7.5,t*4.8)+vec2(sign(p.x)*2.3,1.1));
        float fineMottle=weatherNoise2(vec2(details.x*22.,t*14.)-vec2(3.7,-1.9));
        float vShift=.08*(1.-clamp(dot(n,v),0.,1.));
        if(s<.5){
            float temp=clamp(.12+.72*t+.16*aftHeat+.11*mottle+.04*fineMottle+vShift,0.,1.);
            vec3 steelBase=vec3(.18,.155,.135);
            vec3 straw=vec3(.36,.265,.135);
            vec3 bronze=vec3(.28,.135,.075);
            vec3 violet=vec3(.17,.085,.22);
            vec3 heatBlue=vec3(.095,.165,.30);
            vec3 quenchGrey=vec3(.125,.145,.165);
            vec3 patina=mix(steelBase,straw,smoothstep(.10,.30,temp));
            patina=mix(patina,bronze,smoothstep(.28,.48,temp));
            patina=mix(patina,violet,smoothstep(.46,.64,temp));
            patina=mix(patina,heatBlue,smoothstep(.60,.79,temp));
            patina=mix(patina,quenchGrey,smoothstep(.78,.96,temp));
            float lipSoot=smoothstep(.68,.98,t)*(.35+.65*aftHeat)*clamp(.55+.45*mottle,0.,1.);
            base=mix(patina,vec3(.026,.022,.020),lipSoot*.48);
            metal=mix(.84,.28,lipSoot*.55);
            rough=clamp(.34-.11*t+.06*mottle+.24*lipSoot,.18,.68);
        }else if(s<1.5){
            float temp=clamp(.38+.45*t+.14*aftHeat+.08*mottle+vShift,0.,1.);
            vec3 lipCol=mix(vec3(.34,.26,.17),vec3(.13,.16,.26),smoothstep(.45,.82,temp));
            float boreSoot=smoothstep(.55,.96,t);
            base=mix(lipCol,vec3(.022,.019,.018),boreSoot*.78);
            metal=mix(.88,.22,boreSoot*.82);
            rough=mix(.25,.60,boreSoot)+.03*fineMottle;
        }else{
            base=vec3(.014,.011,.010);rough=.66;
        }
    }
    else if(material==FRAME_RESIN){
        base=vec3(.006,.0068,.0086);
        rough=.195;
        if(details.w==1.){ base=vec3(.27,.26,.23);metal=.90;rough=.23; }
        else if(details.w>1.5){
            base=details.w>2.5?vec3(.028,.020,.019):vec3(.012,.006,.029);
            rough=.115;
            metal=.38;
        }
    }
    else if(material==CLOTHING||material==SEAT)pilotMaterial(p,n,base,rough,metal);
    else if(material==COMPLEXION||material==HAIR||material==CORNEA)
        portraitMaterial(material,n,v,base,rough);
    if(material==BODY||material==WING||material==TAIL)serviceMarks(base,rough,p,localN,pixel,n);
    bool paintedSkin=material<=SPINNER||material==RAIL||(material==PAINT&&metal==0.&&details.w<7.5);
    if(paintedSkin){
        applyPaint(base,rough,n,p,localN);
        // Shared micro-weathering: oil-canning ripples, sprayed orange peel, chalking & scuffs.
        float wearLevel=mix(.44,.72,smoothstep(-.15,.68,localN.z));
        if(material==RAIL)wearLevel=.46;
        // Wing-root boarding walkway sees heavy Fleet Air Arm deck-crew boot scuffing.
        float walkway=0.;
        if(material==WING&&localN.z>.45){
            walkway=smoothstep(2.35,1.05,abs(p.x))*smoothstep(-1.65,-.85,p.y)*smoothstep(.65,-.05,p.y);
            wearLevel=max(wearLevel,.92*walkway);
        }
        // Compute erosion mask up front so painted surfaces without edge chipping
        // skip the high-frequency chip noise octave in agedEnamel().
        float erode=0.;
        if(material==WING||material==TAIL||material==FIN||material==FINLET||material==SPINNER){
            erode=max(erode,pow(max(0.,localN.y),2.8)*1.15);
        }
        if(walkway>.05)erode=max(erode,walkway*.85);
        if(material==RAIL)erode=max(erode,.20*smoothstep(.55,.96,abs(localN.x)+abs(localN.z)*.35));
        EnamelWeather ew=agedEnamel(p,localN,wearLevel,erode>.01);
        n=normalize(n+axes*ew.normalPerturb);
        base*=ew.albedoMult;
        // Carrier-salt UV chalking on sun-baked upper enamel without washing out dark codes.
        float luma=dot(base,vec3(.2126,.7152,.0722));
        float chalkMask=ew.chalk*smoothstep(.02,.18,luma);
        base=mix(base,mix(base,vec3(.23,.245,.25),.34),chalkMask*.34);
        rough=clamp(rough+ew.roughDelta,.15,.88);
        // Centimeter/millimeter paint chipping & bare-alloy micro-glints on leading edges,
        // boarding walkways, and subtle cockpit rail edge wear.
        if(erode>.01){
            float chip=erode*ew.edgeChip;
            float chipAlloy=smoothstep(.24,.70,chip);
            // Zinc-chromate dull undercoat rim around exposed brushed aluminum flecks.
            base=mix(base,vec3(.22,.195,.105),clamp(chip*.55,0.,1.));
            base=mix(base,vec3(.56,.58,.59),chipAlloy*.68);
            metal=mix(metal,.90,chipAlloy*.68);
            rough=mix(rough,.28,chipAlloy*.60);
        }
    }else if((material==STEEL&&!rearGlass)||(material==PAINT&&metal>.5)){
        // Brushed anodized / machined alloy micro-variation on non-mirror metal fittings.
        AnodizedWeather an=anodizedFinish(p,localN);
        n=normalize(n+axes*an.normalPerturb);
        base*=an.toneMult;
        rough=clamp(rough+an.roughDelta,.12,.72);
    }
    if(material<=FINLET)skin(base,rough,metal,n,ao,p,localN,pixel);
    // Airflow-swept turboprop carbon exhaust soot trailing aft along fuselage flanks
    // behind the twin side Python exhaust ports.
    if((material==BODY||material==HOOD)&&p.y<-1.08&&p.y>-5.6){
        float s=max(0.,-p.y-1.12);
        float zAxis=-.102-.022*s;
        float dz=p.z-zAxis;
        float sigmaZ=.170+.098*s;
        if(abs(dz)<sigmaZ*2.8&&abs(localN.x)>.16){
            float flank=smoothstep(.16,.58,abs(localN.x));
            float start=smoothstep(.04,.34,s);
            float aftDecay=exp(-.36*s)*smoothstep(4.5,2.4,s);
            float env=exp(-.5*(dz*dz)/(sigmaZ*sigmaZ));
            float fpS=max(1e-4,length(pixel.yz));
            float f1=weatherFilter(fpS*4.5);
            float f2=weatherFilter(fpS*14.);
            vec2 flowP=vec2(s*.85+sign(p.x)*3.7,dz/max(.14,sigmaZ));
            float n1=f1>.02?weatherNoise2(vec2(flowP.x*1.3,flowP.y*2.3))*f1:0.;
            float n2=f2>.02?weatherNoise2(vec2(flowP.x*3.6+n1*.9,flowP.y*6.0+n1*.45-1.7))*f2:0.;
            float streak=clamp(.85+.22*n1+.15*n2,.36,1.25);
            float hoodBias=material==HOOD?smoothstep(.06,.38,s)*.86:1.;
            float soot=clamp(start*aftDecay*env*flank*streak*hoodBias*.88,0.,.86);
            float core=smoothstep(.08,.64,soot);
            float fringe=soot*(1.-core);
            base=mix(base,base*vec3(.50,.41,.32)+vec3(.028,.020,.013),fringe*.82);
            base=mix(base,vec3(.014,.012,.011),core*.92);
            rough=mix(rough,.82,soot*.88);
            metal*=1.-core*.78;
        }
    }
    float fresnel=material==HAIR?.014:material==COMPLEXION?.019:material==CORNEA?.024:.042;
    vec3 f0=mix(vec3(fresnel),base,metal);
    float nv=max(.001,dot(n,v)),nl=max(0.,dot(n,sun.xyz));
    vec3 diffuse=base*((1.-metal)*.96);
    float skyEnergy=aircraftSky(n.z,details.z,skyShift);
    // Evaluate projected shadow-map differential in uniform control flow before
    // any fragment-dependent return or solar terminator early-out.
    vec2 shadowCoord=lightSpace(relative).xy;
    float shadowSize=float(textureSize(aircraftMap,0).x);
    vec2 shadowUv=shadowCoord*shadowSize;
    float shadowArea=abs(determinant(mat2(dFdx(shadowUv),dFdy(shadowUv))));
    if(material==CLOTHING&&pilotCloth()){
        vec3 radiance=pilotScatter(n,v,base,nv,nl,ao,rough,skyEnergy);
        color=vec4(radiance,rearPass?1.:-1./gl_FragCoord.w);
        return;
    }
    bool inCockpit=craft.origin.w>.5;
    vec2 cloudXY=inCockpit?craft.origin.xy:relative.xy;
    float cloudZ=grid.eye.z+(inCockpit?craft.origin.z:relative.z);
    float clearSky;
    vec3 horizontal=cloudAmbient(cloudXY,cloudZ,clearSky);
    vec3 skyIrradiance=mix(vec3(.057,.062,.047)*max(.0,sun.z)/pi,
                           meanSky(n,horizontal,clearSky),skyEnergy);
    vec3 beam=vec3(0.);
    // Exact terminator & shadow short-circuit: skip cloudLight, airLight,
    // multi-gather cockpitMap/aircraftMap PCF, and GGX specular on back-lit or shadowed faces.
    if(nl>0.&&dot(geomN,sun.xyz)>0.){
        float vis=cloudLight(cloudXY,cloudZ);
        if(vis>0.){
            vec2 airXY=(inCockpit&&!rearPass)?craft.origin.xy:relative.xy;
            float airZ=grid.eye.z+((inCockpit&&!rearPass)?craft.origin.z:relative.z);
            vis*=airLight(occlusion,gridPoint(grid,airXY),airZ);
        }
        if(vis>0.)vis*=aircraftSunFast(relative,geomN,shadowCoord,shadowSize,shadowArea);
        if(vis>0.)beam=(direct.rgb*(vis*nl))*(diffuse/pi+specular(n,v,f0,rough));
    }
    if(material==COMPLEXION||material==CORNEA) {
        // A little incident light from the suit and inside the nacelle
        // reaches even shadowed creases. Forward scattering fills red
        // farther than blue on the skin.
        vec3 fill=vec3(.27,.20,.17)*horizontal/pi;
        skyIrradiance+=fill*(1.-ao);
        ao=mix(ao,sqrt(max(0.,ao)),.72);
    }
    vec3 reflected=reflect(-v,n);
    vec3 image=environment(reflected,rough);
    if(rearGlass) {
        image=mirrorLight(reflected,image);
        ao=1.;
    }
    vec3 sheen=image*mix(f0,vec3(1.-rough),pow5(1.-nv));
    vec3 aeroFx=vec3(0.);
    // Humid subsonic high-G wingtip, flap-edge & upper-wing suction condensation wisps
    // during brisk banked turns in damp low-altitude air (< 3200 m, > 2.1 G, > 130 kt).
    if(!rearPass&&abs(craft.instruments.z)>2.05&&craft.engine.x>130.&&craft.instruments.y<3200.){
        if(material==WING||material==RAIL){
            float gMag=abs(craft.instruments.z);
            float gDrive=smoothstep(2.05,3.05,gMag);
            float vDrive=smoothstep(130.,215.,craft.engine.x);
            float humid=smoothstep(3200.,550.,max(0.,craft.instruments.y));
            float subCond=gDrive*vDrive*humid;
            if(subCond>.004){
                float t=options.x;
                float rim=pow5(1.-nv);
                float wingSpan=abs(p.x);
                float isWing=float(material==WING);
                float suctionSign=craft.instruments.z>=0.?1.:-1.;
                float suctionFace=smoothstep(-.12,.52,localN.z*suctionSign);
                float chordFrac=isWing>.5?clamp(details.x/max(.25,details.x+details.y),0.,1.):.75;
                float flowY=p.y*2.4-t*(craft.engine.x*.12);
                float n1=.5+.5*weatherNoise2(vec2(wingSpan*4.2+sign(p.x)*4.7,flowY*.34));
                float n2=.5+.5*weatherNoise2(vec2(wingSpan*9.6+n1*1.1,flowY*.95-2.3));
                float wisp=smoothstep(.10,.86,n1*.56+n2*.44);
                // Wingtip vortex core, flap-edge/buffet-fence ribbon (x=3.82 m) & fold step (2.65 m).
                float tipCore=isWing*smoothstep(5.40,6.50,wingSpan)*smoothstep(.12,.56,chordFrac)
                             *(.45+.55*suctionFace);
                float fenceDist=abs(wingSpan-3.82);
                float flapEdge=exp(-(fenceDist*fenceDist)*(1./.085))*smoothstep(.24,.70,chordFrac)
                              *(isWing>.5?suctionFace:.88);
                float foldDist=abs(wingSpan-2.65);
                float foldEdge=isWing*exp(-(foldDist*foldDist)*(1./.055))*smoothstep(.34,.78,chordFrac)
                              *suctionFace*.58;
                // Translucent upper-wing suction condensation sheet in hard high-G pulls.
                float sheetG=smoothstep(2.25,3.55,gMag);
                float spanSheet=smoothstep(1.05,2.25,wingSpan)*smoothstep(6.35,4.1,wingSpan);
                float chordSheet=smoothstep(.08,.30,chordFrac)*smoothstep(.96,.40,chordFrac);
                float suctionSheet=isWing*sheetG*spanSheet*chordSheet*suctionFace*.52;
                float density=subCond*(tipCore*1.05+flapEdge*.88+foldEdge+suctionSheet)*wisp;
                float fwdSun=max(0.,dot(-v,sun.xyz));
                float mie=.48+.52*fwdSun*fwdSun;
                vec3 vaporLight=horizontal*1.30+direct.rgb*((.18+.32*max(0.,sun.z))*mie);
                aeroFx+=vaporLight*(density*(.42+.62*rim));
            }
        }
    }
    // Physically grounded transonic/Mach 3 aerodynamic effects driven by real
    // boost deployment (craft.instruments.x), altitude, G-load and airspeed.
    if(!rearPass&&(craft.instruments.x>.01||craft.engine.x>390.)){
        float boost=clamp(craft.instruments.x,0.,1.);
        float drive=boost*boost*(3.-2.*boost);
        float alt=max(0.,craft.instruments.y);
        float tempRatio=clamp(1.-2.25577e-5*alt,.75,1.);
        float casMach=craft.engine.x*(.514444/(340.294*sqrt(tempRatio)));
        float mach=max(casMach,mix(.37,3.,drive));
        if(mach>.72){
            float rho=clamp(exp(-alt/8500.),.18,1.);
            float t=options.x;
            float rim=pow5(1.-nv);
            float forwardFace=max(0.,localN.y);
            float noseZone=smoothstep(2.9,5.35,p.y);
            float leadingEdge=pow(forwardFace,2.6);
            float wingSpan=abs(p.x);
            float isWing=float(material==WING);
            float isEmpennage=float(material==TAIL||material==FIN||material==FINLET);
            float isNose=float(material==SPINNER||material==BODY||material==HOOD||material==RAIL);

            // 1. Transonic Prandtl-Glauert condensation filaments (peaks near M 1.02)
            //    plus high-G wingtip/suction condensation. Kept translucent so livery
            //    roundels and panel seams remain crisp underneath.
            float pg=exp(-pow((mach-1.02)/.24,2.))*rho;
            float highG=clamp(abs(craft.instruments.z)-1.3,0.,3.)*.10*smoothstep(.75,1.15,mach);
            float vaporBand=clamp(pg+.6*highG,0.,1.);
            if(vaporBand>.005){
                // Smooth aerodynamic suction condensation sheet warped by gentle
                // organic turbulence rather than periodic spanwise stripes.
                vec2 flowUv=vec2(wingSpan*1.9,p.y*2.4-t*26.);
                float n1=.5+.5*sin(flowUv.x*1.7+sin(flowUv.y*.9+flowUv.x*.6));
                float n2=.5+.5*cos(flowUv.x*3.3-flowUv.y*1.4+1.7*n1);
                float wisp=.58+.42*(n1*.62+n2*.38);
                float chordMask=smoothstep(.06,.34,details.x)*smoothstep(1.02,.32,details.x);
                float spanMask=smoothstep(.75,2.4,wingSpan)*smoothstep(6.8,3.6,wingSpan);
                float suction=max(0.,localN.z)*isWing*spanMask*chordMask;
                float fuselageCone=float(material==BODY||material==HOOD)*smoothstep(-.9,.35,p.y)
                                  *smoothstep(1.8,.6,p.y)*max(0.,localN.z+.2*abs(localN.x));
                float tipVortex=isWing*smoothstep(4.8,6.5,wingSpan)*smoothstep(.15,.75,1.-abs(localN.z));
                float vapor=vaporBand*(suction*.52+fuselageCone*.28+tipVortex*.58)*wisp;
                vec3 mistTint=mix(vec3(.70,.81,.97),vec3(.90,.94,.98),.45);
                aeroFx+=mistTint*(vapor*(.18+.32*rim));
            }

            // 2. Supersonic aerodynamic stagnation heating (T0 ~ T * (1 + 0.2*M^2)).
            float heat=smoothstep(1.22,3.,mach)*(.38+.62*rho);
            if(heat>.005){
                float lip=leadingEdge*(isWing*1.35+isEmpennage*1.10+isNose*(.42+.95*noseZone));
                // Keep the painted white spinner cap from clipping flat white by
                // concentrating incandescence in the stagnation collar and tip ring.
                float noseTip=float(material==SPINNER)*smoothstep(4.4,5.42,p.y)*smoothstep(5.85,5.32,p.y);
                float rootFillet=isWing*smoothstep(2.0,.72,wingSpan)*smoothstep(.05,.72,forwardFace);
                float micro=.94+.06*sin(p.y*19.-t*68.+wingSpan*11.)*cos(t*41.-wingSpan*6.);
                float intensity=clamp(lip+noseTip*.82+rootFillet*.38,0.,1.35)*heat*micro;
                // Blackbody progression: deep cherry -> glowing burnt orange -> amber core.
                float temp=clamp(intensity*.72+heat*.20,0.,1.);
                vec3 glow=mix(vec3(.78,.08,.01),vec3(1.55,.36,.04),smoothstep(.15,.62,temp));
                glow=mix(glow,vec3(2.2,.95,.26),smoothstep(.65,1.,temp));
                // Slightly dim underlying white enamel right on scorching stagnation lips.
                float scorch=clamp(intensity*.45,0.,1.);
                base=mix(base,base*vec3(.32,.18,.12),scorch);
                diffuse=base*((1.-metal)*.96);
                aeroFx+=glow*pow(intensity,1.35)*.58;
            }

            // 3. Mach-cone shock boundary sheath: smooth oblique rim Fresnel with
            //    fine boundary-layer shimmer (no coarse stripes across flat wings).
            float shock=smoothstep(1.12,2.95,mach)*(.45+.55*rho);
            if(shock>.005){
                float coneAngle=smoothstep(-.05,.85,forwardFace+.35*abs(localN.x));
                float fine=.86+.14*sin(p.y*28.-t*92.+wingSpan*19.);
                float flank=smoothstep(-4.2,4.8,p.y);
                float sheath=shock*rim*(.35+.65*coneAngle)*fine*flank;
                vec3 ionTint=mix(vec3(.28,.55,1.05),vec3(1.15,.58,.18),smoothstep(1.65,3.,mach));
                aeroFx+=ionTint*sheath*.48;
            }

            // 4. Supersonic exhaust nozzle glow (rich fiery amber-orange, never flat white).
            if(material==EXHAUST&&mach>1.2){
                float plume=smoothstep(1.2,2.9,mach)*(.90+.10*sin(t*71.+p.x*13.));
                float inner=smoothstep(.8,1.8,details.w)*(.5+.5*clamp(1.-nv,.2,1.));
                float lipEdge=smoothstep(.1,.8,details.y);
                base=mix(base,vec3(.08,.03,.02),plume*.65);
                diffuse=base*((1.-metal)*.96);
                aeroFx+=mix(vec3(.95,.18,.02),vec3(1.85,.62,.10),clamp(lipEdge*.6+inner*.4,0.,1.))
                      *plume*(.38+.36*inner);
            }
        }
    }
    // Signed axial distance marks opaque aircraft pixels for temporal resolve.
    color=vec4(emitted+beam+(skyIrradiance*diffuse+sheen)*ao+aeroFx,material==PROP?-65504.:-1./gl_FragCoord.w);
    if(rearPass)color.a=1.;
}
