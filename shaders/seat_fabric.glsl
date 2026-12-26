// The seat charts are metric. Fabric tags share the integrated Charlie
// lobe with the existing cockpit webbing.
#include "seat_charts.inc"

bool seatCloth(int id) { return id>=SEAT_DINGHY&&id<=SEAT_SCREEN; }
bool seatChart(int id) {
    return (material==LEATHER&&id>=SEAT_DINGHY&&id<=SEAT_GUSSET)||(material==SEAT_FRAME&&(id==SEAT_EDGE||id==SEAT_GRIP));
}
#ifdef PANEL_STAGE
layout(binding=10) uniform sampler2D hideMap;
#endif

// Slopes and their scalar second moment. Each irregular grain is a
// domed cell. The gaps between neighbouring cells are darker and deeper.
vec4 hideDetail(vec2 p,vec2 dx,vec2 dy) {
#ifdef PANEL_STAGE
    const float k=1./.010752;
    vec4 r=textureGrad(hideMap,p*k,dx*k,dy*k)*255.;
    return vec4((r.xy-128.)/255.,r.z/127.,r.w/960.);
#else
    // Standalone gauge and sight tests omit the upholstery texture.
    return vec4(0.,0.,.996,.0125);
#endif
}

// The coordinate gradients come from the parent shader before material
// branches. Convert a pair of height slopes into the physical tangent
// plane. A relaxed determinant regularizes nearly edge-on projections.
void seatBump(vec2 slopes,vec2 dx,vec2 dy,vec3 rx,vec3 ry,inout vec3 n) {
    vec3 u=cross(ry,n),v=cross(n,rx);
    vec3 delta=u*dot(slopes,dx)+v*dot(slopes,dy);
    float det=dot(rx,u);
    float scale=max(abs(det)+1.e-15,1.38*length(delta));
    n=normalize(scale*n-sign(det)*delta);
}

// A compressed channel with a single row of offset needle holes. The
// distance is across the seam, v is the arc length down the needle path.
void topStitch(float distance,float v,vec2 px,float pitch,vec3 yarn,inout vec3 base,
               inout float ao,inout vec2 slope) {
    if(abs(distance)>.0018+px.x)return;
    float phase=fract(v/pitch+.012*sin(457.*v));
    float t=(phase-.5)*pitch;
    distance+=.00009*sin(311.*v)+.046*t;
    float coverage=stripe(distance,.000254,px.x+.000060);
    float hole=min(phase,1.-phase)*pitch;
    float limit=1.-smoothstep(.19,.62,px.y/pitch);
    float thread=coverage*mix(.81,1.-smoothstep(.37,.49,abs(phase-.5)),limit);
    float hollow=exp2(-distance*distance*1.50e6)*.31;
    float needle=exp2(-dot(vec2(distance,hole),vec2(distance,hole))*4.3e6)*limit;
    float twist=sin(46000.*t+5700.*distance)*(1.-smoothstep(.000034,.000082,px.y));
    // Per-stitch oil staining & fray brightness variation.
    float stVar = microNoiseGrad(vec2(v * 24., distance * 180.)).x;
    vec3 agedYarn = yarn * (.82 + .16 * twist + .14 * stVar - needle * .30);
    base=mix(base,agedYarn,thread);
    // Subtle pale dust trapped along the recessed stitch channel margins.
    float dustRim = (1. - thread) * hollow * smoothstep(-.1, .6, stVar) * (1. - smoothstep(.0005, .0028, px.x));
    base += vec3(.018, .016, .013) * dustRim;
    ao*=1.-(1.-thread)*(.66*needle+hollow)*(1.-smoothstep(.00047,.0026,px.x));
    slope.x+=hollow*distance*320.-1300.*distance*thread;
    slope.y+=needle*sign(t)*-.20;
}

void upholstery(int id,vec2 p,vec2 dx,vec2 dy,inout vec3 base,inout float rough,
                inout float ao,out vec2 slope) {
    // Stretch is greatest at the rolled margins. Slowly changing
    // curvature bends the furrows without moving the stitch path.
    vec2 uv=p+.00039*sin(313.*p.yx+144.*p)+.000073*sin(1596.*p+1022.*p.yx);
    vec4 hide=hideDetail(uv,dx,dy);
    vec2 s=vec2(.137,.39);
    vec4 wrinkle=hideDetail((p+.00078*sin(148.*p.yx+82.*p)+.00017*cos(414.*p-630.*p.yx))*s+.014,dx*s,dy*s);
    slope=.93*hide.xy+vec2(.19,.57)*wrinkle.xy;
    float variance=.865*max(0.,hide.w-dot(hide.xy,hide.xy))
                  +.18*max(0.,wrinkle.w-dot(wrinkle.xy,wrinkle.xy));
    vec2 px=abs(dx)+abs(dy);
    float pmax=max(px.x,px.y);
    float d=id==SEAT_PAD?abs(p.x)-.0632:p.x-.0024;
    float seam=1.-smoothstep(.00035,.002,abs(d));
    float polish=1.-smoothstep(.002,.0105,abs(d));
    float contact=id==SEAT_PAD?exp2(-dot(p,p)*340.):0.;
    // Helmet-rub wear zone along the upper headrest crown and rolled side cheeks.
    vec3 wearPatch = microNoiseGrad(p * 34. + vec2(2.3, -1.7));
    float cheekRub = (id == SEAT_PAD)
        ? clamp(polish * (.55 + .45 * wearPatch.x) + smoothstep(.02, .09, p.y) * (.35 + .45 * wearPatch.x), 0., 1.)
        : polish * (.55 + .45 * wearPatch.x);

    // Soft directional leather stress creases & isotropic scuff marks on pads.
    float crack = 0., scuff = 0.;
    if (pmax < .0022) {
        float keepC = exp2(-2.3732 * (260. * pmax) * (260. * pmax));
        vec3 cWarp = microNoiseGrad(p * 64. + vec2(-4.1, 6.3));
        float flex = sin(p.y * 230. + 2.1 * cWarp.x + .9 * sin(p.x * 110.));
        crack = smoothstep(.65, .98, -flex) * keepC * (.24 + .76 * max(contact, cheekRub));
        slope.y += cos(p.y * 230. + 2.1 * cWarp.x) * (.045 * crack);
        vec4 sc = microScratchIso(p, .026, .00016, pmax, .28);
        scuff = sc.x * (.4 + .6 * cheekRub);
        slope += sc.yz * .085;
    }

    float tone=hide.z*(.68+.32*wrinkle.z);
    // Trapped cockpit dust settles in deep hide furrows and along the welt seam.
    float furrowDust = clamp(1. - tone, 0., 1.) * (.35 + .45 * seam + .25 * max(0., wearPatch.x));
    base=mix(vec3(.0218,.0168,.0138),vec3(.0135,.0115,.0095),contact);
    // Worn welts, rubbed cheeks, and hairline cracks expose warm espresso-tan hide.
    vec3 wornTan = vec3(.068, .042, .025);
    base=mix(base,wornTan,clamp(cheekRub*.52 + crack*.62 + scuff*.48, 0., .85))*tone;
    base += vec3(.013, .012, .010) * furrowDust;
    float gloss=.536-.082*contact-.042*polish+.08*(1.-tone)+.16*crack+.14*scuff+.05*wearPatch.x;
    rough=sqrt(sqrt(clamp(gloss*gloss*gloss*gloss+variance,.012,1.)));
    ao*=1.-.44*seam-.22*crack;
    float hem=id==SEAT_PAD?d+.0028:d-.0033;
    vec2 stitch=vec2(0.);
    topStitch(hem,p.y,px,.0038,vec3(.142,.098,.062),base,ao,stitch);
    slope+=stitch*vec2(id==SEAT_PAD?sign(p.x):1.,1.);
}

// The form is sewn as a front panel and a deeper side gusset. Width and
// height are the half extents of the flat area before the rolled corner.
void canvas(int id,vec2 p,vec2 dx,vec2 dy,inout vec3 base,inout float ao,out vec2 slope) {
    vec2 px=abs(dx)+abs(dy);
    float pmax=max(px.x,px.y);
    bool tie=id==SEAT_TIE;
    bool screen=id==SEAT_SCREEN;
    bool buff=id==SEAT_POCKET||id==SEAT_PACK||tie||screen;
    base=buff?vec3(.346,.283,.178):vec3(.089,.092,.057);
    // Opposing thread crowns cross over each other. Preserve their DC
    // albedo as the two thread families leave the pass band independently.
    vec2 rate=tie?vec2(1700.,970.):vec2(1770.,1560.);
    vec2 phase=circle*rate*p;
    vec2 keep=1.-smoothstep(vec2(.20),vec2(.51),rate*px);
    vec2 weave=cos(phase)*keep;
    vec2 crowns=sin(phase)*keep;
    base*=1.+.093*(weave.x+weave.y)+.066*weave.x*weave.y;
    slope=-.111*crowns*(1.+.41*weave.yx);
    float hem,run;
    vec2 outward;
    float foldMod = 0.;
    if(tie||screen){
        hem=abs(p.x)-(tie?.01165:.076);
        run=p.y;
        outward=vec2(sign(p.x),0.);
    }else{
        vec3 panel=id==SEAT_DINGHY?vec3(.166,.157,.032):id==SEAT_POCKET?vec3(.160,.024,.024):
            id==SEAT_LUMBAR?vec3(.141,.063,.023):id==SEAT_PACK?vec3(.138,.200,.027):vec3(.086,.070,.011);
        vec2 d=abs(p)-panel.xy;
        vec2 side=max(d,0.);
        float radius=.84*panel.z;
        float reach=length(side);
        hem=reach+min(0.,max(d.x,d.y))-radius;
        outward=sign(p)*(reach>.000001?side/reach:(d.x>d.y?vec2(1.,0.):vec2(0.,1.)));
        run=d.x>d.y?p.y:p.x;
        if(side.x>0.&&side.y>0.&&abs(hem)<.005)
            run=atan(side.y,side.x)*radius;
        // The small folds are strongest along a constrained edge. These
        // wavelengths are resolvable much longer than individual yarns.
        vec2 rateFold=vec2(.037,.129);
        vec4 fold=hideDetail(p*rateFold,dx*rateFold,dy*rateFold);
        float tension=1.-smoothstep(.0,.087,abs(hem));
        slope+=fold.xy*vec2(.13,.41)*tension;
        foldMod = fold.z - 1.;
        base*=1.+.32*foldMod;
    }

    // Natural canvas yarn slubbing, service patina/soiling, worn crease
    // fading, micro-pilling, and frayed hem/surface stray fibers.
    float edgeProx = exp2(-hem * hem * 14000.);
    vec3 soilField = microNoiseGrad(p * 19. + vec2(float(id) * 1.9, -float(id) * 1.1));
    float wearZone = clamp(.35 + .55 * edgeProx + .45 * max(0., foldMod) + .25 * soilField.x, 0., 1.);
    float pill = 0., fSh = 0., fuzz = 0.;
    vec2 slSlope = vec2(0.), fibSlope = vec2(0.);
    float slub = clothSlubAndPill(p, px, wearZone, pill, slSlope);
    float fib = clothStrayFibers(p, pmax, edgeProx, fSh, fuzz, fibSlope);
    slope += slSlope + fibSlope;
    // Salt/oil/handling darkening in recessed folds vs chalky fade on worn crowns.
    float grimePatch = smoothstep(-.2, .75, soilField.x - .6 * foldMod);
    base *= (1. + slub + .14 * max(0., foldMod) * wearZone);
    base *= mix(vec3(1.), vec3(.72, .69, .62), .30 * grimePatch);
    base*=1.-.28*fSh;
    // Cloth-matched slightly paler cotton fibres (catching bright grazing fuzz sheen).
    vec3 fiberCol = base * 1.30 + vec3(.022, .020, .016);
    base = mix(base, fiberCol, clamp(.48 * fib + .22 * pill, 0., .60));
    cockpitClothFuzz = clamp(fuzz + .55 * pill + .25 * wearZone, 0., 1.35);

    vec2 along=vec2(-outward.y,outward.x);
    vec2 size=abs(vec2(dot(dx,outward),dot(dx,along)))+abs(vec2(dot(dy,outward),dot(dy,along)));
    float valley=stripe(hem-.0021,.00085,size.x+.00051);
    base*=1.-.26*valley;
    ao*=1.-.26*valley;
    vec2 stitch=vec2(0.);
    topStitch(hem,run,size,.00355,buff?vec3(.153,.105,.061):vec3(.208,.175,.094),base,ao,stitch);
    slope+=stitch.x*outward+stitch.y*along;
}

// Interpolated chart x is zero along one rim and one at the other.
// The surface gradient converts that coordinate to metres even on
// tapered pressings. Only the raised corners polish through the enamel.
void wornEdge(vec2 dx,vec2 dy,vec3 rx,vec3 ry,inout vec3 base,inout float rough,
              inout float metal,inout vec3 n) {
    float edge=min(details.x,1.-details.x);
    vec3 u=cross(ry,n),v=cross(n,rx);
    vec3 gradient=u*dx.x+v*dy.x;
    float density=length(gradient)/max(1.e-14,abs(dot(rx,u)));
    vec3 p=localPos;
    vec3 a=transpose(bodyAxes())*rx,b=transpose(bodyAxes())*ry;
    vec4 paint=textureGrad(finishMap,2.1*p.yz,2.1*a.yz,2.1*b.yz)*255.;
    float stepM = max(1.e-5, length(fwidth(localPos)));
    vec3 chipN = microNoiseGrad(p.yz * 130. + vec2(3.7, -2.1));
    float scars=clamp(.53+(paint.b-128.)*.055+.28*chipN.x,0.,1.);
    float pixel=max(1.e-9,abs(dx.x)+abs(dy.x));
    float lip=stripe(edge,.00105*density,pixel+.00046*density);
    // Transverse boot/knee scuff scratches crossing the pressed seat rim.
    float scuff = 0.;
    if (stepM < .0028) {
        vec3 sc = microScratchLayer(mat2(.93, -.37, .37, .93) * p.yz, vec2(.0065, .028), .00016, stepM, .34);
        scuff = sc.x * (.45 + .55 * lip);
    }
    float wear=clamp(lip*(.08+.92*scars)+.65*scuff,0.,1.);
    // Three-stage paint chip: dark seat green/black -> zinc-chromate primer -> bare alloy.
    float primer = smoothstep(.12, .42, wear) * (1. - smoothstep(.50, .78, wear));
    float bare = smoothstep(.42, .80, wear);
    vec2 grad=(paint.rg-128.)/560.;
    seatBump(-grad,a.yz,b.yz,rx,ry,n);
    vec3 col = base * pow(paint.b / 128., 2.);
    col = mix(col, vec3(.22, .23, .125), primer * .85);
    base = mix(col, vec3(.34, .325, .295) * (1. + .12 * chipN.x), bare);
    rough = mix(mix(.479, .62, primer * .6), .265, bare);
    metal = mix(.138, .89, bare);
}

void seatFinish(int id,inout vec3 base,inout float rough,inout float metal,
                inout vec3 n,inout float ao,vec2 dx,vec2 dy,vec3 rx,vec3 ry) {
    vec2 p=details.xy;
    vec2 slope=vec2(0.);
    metal=0.;
    cockpitClothFuzz = 0.;
    if(id==SEAT_GRIP) {
        p.x*=.04084;
        dx.x*=.04084;
        dy.x*=.04084;
        vec4 grip=hideDetail(p*2.15,dx*2.15,dy*2.15);
        vec3 wear = microNoiseGrad(p * 42. + vec2(1.7, -3.1));
        float pmax = max(length(dx), length(dy));
        float scuff = 0.;
        if (pmax < .0025) {
            scuff = microScratchLayer(mat2(.78, -.62, .62, .78) * p, vec2(.0055, .022), .00015, pmax, .32).x;
        }
        // Subtle gloved-hand soil, chalky grain-valley dust, and micro-scuffs on the red handle.
        float valleyDust = clamp(1. - grip.z, 0., 1.);
        float soil = smoothstep(-.2, .65, wear.x);
        rough=clamp(.458+.08*valleyDust-.07*soil+.16*scuff,.28,.82);
        base=vec3(.313,.011,.006)*(.75+.25*grip.z)*mix(1.,.74,.32*soil);
        base=mix(base,vec3(.24,.09,.06),.28*scuff+.14*valleyDust);
        slope=.51*grip.xy;
    }else if(id==SEAT_EDGE) {
        wornEdge(dx,dy,rx,ry,base,rough,metal,n);
        return;
    }else if(id>=SEAT_PAD) {
        upholstery(id,p,dx,dy,base,rough,ao,slope);
    }else{
        canvas(id,p,dx,dy,base,ao,slope);
    }
    seatBump(slope,dx,dy,rx,ry,n);
}
