#include "metal.glsl"
#include "lettering.glsl"
#include "cockpit_dials.glsl"
#include "cockpit_finish.glsl"
#include "cockpit_alloy.glsl"
#include "cockpit_cloth.glsl"
#include "seat_fabric.glsl"
#include "cockpit_lights.glsl"
layout(early_fragment_tests) in;
layout(location=5) in float skyShift;
#ifdef PANEL_STAGE
layout(location=6) in vec4 exteriorFlux;
layout(location=7) flat in float terrainGate;
layout(location=8) in float skyOpening;
#endif

vec3 enamel(int code,vec3 base) {
    const vec3 lut[14]=vec3[14](
        vec3(.009,.010,.011),vec3(.432,.016,.009),vec3(.799,.444,.023),
        vec3(.693,.65,.518),vec3(.098,.099,.063),vec3(.125,.048,.023),
        vec3(.096,.107,.116),vec3(.389,.413,.421),vec3(.499,.293,.086),
        vec3(.014,.108,.038),vec3(.69,.146,.018),vec3(.071,.117,.157),
        vec3(.379,.312,.194),vec3(.024,.033,.021));
    return code>=1&&code<=14?lut[code-1]:base;
}

// Exact 5-gather unanimous-cross early-out for cockpitMap (scale > 1), matching
// shadowContour() on every edge texel while skipping the 4 diagonal gathers on
// fully sunlit or deep-shadowed instrument panels, dials, and consoles.
float cockpitShadowContour(sampler2D atlas,vec3 q,float size,float nl,vec2 rise,
                           vec2 f,vec4 tilt,vec4 mask,vec4 height,float raw,float area,float scale){
    if(area>=.75)return raw;
    vec2 c=floor(q.xy*size-.5)+1.;
    vec4 l=vec4(1.,2.,2.,1.)-f.x,r=vec4(1.,0.,0.,1.)+f.x;
    vec4 b=vec4(2.,2.,1.,1.)-f.y,t=vec4(0.,0.,1.,1.)+f.y;
    vec3 sum=shadowMoments(vec4(4.),mask,height);
    sum+=shadowQuartet(atlas,c,size,vec2(-2,0),tilt,rise,q.z,nl,2.*l);
    sum+=shadowQuartet(atlas,c,size,vec2(2,0),tilt,rise,q.z,nl,2.*r);
    sum+=shadowQuartet(atlas,c,size,vec2(0,-2),tilt,rise,q.z,nl,2.*b);
    sum+=shadowQuartet(atlas,c,size,vec2(0,2),tilt,rise,q.z,nl,2.*t);
    if((raw==0.&&sum.x<=.001)||(raw==1.&&sum.x>=47.999))return raw;
    sum+=shadowQuartet(atlas,c,size,vec2(-2,-2),tilt,rise,q.z,nl,l*b);
    sum+=shadowQuartet(atlas,c,size,vec2(2,-2),tilt,rise,q.z,nl,r*b);
    sum+=shadowQuartet(atlas,c,size,vec2(-2,2),tilt,rise,q.z,nl,l*t);
    sum+=shadowQuartet(atlas,c,size,vec2(2,2),tilt,rise,q.z,nl,r*t);
    float mean=sum.x/64.;
    float separated=smoothstep(.32,1.1,sum.y/max(2.,sum.x));
    float support=1.-smoothstep(.55,.75,abs(raw-mean));
    float blend=separated*support*(1.-smoothstep(.3,.75,area));
    float radius=sunRadius*sum.z/max(.001,sum.x*(nl/scale));
    float soft=smoothstep(.85,2.4,radius);
    float threshold=mix(.285,.028,soft);
    return mix(raw,smoothstep(threshold,1.-threshold,mean),blend);
}

float cockpitSunAt(sampler2D atlas,vec3 p,vec3 n,float area,float scale){
    float nl=dot(n,sun.xyz);
    if(nl<=0.)return 0.;
    float size=float(textureSize(atlas,0).x);
    float metre=1./(lightX.w*size*scale);
    float slope=sqrt(max(0.,1.-nl*nl));
    vec3 q=lightSpace(p+n*(.25*slope*metre));
    q.xy=cockpitProjection(q.xy);
    vec2 gridPos=q.xy*size-.5;
    vec2 f=fract(gridPos);
    vec4 depth=textureGather(atlas,(floor(gridPos)+1.)/size);
    vec4 dx=vec4(0.,1.,1.,0.)-f.x;
    vec4 dy=vec4(1.,1.,0.,0.)-f.y;
    vec2 rise=vec2(dot(n,lightX.xyz),dot(n,lightY.xyz))/lightX.w;
    vec4 tilt=dx*rise.x+dy*rise.y;
    vec4 distanceToPlane=(depth-q.z)*(size*scale*nl)+tilt;
    const float bias=.16;
    vec4 mask=step(vec4(1e-8),depth)*smoothstep(vec4(bias),vec4(2.*bias),distanceToPlane);
    vec2 row=mix(mask.wx,mask.zy,f.x);
    float blocked=cockpitShadowContour(atlas,q,size,nl*scale,rise,f,tilt,mask,distanceToPlane,
                                       mix(row.x,row.y,f.y),area,scale);
    return 1.-movingOcclusion(atlas,q,size,nl,rise,depth,mask,f,blocked,scale);
}

float aircraftSunFast(vec3 p,vec3 n,vec2 coordinate,float size,float area){
    float local=1.,outer=1.;
    if(craft.origin.w>.5&&textureSize(cockpitMap,0).x>1){
        vec2 d=abs(cockpitProjection(coordinate)-.5);
        float radius=max(d.x,d.y);
        if(radius<.49){
            float ratio=focusScale()*float(textureSize(cockpitMap,0).x)/size;
            local=cockpitSunAt(cockpitMap,p,n,area*ratio*ratio,focusScale());
            if(radius<=.43)return local;
            outer=smoothstep(.43,.49,radius);
        }
    }
    // Exterior chase views of the distant interior use 1-gather PCF (area = 1.),
    // keeping only a single shadowContour instance live in panel.frag.
    return mix(local,aircraftSunAt(aircraftMap,p,n,1.,1.),outer);
}

vec3 bulb(int id,out float lit) {
    lit=float(id>=3&&id<=5);
    if(id==11)return vec3(.079,.003,.001);
    if(id==12)return vec3(.014,.007,.028);
    int hue=id%3;
    if(id>=6) {
        float h=-1.-craft.engine.w;
        hue=id==6?2:id==7?1:id==8?0:id==9?1:0;
        if(h>=0.&&h<=1219.2) {
            float feet=h/.3048;
            lit=float(id==6?feet>80.:id==7?feet>=70.&&feet<=80.:id==8&&feet<70.);
        }
        if(id==10)lit=float(craft.rotors.z<450.);
    }
    return hue==1?vec3(.005,.145,.041):hue==2?vec3(.331,.139,.009):vec3(.311,.006,.003);
}

void main() {
    vec3 n=normalize(normal),v=normalize(-relative);
    vec2 dx=dFdx(details.xy),dy=dFdy(details.xy);
    vec2 px=abs(dx)+abs(dy);
    float pixel=max(max(px.x,px.y),1.e-6);
    vec3 stepSize=fwidth(localPos),rx=dFdx(relative),ry=dFdy(relative);
    vec3 nx=dFdx(n),ny=dFdy(n);
    float normalVariance=(dot(nx,nx)+dot(ny,ny))*(1./12.);
    int id=int(round(details.w));
    bool fabric=material==LEATHER&&(id==13||id==15||seatCloth(id));
    float ao=details.z;
    vec3 base=vec3(.017,.020,.023);
    float rough=.541,metal=.08;
    vec3 glow=vec3(0);
    vec3 geomN=n*(gl_FrontFacing?1.:-1.);
    float geomNl=dot(geomN,sun.xyz);
    // Evaluate projected shadow-map differential in uniform control flow before
    // any fragment-dependent solar terminator or shadow early-out.
    vec2 shadowCoord=lightSpace(relative).xy;
    float shadowSize=float(textureSize(aircraftMap,0).x);
    vec2 shadowUv=shadowCoord*shadowSize;
    float shadowArea=abs(determinant(mat2(dFdx(shadowUv),dFdy(shadowUv))));
    float z=grid.eye.z+relative.z;
#ifdef PANEL_STAGE
    vec3 dome=exteriorFlux.xyz;
    // The entire sheared footprint is below or above the two solar
    // limbs, or the skyline must be resolved at the actual fragment.
    float beamGate=exteriorFlux.w>0.
        ?exteriorFlux.w*(terrainGate<0.?airLight(occlusion,gridPoint(grid,relative.xy),z):terrainGate)
        :0.;
#else
    float skyOpening;
    vec3 dome=cloudAmbient(relative.xy,z,skyOpening);
    float beamGate=cloudLight(relative.xy,z);
    if(beamGate>0.)beamGate*=airLight(occlusion,gridPoint(grid,relative.xy),z);
#endif
    // Single derivative-safe shadow callsite: skips all cockpitMap/aircraftMap PCF
    // whenever the geometric face is back-lit or blocked by clouds/terrain, while
    // keeping only one inlined copy of cockpitShadowContour in panel.frag.
    float unblocked=(geomNl>0.&&beamGate>0.)
        ?aircraftSunFast(relative,geomN,shadowCoord,shadowSize,shadowArea):0.;
    if(material==DIAL) {
        vec2 surface=2.*details.xy-1.;
        vec3 tangent=normalize(rx*dy.y-ry*dx.y)*sign(dx.x*dy.y-dx.y*dy.x);
        vec3 bitangent=cross(n,tangent);
        vec2 off=vec2(dot(tangent,v),dot(bitangent,v));
        float nv=max(.18,dot(n,v));
        // Recessed card viewed through a thin, almost planar crystal.
        // Include refraction through the glass and the air to the card.
        vec2 refracted=off*(.028*inversesqrt(1.31+nv*nv));
        vec2 gap=off*(.048/nv);
        vec2 card=id==STANDBY?surface:surface-refracted-gap;
        // The hand is in front of the scale. Project its shadow from
        // direct sunlight when visible and the canopy opening in shade.
        float incidence=max(dot(n,sun.xyz),0.);
        float sunFlux=direct.g*beamGate*unblocked*incidence;
        float hard=sunFlux/max(1.e-7,sunFlux+pi*dome.g*details.z);
        vec2 key=vec2(dot(tangent,sun.xyz),dot(bitangent,sun.xyz))/max(.12,incidence);
        vec3 projectionOffset=vec3(.022*mix(vec2(0.,.76),key,hard),mix(.038,.004,hard));
        base=facePaint(id,card,2.*dx,2.*dy,gap*.46,projectionOffset);
        if(id!=STANDBY) {
            float r=length(card);
            base=mix(base,vec3(.006,.007,.008),smoothstep(.95,1.,r));
            n=normalize(n+.022*(surface.x*tangent+surface.y*bitangent));
        }
        rough=.156;
        metal=0.;
        crystal(id,surface,card,2.*dx,2.*dy,tangent,bitangent,base,rough,n);
    } else if(material==LIGHT) {
        float lit;
        base=bulb(id,lit);
        // Preserve the filter chromaticity and independently dim the
        // signal lamps, which must remain visible in daytime.
        float lux=dot(ambient.rgb*pi+direct.rgb*max(sun.z,0.),photopic)*solarLux;
        float cd=clamp(.05*lux,.45,2100.);
        glow=base*(lit*cd/(solarLux*dot(base,photopic)));
        base*=mix(.31,.77,lit);
        // Subtle aged warning-lamp jewel dust rim & fine cleaning scuffs.
        vec3 lampNoise = microNoiseGrad(localPos.xz * 260. + float(id) * 3.1);
        float rimDust = smoothstep(.78, .35, ao) * (.5 + .5 * lampNoise.x);
        base = mix(base, vec3(.075, .071, .062), rimDust * .22 * (1. - lit * .7));
        rough=.161 + .09 * rimDust + .025 * lampNoise.x;
        metal=0.;
    } else if(material==SCREWS) {
        fastener(details.xy,px,base,rough,metal,n,ao);
    } else if(material==PLACARD) {
        float ink=letter(uint(id),(details.xy-.5)*vec2(8.9,14.),pixel*12.,.72);
        // Aged 1950s stencilled/engraved cockpit placard: subtle warm patina,
        // micro-chipped ink wear, and dusty matte backing plate.
        float stepM = max(1.e-5, length(stepSize));
        vec3 plateN = microNoiseGrad(localPos.xy * 185. + localPos.z * 97.);
        float keepInk = exp2(-2.3732 * (680. * stepM) * (680. * stepM));
        vec3 inkWear = keepInk > .01 ? microNoiseGrad(localPos.xy * 680. - localPos.z * 313.) : vec3(0.);
        float age = fract(float(id) * .381966 + .29);
        float chip = smoothstep(.52, .88, inkWear.x) * keepInk * .32;
        float wornInk = ink * (1. - chip);
        vec3 plateCol = vec3(.014,.015,.017) * (1. + .22 * plateN.x)
                      + vec3(.008,.0075,.0065) * smoothstep(.82, .35, ao) * (.5 + .5 * plateN.x);
        vec3 inkCol = mix(ivory, ivory * vec3(1.02, .94, .78), .15 + .35 * age)
                    * (.92 + .12 * inkWear.x * keepInk);
        base=mix(plateCol, inkCol, wornInk);
        rough=mix(.46 + .08 * plateN.x, .64, wornInk);
    } else if(material==REFLECTOR) {
        base=vec3(.024,.048,.052);
        rough=.172;
        metal=.81;
    } else {
        if(material==STEEL) {base=vec3(.367,.397,.41);rough=.298;metal=.91;}
        else if(material==DARK) {base=vec3(.008,.009,.01);rough=.64;metal=0.;}
        else if(material==INSTRUMENT) {base=vec3(.022,.024,.026);rough=.397;metal=.41;}
        else if(material==ROCKER) {base=vec3(.012,.011,.010);rough=.292;metal=.02;}
        else if(material==LEATHER) {base=vec3(.022,.018,.016);rough=.615;metal=.0;}
        else if(material==TEXTURE_PLATE) {base=vec3(.024,.028,.031);rough=.63;}
        else if(material==SEAT_FRAME) {base=vec3(.033,.039,.037);rough=.48;metal=.22;}
        base=enamel(id,base);
        if(id==8||id==9){metal=.883;rough=.317;}
        if(material==SEAT_FRAME&&id==15) {
            float k=details.x+details.y*33., dk=px.x+33.*px.y;
            float wave=.5+.5*clamp(sin(circle*k)/max(.001,dk*circle),-1.,1.);
            base=mix(vec3(.013),enamel(3,base),mix(wave,.5,smoothstep(.33,1.,dk)));
        }
        if(material==ROCKER&&id==15) {
            float f=1.-smoothstep(.21,.89,px.x*36.);
            float flutes=sin(circle*36.*details.x);
            float dust=max(0.,-flutes)*f;
            float rub=max(0.,flutes)*f;
            base=base*(1.+.45*f*flutes)+vec3(.009,.0085,.0075)*dust;
            rough=clamp(rough+.065*dust-.045*rub,.20,.88);
        }
        if(material==ROCKER&&id==37) {
            float r=length(details.xy-.5);
            float lip=stripe(r-.374,.014,pixel);
            float ring=.5+.5*cos(r*circle*23.)*exp2(-2.37*23.*23.*pixel*pixel);
            base=vec3(.019,.017,.016)*(1.-.52*lip+.13*ring)+vec3(.007,.0065,.0055)*lip;
            rough=.484+.046*ring+.09*lip;
        }
        if(fabric&&!seatCloth(id)) {
            base=webbing(id,id==15?enamel(5,base):base,localPos,stepSize,transpose(bodyAxes())*n);
            metal=0.;
        }
        // Machined steel & brass switch nuts, toggle bats, and alloy hardware:
        // fine brushed turning grain, oil-tarnish patina, and handling scratches.
        if(material==STEEL||id==8||id==9) {
            vec3 ln = transpose(bodyAxes()) * n;
            vec3 an = abs(ln);
            vec2 mUv = (an.x >= an.y && an.x >= an.z) ? localPos.yz
                     : (an.y >= an.z) ? localPos.zx : localPos.xy;
            float mStep = max(1.e-5, length(stepSize));
            vec3 tarnish = microNoiseGrad(mUv * 38. + float(id) * 1.7);
            float keepB = exp2(-2.3732 * (920. * mStep) * (920. * mStep));
            vec3 brush = keepB > .01 ? microNoiseGrad(vec2(mUv.x * 920., mUv.y * 85.)) : vec3(0.);
            float mSc = mStep < .0022 ? microScratchLayer(mat2(.82, -.57, .57, .82) * mUv,
                                                          vec2(.006, .026), .00012, mStep, .32).x : 0.;
            float crev = smoothstep(.85, .32, ao);
            float oilPatina = clamp(.24 + .32 * tarnish.x + .45 * crev, 0., 1.);
            vec3 tarnishTint = (id == 9) ? vec3(.58, .50, .36) : vec3(.68, .67, .63);
            base *= mix(vec3(1.), tarnishTint, .42 * oilPatina) * (1. + .075 * brush.x * keepB + .14 * mSc);
            rough = clamp(rough + .13 * oilPatina - .07 * mSc + .04 * brush.x * keepB, .15, .56);
        }
    }
    if(seatChart(id))seatFinish(id,base,rough,metal,n,ao,dx,dy,rx,ry);
    else if(material==PANEL||material==INSTRUMENT||material==TEXTURE_PLATE||
       (material==LEATHER&&!fabric)||material==ROCKER||material==SEAT_FRAME||material==DARK)
        panelFinish(id,px,base,rough,metal,n,ao);
    if(material==INSTRUMENT&&id==38)
        fluting(144.,.42,smoothstep(.195,.26,details.y),dx,dy,rx,ry,base,rough,n);
    if(material==ROCKER&&id==39)
        fluting(32.,.58,1.,dx,dy,rx,ry,base,rough,n);
    if(id>=32&&id<=39&&(material==INSTRUMENT||material==ROCKER||material==TEXTURE_PLATE||material==PANEL)) {
        vec2 rate=id==33?vec2(1.13):id==34||id==38?vec2(5.,1.):id>=37?vec2(1.,20.):vec2(7.5,4.);
        vec4 sampleCoat=textureGrad(finishMap,rate*details.xy,rate*dx,rate*dy)*255.-vec4(128.,128.,128.,53.);
        base*=1.+clamp(dot(sampleCoat,vec4(.002,.003,.021,.005)),-.47,.65);
        rough=clamp(rough+.0021*sampleCoat.w,.209,.88);
    }
    // The pixel integrates curvature on small raised fasteners. Fold
    // normal variation into GGX width instead of clipping bright glints.
    float a=rough*rough;
    rough=sqrt(sqrt(min(1.,a*a+min(normalVariance,.16))));
    vec3 f0=mix(vec3(material==DIAL?.064:.036),base,metal);
    float nv=max(.0001,dot(n,v)),nl=max(0.,dot(n,sun.xyz));
    float directFactor=beamGate*unblocked*nl;
    vec3 diffuse=base*((1.-metal)*.964);
    float skyW=aircraftSky(n.z,details.z,skyShift);
    vec3 ground=vec3(.057,.062,.047)*max(.0,sun.z)/pi;
    float lowNeed=max(1.-skyW,.25-n.z);
    if(lowNeed>.06){
        // Live lower-hemisphere upward terrain, snow & fjord water bounce from the
        // per-frame surroundings paraboloid (direct coarse-mip lower-face fetch, zero seam branch).
        vec3 downDir=normalize(vec3(n.xy*.68,min(n.z,-.18)-.28));
        vec2 pUv=downDir.xy*(probeScale/(1.-downDir.z));
        vec3 envDown=textureLod(surroundings,vec2(.75+.25*pUv.x,.5+.5*pUv.y),3.).rgb;
        vec3 dynGround=min(envDown,vec3(.34))*(.46+.34*details.z);
        // Subtle animated water-glint bounce shimmer when banking low over sunlit water/fjords.
        float agl=-1.-craft.engine.w;
        if(agl>0.&&agl<700.&&sun.z>.04&&beamGate>.01){
            float waterChroma=smoothstep(.02,.18,(envDown.b-envDown.r)/max(.004,envDown.b+envDown.r));
            if(waterChroma>.01){
                float glintAlign=max(0.,dot(n,normalize(vec3(sun.xy,-sun.z))));
                float lowAlt=smoothstep(680.,55.,agl);
                float t=options.x;
                float ripple=.62+.38*(.55*sin(dot(localPos,vec3(4.7,6.3,3.1))+t*3.1)
                                     +.45*sin(dot(localPos,vec3(-6.1,3.9,5.2))-t*4.4));
                dynGround+=direct.rgb*(lowAlt*beamGate*waterChroma*glintAlign*glintAlign*ripple*.042*details.z);
            }
        }
        ground=mix(ground,dynGround,smoothstep(.06,.24,lowNeed));
    }
    vec3 skyIrradiance=mix(ground,meanSky(n,dome,skyOpening),skyW);
    vec3 lobe=vec3(0.),sheen;
    if(fabric) {
        vec3 tint=clothFuzzTint(base,cockpitClothFuzz);
        diffuse=base*(1.-.75*tint);
        if(directFactor>0.)lobe=tint*fibreLobe(n,v,sun.xyz,nv,nl);
        sheen=skyIrradiance*tint*fibreIntegral(nv);
    }else{
        if(directFactor>0.) {
            lobe=specular(n,v,f0,rough);
            if(material==DIAL) {
                lobe+=crystalScratchGlint(n,v,sun.xyz);
                // Delicate sunlit dust-film forward/diffuse scatter on the outer glass.
                lobe+=vec3(.09,.085,.074)*dialDustHaze*(.25+.75*pow5(1.-nv));
            }
        }
        vec3 reflected=reflect(-v,n);
        vec3 fresnel=mix(f0,vec3(1.-rough),pow5(1.-nv));
        float opening=reflectionAccess(reflected,rough);
        // Skip the surroundings panorama fetch when reflected rays stay inside the tub.
        vec3 probe=opening>0.?environment(reflected,rough):vec3(0.);
        sheen=mix(ambient.rgb*.059,probe,opening)*fresnel;
    }
    vec3 beam=directFactor>0.?direct.rgb*directFactor*(diffuse/pi+lobe):vec3(0.);
    // Interreflection from the cabin surfaces. Integrate the upper lobe
    // of incident flux, including the sun before local self-shadowing.
    // The constants fit diffuse transfer in the actual neutral cockpit.
    float openingFraction=details.z;
    vec3 skyFlux=dome+direct.rgb*(beamGate*max(0.,sun.z)/pi);
    glow+=localLight(n,diffuse,id,skyFlux);
    vec3 bounce=(1.-openingFraction)*((.0013+.0433*openingFraction)*skyFlux+
                                     .024*openingFraction*ground);
    color=vec4(glow+beam+(skyIrradiance*diffuse+sheen)*ao+bounce*diffuse,-1./gl_FragCoord.w);
}
