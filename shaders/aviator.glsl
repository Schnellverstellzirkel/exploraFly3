#include "cockpit_cloth.glsl"

// Fixed material coordinates survive both hinge rotation and the bend
// blends. Widths below are in metres, including the thread pitch.
float pilotLine(float d, float halfWidth, float pixel){
    float w=max(1.e-6,pixel);
    return clamp((halfWidth+.5*w-abs(d))/w,0.,min(1.,2.*halfWidth/w));
}
float pilotWave(float phase, float footprint) {
    return sin(6.2831853*phase)*exp2(-2.3732*footprint*footprint);
}
float pilotNoise(vec2 p){
    uvec2 cell=uvec2(ivec2(floor(p)));
    const uint a=1597334677u,b=3812015801u;
    uvec4 h=cell.x*a+cell.y*b+uvec4(0u,a,b,a+b);
    h^=h>>16u;
    h*=2246822519u;
    h^=h>>13u;
    vec4 values=vec4(h>>8u)*(1./16777216.)-.5;
    vec2 f=fract(p);
    vec2 w=f*f*(3.-2.*f);
    vec2 row=mix(values.xz,values.yw,w.x);
    return mix(row.x,row.y,w.y);
}

// A covered seam has a dark folded edge and a lockstitch just inside.
// Once a stitch cycle is too small to resolve, keep its average coverage.
float pilotStitch(float distanceM,vec2 chart,vec2 pixel){
    float edge=pilotLine(distanceM,.0008,pixel.x);
    float thread=pilotLine(distanceM-.0021,.00038,pixel.x);
    float stitch=pilotWave(chart.y/.0034,pixel.y/.0034);
    return 1.-.39*edge+thread*(.15+.22*stitch);
}

// Use the physical height field before footprint filtering. This keeps
// the gradient free of nested derivatives at triangle edges.
void pilotBump(inout vec3 n,float h,float keep){
    vec3 dx=dFdx(relative),dy=dFdy(relative);
    vec3 a=cross(dy,n),b=cross(n,dx);
    float det=dot(dx,a);
    vec3 slope=dFdx(h)*a+dFdy(h)*b;
    n=normalize(n-slope*(keep*sign(det)/max(1.e-14,abs(det))));
}
// A U-shaped return in the upper thread is visible at each needle
// puncture. Both projected widths approach their mean coverage.
float lockStitch(float d,float run,float width,float pixel){
    float row=pilotLine(d,.000391,width);
    float phase=fract(run/.0032)-.5;
    float turn=.179+(exp2(-142.*phase*phase)-.179)*
                   (1.-smoothstep(.00041,.0024,pixel));
    float thread=pilotLine(d,.000206,width);
    return 1.+.92*thread*(1.-.91*turn)-(.14+.34*turn)*row;
}

// 1951 overall. A turned glove pocket and two narrow pencil sleeves.
// The outer lockstitch sits in a puckered sewing channel. Above it,
// a separate horizontal row holds the doubled return at the mouth.
float pocketFace(int kind,vec2 p,vec2 pixel,inout vec3 base){
    vec2 h=kind==24?vec2(.059,.066):vec2(.018,.064);
    vec2 edge=h-abs(p);
    float mouth=p.y+h.y;
    bool longEdge=edge.x<edge.y;
    float d=min(edge.x,edge.y);
    float run=longEdge?p.y:p.x;
    vec2 pitch=longEdge?pixel:pixel.yx;
    float dart=mouth-.020;
    float inset=min(edge.x,h.y-p.y)-.0069;
    float nearest=lockStitch(d-.0019,run,pitch.x,pitch.y);
    float row=abs(dart)<abs(inset)?lockStitch(dart,p.x,pixel.y,pixel.x)
                                  :lockStitch(inset,run,pitch.x,pitch.y);
    float turn=pilotLine(d,.00076,pitch.x);
    float fold=pilotLine(dart,.00083,pixel.y);
    float wear=exp2(-d*d*29500.);
    float pinch=exp2(-163000.*(d-.0046)*(d-.0046));
    float pull=p.x*3.+p.y;
    float pucker=sin(587.*run+sin(73.*run)+101.*d);
    float near=1.-smoothstep(.003,.007,pitch.y);
    float mouthEdge=exp2(-dart*dart*111000.);
    float fan=sin(97.*pull+2.*sin(151.*p.y))*exp2(-2620.*mouth*mouth);
    base*=nearest*row*(1.+.39*wear-.58*turn-.19*fold-.34*pinch
                      +.115*near*wear*pucker+.127*fan-.09*mouthEdge);
    return .00063*wear*pucker-.00051*pinch+.00065*fan-.00048*mouthEdge;
}
// Port and starboard straps have independent length charts. The
// photographed parachute strap carries a vertical maker's stamp.
float shoulderSeam(int kind,vec2 p,vec2 pixel,float starboard,float nap,inout vec3 base){
    float width=kind==2?.0209:kind==16?.0234:kind==28?.0215:.0217;
    float d=width-abs(p.x);
    float wear=exp2(-47000.*d*d);
    float wale=pilotWave(p.y/.0027,pixel.y/.0027);
    float seat=pilotLine(d-.00245,.00073,pixel.x);
    float line=lockStitch(d-.00245,p.y,pixel.x,pixel.y);
    float rib=pilotLine(d-.00076,.00047,pixel.x);
    base*=line*(1.+.104*wale+.157*wear+.171*rib-.26*seat);
    if(kind==2&&starboard>0.){
        float row=(.328-p.y)/.018;
        float px=max(pixel.x,pixel.y)*(11.6/.0135);
        if(row>=0.&&row<5.&&abs(p.x)<.009&&px<7.){
            const uint codes[]=uint[](73u,82u,86u,73u,78u);
            vec2 q=vec2(p.x,.018*(.5-fract(row)));
            float ink=letter(codes[int(row)],q*(11.6/.0135),px,.8);
            base*=1.-(.78+.20*nap)*ink*(1.-smoothstep(3.,7.,px));
        }
    }
    if(kind==28||kind==29){
        float top=kind==28?.218:.093;
        float end=min(p.y,top-p.y);
        float hem=lockStitch(end-.004,p.x,pixel.y,pixel.x);
        float line2=lockStitch(d-.0059,p.y,pixel.x,pixel.y);
        float crossRun=kind==28?.057:.038;
        float r=p.y-.008;
        if(r>=0.&&r<crossRun&&d>.004) {
            float diagonal=abs(p.x)-(width-.004)*abs(2.*r/crossRun-1.);
            line2*=lockStitch(diagonal,p.y,pixel.x+pixel.y,pixel.y);
        }
        base*=hem*line2*(1.-.24*pilotLine(end,.0011,pixel.y));
    }
    float rolling=sin(363.*p.y+11.*p.x);
    return .00021*wear*rolling-.00028*exp2(-954000.*(d-.00245)*(d-.00245));
}

void oxidisedSlide(vec2 p,inout vec3 base,inout float rough,inout float metal){
    vec2 chart=p*vec2(.016,1.);
    float pixel=max(fwidth(chart.x),fwidth(chart.y));
    float wear=pilotNoise(chart*vec2(2083.,102.));
    float rub=pilotNoise(chart*vec2(6128.,1347.))*(1.-smoothstep(.00018,.00085,pixel));
    // Directional strap-sliding scratches and burnished steel rub edges.
    float slideSc = pixel < .0016
        ? microScratchLayer(chart.yx, vec2(.0038, .018), .00011, pixel, .46).x : 0.;
    float edgeRub = smoothstep(.18, .48, abs(fract(p.x) - .5));
    float polish=clamp(.24+.54*wear+.33*rub+.32*edgeRub+.48*slideSc,0.,1.);
    base=mix(vec3(.068,.072,.068),vec3(.36,.345,.308),polish);
    rough=clamp(.485-.265*polish-.05*slideSc,.17,.62);
    metal=mix(.84,.94,polish);
}

#ifdef PILOT_YARN
layout(binding=17) uniform sampler2D pilotYarn;
#endif

// Project the mean slope in metres into the moving surface. Derivatives
// of the garment blend and resolved yarn share one reciprocal Jacobian.
void clothBump(inout vec3 n,vec2 h){
    vec3 dx=dFdx(relative),dy=dFdy(relative);
    vec3 a=cross(dy,n),b=cross(n,dx);
    float det=dot(dx,a);
    vec3 g=h.x*a+h.y*b;
    n=normalize(n-g*(sign(det)/max(1.e-14,abs(det))));
}
void coverallFabric(int kind,float side,inout vec3 n,inout vec3 base,inout float rough){
    bool belt=kind==2||kind==16||kind==28||kind==29;
    float width=kind==11?.371:kind==12?.486:kind==6?.302:.961;
    vec2 p=details.xy;
    if(!belt&&kind<22)p.x*=width;
    vec2 pixel=fwidth(p);
    float footprint=max(pixel.x,pixel.y);
    // Ends and picks per inch, with thirty-two cells in a periodic tile.
    vec2 count=belt?vec2(38.,32.):vec2(120.,66.);
    vec2 scale=count/(32.*.0254);
    vec2 dx=dFdx(p),dy=dFdy(p);
    float nap=pilotNoise(p*71.);
    float fleck=pilotNoise(p*vec2(288.,557.));
    vec2 shift=vec2(.00067*nap-.00008*fleck,.00012*fleck+.00019*nap);
#ifdef PILOT_YARN
    vec4 ply=textureGrad(pilotYarn,(p+shift)*scale,dx*scale,dy*scale);
#else
    vec4 ply=vec4(128.,128.,128.,32.)/255.;
#endif
    vec2 g=(ply.rg*255.-128.)*(1./127.);
    rough=max(0.,(ply.a*255.-1.)*(1./254.)-dot(g,g));
    // Cotton fibres are visible only at the last few zoom stops.
    // Two tilted populations follow the spin of each yarn family.
    if(footprint<.000051){
        vec2 q=p+shift;
        float a=pilotNoise(vec2(48400.*q.x-11270.*q.y,6210.*q.y));
        float b=pilotNoise(vec2(48400.*q.y+9680.*q.x,5430.*q.x));
        float fibres=mix(b,a,smoothstep(.363,.606,ply.b));
        float keep=1.-smoothstep(.000009,.000051,footprint);
        base*=1.+.59*fibres*keep;
    }
    float grain=.000036*fleck+.000127*nap;
    nap*=1.-smoothstep(.007,.018,footprint);
    fleck*=1.-smoothstep(.0012,.0038,footprint);
    base*=ply.b*(255./128.)*(1.+.192*nap+.144*fleck);
    float h=0.;
    float edgeProx=0.;
    float wearZone=.30+.25*max(0.,nap);
    if(kind==24||kind==25) {
        h=pocketFace(kind,p,pixel,base);
        vec2 ph=kind==24?vec2(.059,.066):vec2(.018,.064);
        vec2 pe=ph-abs(p);
        float pd=min(pe.x,pe.y);
        float mouth=p.y+ph.y;
        edgeProx=max(exp2(-pd*pd*18000.),exp2(-mouth*mouth*7500.));
        wearZone=clamp(.45+.55*edgeProx,0.,1.);
        // Hand-entry oil darkening just inside the pocket mouth.
        base*=1.-.18*exp2(-mouth*mouth*3800.)*(.5+.5*nap);
    } else if (kind==22||kind==23) {
        float d=(kind==23?.018:.030)-abs(p.x);
        base*=lockStitch(d-.0019,p.y,pixel.x,pixel.y);
        edgeProx=exp2(-d*d*22000.);
        if(kind==22){
            float edge=.325-p.y;
            base*=lockStitch(edge-.0017,p.x,pixel.y,pixel.x);
            base*=1.-.091*pilotLine(edge-.006,.00032,pixel.y);
            edgeProx=max(edgeProx,exp2(-edge*edge*18000.));
        }
        wearZone=clamp(.40+.55*edgeProx,0.,1.);
    } else if(belt) {
        h=shoulderSeam(kind,p,pixel,side,nap,base);
        float bw=kind==2?.0209:kind==16?.0234:kind==28?.0215:.0217;
        float bd=bw-abs(p.x);
        // Strong selvedge edge fray and sweat/oil/buckle-chafe wear along harness webbing.
        edgeProx=exp2(-bd*bd*26000.);
        vec3 strapSoil=microNoiseGrad(vec2(p.x*55.,p.y*12.+side*3.1));
        vec3 chafe=microNoiseGrad(vec2(p.x*160.,p.y*34.-side*2.7));
        float rubPatina=clamp(.30+.42*strapSoil.x+.24*chafe.x+.28*edgeProx,0.,1.);
        wearZone=clamp(.42+.55*edgeProx+.25*rubPatina,0.,1.);
        // Buckle/handling oil darkening and worn chalky selvedge edges.
        base*=mix(vec3(1.),vec3(.74,.71,.64),.34*rubPatina);
        base+=vec3(.028,.026,.022)*edgeProx*smoothstep(-.2,.6,chafe.x);
    }else{
        float d=width*(.25-abs(details.x-.5));
        float a=abs(d);
        float contact=exp2(-63000.*d*d);
        float fade=exp2(-3900.*d*d);
        float tuck=sin(383.*p.y+92.*d+1.41*sin(83.*p.y));
        float tooth=lockStitch(a-.0024,p.y,pixel.x,pixel.y);
        float fold=lockStitch(a-.0054,p.y,pixel.x,pixel.y);
        base*=tooth*fold*(1.-.22*contact-.41*pilotLine(d,.00072,pixel.x)
                       +fade*(.164+.097*tuck*(1.-smoothstep(.004,.008,pixel.y))));
        edgeProx=exp2(-a*a*14000.);
        if(kind!=6){
            float along=kind==0?p.y-1.11:p.y;
            float dart=sin(6.2831853*details.x);
            float grip=.5+.5*cos(6.2831853*details.x);
            float crease=sin(204.*p.y+3.1*dart+1.61*sin(69.*p.y));
            float gather=sin(143.*p.y-4.*dart+1.11*sin(127.*p.x));
            float compression=exp2(-32.*along*along)*(.32+.68*grip);
            h=.00099*(crease+.65*gather)*compression;
            // Washed cotton crease-ridge fading & crease-trough soil darkening.
            float crestFade=max(0.,crease+.4*gather)*compression;
            float troughSoil=max(0.,-(crease+.4*gather))*compression;
            wearZone=clamp(.32+.48*edgeProx+.55*compression,0.,1.);
            base*=1.+.16*crestFade-.14*troughSoil;
        } else {
            // Mae West life-jacket duck canvas: salt-water/sweat mottling,
            // dark harness-chafe rubbing, and scuffed pale fold creases.
            vec3 mwSoil=microNoiseGrad(p*19.+vec2(3.1,-1.4));
            vec3 mwFine=microNoiseGrad(p*78.+vec2(-6.2,4.8));
            float chafeBand=smoothstep(-.15,.65,mwSoil.x+.45*mwFine.x);
            float scuffCrease=smoothstep(.45,.88,abs(mwFine.x))*(1.-smoothstep(.0015,.006,footprint));
            wearZone=clamp(.48+.42*chafeBand+.35*edgeProx,0.,1.);
            base*=mix(vec3(1.),vec3(.70,.66,.54),.36*chafeBand);
            base=mix(base,vec3(.56,.44,.22),.24*scuffCrease);
        }
        h+=.00062*fade*tuck-.00083*contact;
    }

    // Millimetre-scale yarn slubbing, localized pilling, and footprint-filtered
    // curly stray cotton hairs & frayed seam wisps with Charlie-Zeltner fuzz.
    float pill=0.,fibSh=0.,fibFuzz=0.;
    vec2 slSlope=vec2(0.),fibSlope=vec2(0.);
    float slub=clothSlubAndPill(p,pixel,wearZone,pill,slSlope);
    float fib=clothStrayFibers(p,footprint,edgeProx,fibSh,fibFuzz,fibSlope);
    // Keep stray cotton fibres true to the dyed yarn colour (slightly paler
    // and catching bright grazing rim light through pilotScatter's fuzz lobe).
    vec3 paleLint=base*1.32+vec3(.018,.017,.016);
    base*=1.+slub;
    base*=1.-.26*fibSh;
    base=mix(base,paleLint,clamp(.52*fib+.22*pill,0.,.62));
    cockpitClothFuzz=clamp(fibFuzz+.55*pill+.28*wearZone,0.,1.35);

    h+=grain;
    vec2 dh=vec2(dFdx(h),dFdy(h))*(1.-smoothstep(.005,.016,footprint));
    vec2 microG=slSlope+fibSlope;
    clothBump(n,dh+vec2(dot(g+microG,dx),dot(g+microG,dy)));
}

// The y chart runs along the gauntlet and the digits. Use the same
// leather at the heel and tip, with handling wear on the contact pads.
void gloveLeather(int kind,inout vec3 n,inout vec3 base,inout float rough){
    bool cuff=kind==13;
    float width=cuff?.257:kind==14?.066:.079;
    vec2 p=details.xy*vec2(width,cuff?1.:.104);
    vec2 pixel=fwidth(p);
    float d=width*(.25-abs(details.x-.5));
    float size=max(pixel.x,pixel.y);
    float grain=pilotNoise(p*412.);
    float dye=pilotNoise(p*93.);
    float atten=1.-smoothstep(.0008,.0032,size);
    float wear=cuff?smoothstep(-.075,-.022,p.y):.88;
    float pad=.5-.5*cos(6.2831853*details.x);

    // Soft 1951 lightweight cape-leather (cabretta) micro-surface:
    // (1) ~0.35-0.65 mm domed fine leather grain & sparse follicle pores,
    // (2) soft directional anatomical knuckle/palm flex wrinkles (never
    //     closed topo-contour loops!),
    // (3) stick/throttle oil-patina burnishing vs soft matte suede wear.
    float keepPebble = exp2(-2.3732 * (1450. * size) * (1450. * size));
    float keepMicro  = exp2(-2.3732 * (2800. * size) * (2800. * size));
    float keepCrease = exp2(-2.3732 * (240. * size) * (240. * size));
    vec3 wWarp = microNoiseGrad(p * 130. + vec2(2.7, -4.3));
    vec2 wp = p + .00028 * wWarp.yz;
    vec3 gA = microNoiseGrad(wp * 1450.);
    vec3 gB = microNoiseGrad(mat2(.82, -.57, .57, .82) * wp * 2800. + vec2(11.4, -7.2));
    // Soft domed cabretta pebble relief (gentle micro-dimples, no dark outlines).
    float pebbleDome = (.55 * gA.x + .45 * gB.x) * keepPebble;
    float pore = smoothstep(.72, .94, -gB.x) * keepMicro;

    // Soft directional anatomical compression wrinkles across finger/wrist bends.
    float flexZone = cuff ? smoothstep(-.11, -.008, p.y) : (.45 + .55 * sin(p.y * 85.));
    float flexWave = sin(p.y * 520. + 1.5 * wWarp.x + .85 * sin(p.x * 165.));
    float flexWave2 = sin(p.y * 860. - 1.2 * wWarp.y + .95 * cos(p.x * 240.));
    float wrinkleVal = (.65 * flexWave + .35 * flexWave2) * keepCrease * (.24 + .76 * flexZone);
    // Only the compressed crease troughs darken gently with trapped skin/control oil.
    float creaseDark = smoothstep(.48, .98, -wrinkleVal) * (.30 + .70 * wear);

    // Gentle matte suede scuffing on outer knuckle crowns vs oily palm grip patina.
    float outerCrown = 1. - pad;
    float scuffPatch = smoothstep(.10, .68, wWarp.x + .35 * dye) * outerCrown * (.42 + .58 * wear);
    float scuffLine = size < .0014
        ? microScratchIso(p, .016, .00009, size, .22).x : 0.;
    float soil = clamp(wear * (.21 + .46 * pad + .22 * dye) + .06 * creaseDark, 0., 1.);

    float stitch=pilotStitch(d,p,pixel);
    if(cuff) {
        stitch*=pilotStitch(p.y+.159,p.yx,pixel.yx);
        float draw=(p.y+.069)*149.;
        float elastic=pilotLine(draw,1.,pixel.y*149.);
        stitch*=1.-.092*elastic*(1.+pilotWave(p.x/.004,pixel.x/.004));
    }
    float grainTone = (1. + .11 * grain * atten + .13 * dye * (1. - smoothstep(.003, .012, size))
                           + .052 * pebbleDome)
                    * (1. - .10 * pore - .065 * creaseDark);
    vec3 freshCape = vec3(.554, .498, .403);
    vec3 oiledPatina = vec3(.225, .175, .112);
    vec3 scuffedSuede = vec3(.595, .535, .430);
    base = mix(freshCape, oiledPatina, soil) * stitch * grainTone;
    base = mix(base, scuffedSuede, clamp(.26 * scuffPatch + .24 * scuffLine, 0., .44));

    // Oiled grip pads polish to warm satin; scuffed knuckles & pores stay matte.
    float baseRough = clamp(.57 - .14 * wear * (.4 + .6 * pad) - .07 * dye
                            + .09 * pore + .17 * scuffPatch + .10 * scuffLine, .28, .85);
    float residualVar = .0038 * (1. - keepPebble * keepPebble) + .0016 * (1. - keepCrease * keepCrease);
    float r2 = baseRough * baseRough;
    rough = sqrt(sqrt(clamp(r2 * r2 + residualVar, .015, 1.)));

    float h = .00013 * grain + .00033 * dye
            + .000075 * pebbleDome - .000055 * pore + .00012 * wrinkleVal;
    if(cuff) {
        float draw=(p.y+.069)*24.;
        float curl=sin(6.2831853*details.x);
        h+=.00085*exp2(-draw*draw)*sin(11.*6.2831853*details.x+p.y*156.+curl);
    }
    pilotBump(n,h,max(atten,keepPebble));
}

// The only eyes in the scene are observed through the canopy or the
// convex rear glass. Intersect the refracted view with the moving iris,
// leaving the wet highlight on the outer sphere. Unit radius is 11.12 mm.
void eyeSurface(vec3 n,vec3 v,inout vec3 base,inout float rough){
    vec2 a=pilotEyes.xy;
    vec3 local=vec3(sin(a.x)*cos(a.y),cos(a.x)*cos(a.y),sin(a.y));
    vec3 axis=bodyAxes()*(local+2.*cross(pilotHead.xyz,pilotHead.w*local+cross(pilotHead.xyz,local)));
    vec3 ray=refract(-v,n,1./1.36);
    float t=max(0.,dot(n,axis)-.83)/max(.18,-dot(axis,ray));
    vec3 plane=n+t*ray;
    float r=length(plane-dot(axis,plane)*axis);
    float w=max(.01,.5*fwidth(r));
    float pupil=smoothstep(.15-w,.15+w,r);
    vec3 brown=mix(vec3(.002,.001,.001),vec3(.029,.012,.007),pupil);
    brown*=1.-.72*smoothstep(.30,.49,r);
    float iris=smoothstep(.514-w,.514+w,r);
    base=mix(brown,vec3(.30,.244,.21),iris);
    rough=.14;
}

void portraitMaterial(int kind,vec3 n,vec3 v,inout vec3 base,inout float rough){
    if(kind==CORNEA) {
        eyeSurface(n,v,base,rough);
    }else{
        base=details.xyw;
        float skin=smoothstep(.017,.19,base.r);
        rough=kind==HAIR?.66:mix(.76,.49,skin);
    }
}

// Equipment colours are linear reflectances. Material IDs are in
// wyvern.glsl and the textile chart is Kit in engine/aviator.cpp.
void pilotMaterial(vec3 p, inout vec3 n, inout vec3 base, inout float rough, inout float metal) {
    cockpitClothFuzz = 0.;
    if (int(details.w+.5)==27) {
        oxidisedSlide(details.xy,base,rough,metal);
    } else if (int(details.w+.5)==30) {
        vec2 p=details.xy*vec2(.031,1.);
        vec2 pixel=fwidth(p);
        float rib=pilotWave(p.y/.0019,pixel.y/.0019);
        float soil=microNoiseGrad(p*85.).x;
        base=vec3(.064,.061,.042)*(1.+.163*rib+.12*soil);
        rough=0.;
        cockpitClothFuzz=.22;
    } else if (int(details.w+.5)==26) {
        base=vec3(.033,.039,.047);
        rough=0.;
        cockpitClothFuzz=.18;
    } else {
        const vec3 swatch[] = vec3[](
            vec3(.081,.099,.119), vec3(.042,.054,.062), vec3(.34,.303,.21),
            vec3(.009,.012,.014), vec3(.083,.081,.046), vec3(.226,.193,.137),
            vec3(.45,.238,.047), vec3(.53,.46,.34), vec3(.025,.018,.012),
            vec3(.12,.077,.034), vec3(.20,.20,.16));
        int kind=int(details.w+.5);
        base=swatch[kind==16||kind==29?1:kind==28?2:kind>=11?0:kind];
        rough=(kind==3 || kind==4 || kind==7 || kind==8) ? .56 : .8;
        if(kind==0||kind==2||kind==6||kind==11||kind==12||kind==16||kind>=22)
            coverallFabric(kind,p.x,n,base,rough);
        if(kind>=13&&kind<=15)gloveLeather(kind,n,base,rough);
        // Subtle matte chalky bloom & scuff wear on mask rubber and flying boots.
        if(kind==3||kind==4||kind==8) {
            vec3 rm = microNoiseGrad(p.yz * 110. + p.x * 65.);
            base *= 1. + .12 * rm.x;
            rough = clamp(rough + .09 * rm.x, .35, .88);
        }
    }
}

bool pilotCloth() {
    int k=int(details.w+.5);
    return k==0||k==2||k==6||k==11||k==12||k==16||(k>=21&&k!=27);
}
vec3 pilotScatter(vec3 n,vec3 v,vec3 base,float nv,float nl,float ao,float rough,float accessSky){
    vec3 tint=clothFuzzTint(base,cockpitClothFuzz);
    vec3 diffuse=base*(1.-.75*tint);
    float z=grid.eye.z+relative.z;
    float gate=cloudLight(relative.xy,z)*airLight(occlusion,gridPoint(grid,relative.xy),z);
    float visible=aircraftSun(aircraftMap,relative,normalize(normal)*(gl_FrontFacing?1.:-1.));
    vec3 beam=direct.rgb*(gate*visible*nl);
    vec3 ground=vec3(.057,.062,.047)*max(.0,sun.z)/pi;
    float clearSky;
    vec3 dome=cloudAmbient(relative.xy,z,clearSky);
    vec3 sky=mix(ground,meanSky(n,dome,clearSky),accessSky);
    vec3 skyFlux=dome+direct.rgb*(gate*max(0.,sun.z)/pi);
    vec3 bounce=(1.-ao)*((.0013+.0433*ao)*skyFlux+.0098*ao*ground);
    // In a pixel with residual slope variance s², project the second
    // moment onto the half vector and integrate the corrected lobe.
    float variance=rough;
    float loss=variance/(1.+variance);
    float a=1.-1.5*loss;
    float x=sqrt(nv);
    float uniformTerm=(1.+x*(4.367251-.723210*x))/(1.+x*(4.455123+3.839783*x));
    float lobe=a*fibreLobe(n,v,sun.xyz,nv,nl)+(.5/pi)*loss/max(.0001,nv+nl-nv*nl);
    float hemi=a*fibreIntegral(nv)+uniformTerm*loss;
    return beam*(diffuse/pi+tint*lobe)+bounce*diffuse+
           sky*ao*(diffuse+tint*hemi);
}
