#version 460
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"
#include "airframe_radiance.glsl"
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

// The rings in exterior.cpp run from the fairing to the lip, around
// the roll and down the liner. Use the cut ellipse for a continuous
// chart across the azimuth seam, including both sides of the aircraft.
void pythonOutlet(vec3 p,vec3 pixel,out vec3 base,out float rough,out float metal,out float open){
    vec2 ring=vec2((p.y+1.047)/.329,0.);
    ring.y=(p.z+.125-.025*ring.x)/.188;
    float t=details.y;
    open=1.;
    if(details.w>1.5){
        // The hull is closed behind the duct. The central cap stands in
        // for its continuation, beyond the reach of a direct solar ray.
        // Fade to the weak return from a carbon-coated bore at that join.
        open=smoothstep(.724,.932,length(ring));
        base=vec3(.014,.012,.011);
        rough=.74;
        metal=0.;
        return;
    }
    float roll=step(.5,details.w);
    float scale=grimeWave(p,pixel,vec3(19.,33.,-24.))*.65
               +grimeWave(p,pixel,vec3(-45.,78.,56.))*.35;
    float heat=clamp(.19+.55*mix(t,1.,roll)-.13*ring.x+.11*scale,0.,1.);
    // The thin oxide takes on a straw, then a blue-grey cast. A polished
    // bead catches light at the rim between the two more matte surfaces.
    vec3 oxide=mix(vec3(.242,.192,.141),vec3(.128,.134,.152),smoothstep(.19,.85,heat));
    float bead=roll*4.*t*(1.-t);
    float deposit=roll*smoothstep(.40,1.,t);
    base=mix(oxide+vec3(.118,.107,.088)*bead,vec3(.024,.020,.018),deposit);
    metal=mix(.82,.08,deposit);
    rough=mix(.41+.045*scale-.094*bead,.64,deposit);
}

void main(){
    bool rearPass=craft.engine.w>1.5;
    mat3 axes=bodyAxes();
    vec3 from=rearPass?craft.origin.xyz+axes*rear.centre.xyz:vec3(0.);
    vec3 rawN=normalize(normal);
    vec3 nx=dFdx(rawN),ny=dFdy(rawN);
    float curvature=(dot(nx,nx)+dot(ny,ny))*(1./12.);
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
    float rough=.484,metal=0.,ductOpen=1.;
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
    else if(material==EXHAUST)pythonOutlet(p,pixel,base,rough,metal,ductOpen);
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
            walkway=(1.-smoothstep(1.05,2.35,abs(p.x)))*smoothstep(-1.65,-.85,p.y)*(1.-smoothstep(-.05,.65,p.y));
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
        // The prepared gradient map already carries orange peel. Keep
        // the broader distortion from handling without a second layer
        // of full-strength diagonal waves crossing all the paintwork.
        n=normalize(n+axes*(.27*ew.normalPerturb));
        base*=ew.albedoMult;
        // Carrier-salt UV chalking on sun-baked upper enamel without washing out dark codes.
        float luma=dot(base,vec3(.2126,.7152,.0722));
        float chalkMask=ew.chalk*smoothstep(.02,.18,luma);
        base=mix(base,mix(base,vec3(.23,.245,.25),.34),chalkMask*.34);
        rough=clamp(rough+.82*ew.roughDelta,.26,.88);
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
    // skin() also evaluates the two projected exhaust plumes and the
    // wall deposit in airWear. This is the only coat of soot on the hull.
    if(material<=FINLET)skin(base,rough,metal,n,ao,p,localN,pixel);
    if(!rearGlass){
        // Integrate unresolved curvature of the smooth mesh before
        // applying the BRDF. Avoid differentiating a filtered bump map.
        float a=rough*rough;
        rough=sqrt(sqrt(min(1.,a*a+min(curvature,.16))));
    }
    float fresnel=material==HAIR?.014:material==COMPLEXION?.019:material==CORNEA?.024:.042;
    vec3 f0=mix(vec3(fresnel),base,metal);
    float nv=max(.001,dot(n,v)),nl=max(0.,dot(n,sun.xyz));
    // Loss at the dielectric surface limits diffuse energy escaping at
    // grazing incidence. The convex rear mirror is a separate optical path.
    vec3 reflectedFraction=rearGlass?f0:airframeDFG(f0,nv,rough);
    vec3 diffuse=base*(1.-metal)*(paintedSkin?1.-reflectedFraction:vec3(.96));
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
    vec3 ground=skyEnergy<.998?lowerHemisphere(rawN):vec3(0.);
    vec3 skyIrradiance=mix(ground,meanSky(n,horizontal,clearSky),skyEnergy);
    vec3 beam=vec3(0.);
    // Exact terminator & shadow short-circuit: skip cloudLight, airLight,
    // multi-gather cockpitMap/aircraftMap PCF, and GGX specular on back-lit or shadowed faces.
    if(nl>0.&&dot(geomN,sun.xyz)>0.){
        float vis=ductOpen*cloudLight(cloudXY,cloudZ);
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
    vec3 sheen=image*reflectedFraction;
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
