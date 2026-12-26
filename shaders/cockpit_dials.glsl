#include "cockpit_scales.inc"
layout(binding=11) uniform sampler2D scales;
const float circle=6.28318530718;
const vec3 ivory=vec3(.76,.696,.526), phosphor=vec3(.222,.309,.156);
const vec3 cardBlack=vec3(.010,.012,.014);
const int AIRSPEED=0,HORIZON_BALL=1,VARIOMETER=2,ALTIMETER=3,COMPASS_CARD=4,
    TURN_SLIP=5,ENGINE_SPEED=6,RADIO_HEIGHT=7,TORQUE=8,FUEL_PRESSURE=9,
    JET_TEMPERATURE=10,OIL_PRESSURE=11,OIL_TEMPERATURE=12,PNEUMATIC=13,
    CLOCK_FACE=14,FUEL_BODY=15,FUEL_INNER=16,FUEL_OUTER=17,FLAP_POSITION=18,
    TRIM_POSITION=19,AIR_TEMPERATURE=20,OXYGEN=21,CONTACT_HEIGHT=22,STANDBY=23,
    LOAD_METER=24,VOLTS=25,AIR_POSITION=26,MACH=27,UNDERCARRIAGE=28;

mat2 intoHand(float a) {
    float c=cos(a), s=sin(a);
    return mat2(c,s,-s,c);
}

// A stripe narrower than a pixel has at most width/pixel coverage. A
// filtered step at each edge keeps the area even under minification.
float stripe(float d,float radius,float pixel) {
    return clamp((radius-abs(d))/pixel+.5,0.,min(1.,2.*radius/pixel));
}
#include "cockpit_print.glsl"
float diskInk(float r,float radius,float pixel) {
    return clamp(.5+(radius-r)/pixel,0.,1.);
}

float segmentInk(vec2 p,vec2 a,vec2 b,float radius,float pixel) {
    vec2 d=b-a;
    vec2 w=p-a-d*clamp(dot(p-a,d)/dot(d,d),0.,1.);
    return stripe(length(w),radius,pixel);
}

// Self-contained integer hash noise for dial-card pigment granulation and
// subtle radium-lacquer aging (no fragment derivatives; compute-safe).
float dialNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 w = f * f * (3. - 2. * f);
    uvec2 c = uvec2(ivec2(i));
    const uint a = 1597334677u, b = 3812015801u;
    uvec4 h = c.x * a + c.y * b + uvec4(0u, a, b, a + b);
    h ^= h >> 16u;
    h *= 2246822519u;
    h ^= h >> 13u;
    vec4 v = vec4(h >> 8u) * (2. / 16777216.) - 1.;
    return mix(mix(v.x, v.y, w.x), mix(v.z, v.w, w.x), w.y);
}

vec3 pivotCap(vec3 paint,float r,float radius,float pixel) {
    // Separate the centre pin, retaining washer and drawn collar from
    // the small rim shadow. Keep them integrated in the crystal draw.
    float p=r/radius,stepSize=pixel/radius;
    float washer=stripe(p-.81,.061,stepSize);
    float pin=diskInk(p,.23,stepSize);
    float lip=stripe(p-.259,.026,stepSize);
    float collarDust=stripe(p-.95,.05,stepSize);
    vec3 hub=vec3(.026,.028,.029)+vec3(.082,.070,.048)*(washer+.74*lip);
    hub=mix(hub,vec3(.138,.131,.118),pin);
    hub+=vec3(.018,.017,.014)*collarDust;
    hub*=1.-.55*smoothstep(.842,1.,p);
    return mix(paint,hub,diskInk(r,radius,pixel));
}

vec3 facePin(vec3 paint,vec2 q,float pixel) {
    float r=length(q);
    float slot=stripe(q.x-.53*q.y,.005,pixel)*stripe(q.y,.036,pixel);
    float slotBurr=stripe(abs(q.x-.53*q.y)-.008,.0035,pixel)*stripe(q.y,.030,pixel);
    float outline=stripe(r-.033,.0032,pixel);
    vec3 fastener=vec3(.035,.036,.034)*(1.-.84*slot)+vec3(.048,.045,.038)*(outline+.85*slotBurr);
    return mix(paint,fastener,diskInk(r,.038,pixel));
}

// Integrate a strip through the projected unit pixel. Along its normal
// the sum of the two uniform screen offsets has a trapezoidal density.
// Use the opposite tails of its CDF to avoid cancellation near black.
float stripCoverage(float d,float halfWidth,vec2 projection) {
    vec2 p=abs(projection);
    float hi=max(max(p.x,p.y),1.e-9),lo=min(p.x,p.y);
    float x=abs(d);
    vec2 t=abs(halfWidth+vec2(-x,x));
    vec2 ramp=clamp(.5*(hi+lo)-t,0.,lo);
    vec2 tails=(max(.5*(hi-lo)-t,0.)+.5*ramp*ramp/max(lo,1.e-10))/hi;
    return clamp((x<halfWidth?1.-tails.x:tails.x)-tails.y,0.,1.);
}

vec3 hand(vec3 base,vec2 point,float angle,float span,float halfWidth,mat2 footprint,
          float pixel,vec3 projectionOffset) {
    mat2 rotation=intoHand(angle);
    vec2 q=rotation*point;
    vec2 projection=vec2(rotation[0].x,rotation[1].x)*footprint;
    float t=q.y/span;
    float width=halfWidth*clamp((1.-t)*9.4,0.,1.);
    float shaft=stripCoverage(q.x,width,projection)*stripe(q.y-span*.5,span*.5,pixel);
    vec2 occluder=q+rotation*projectionOffset.xy;
    float shadow=stripe(occluder.x,width*1.16,pixel+projectionOffset.z)*stripe(occluder.y-span*.5,span*.5,pixel);
    base*=1.-shadow*.595;
    // A round-ended dark counterweight on the opposite end of the staff.
    float tail=stripe(q.x,.032,pixel)*stripe(q.y+.147,.147,pixel);
    float r=length(q+vec2(0.,.290));
    vec3 dark=vec3(.028,.029,.027)*(1.+.65*stripe(q.x+.026,.004,pixel));
    base=mix(base,dark,tail);
    base=mix(base,vec3(.035,.037,.036)*(1.+stripe(r-.048,.003,pixel)),diskInk(r,.056,pixel));
    float bevel=stripe(q.x+.81*width,.12*width,pixel);
    // Subtle hand-painted luminous paste grain along the pointer shaft.
    float handGrain=dialNoise(q*44.)*(1.-smoothstep(.008,.032,pixel));
    vec3 handIvory=ivory*(.955+.145*bevel+.055*handGrain);
    return mix(base,handIvory,shaft);
}

vec3 indexedPointer(vec3 base,vec2 q,float pixel) {
    float d=max(abs(q.x)*.89 + .45*(q.y-.611), .50-q.y);
    float ink=stripe(d,.019,pixel);
    ink=max(ink,stripe(q.x,.026,pixel)*stripe(q.y-.24,.26,pixel));
    return mix(base,ivory,ink);
}

vec3 fixedAircraft(vec3 face,vec2 p,float pixel) {
    vec2 h=vec2(abs(p.x),p.y);
    float mask=segmentInk(h,vec2(.055,0),vec2(.155,-.088),.021,pixel);
    mask=max(mask,segmentInk(h,vec2(.155,-.088),vec2(.269,0),.021,pixel));
    mask=max(mask,segmentInk(h,vec2(.269,0),vec2(.594,0),.021,pixel));
    return mix(face,ivory,mask);
}

float machAngle(float m) {
    const float d[6]=float[6](WYVERN_MACH);
    float k=(m-.5)*10.;
    float a=mix(d[0],d[1],clamp(k,0.,1.));
    a+=dot(vec4(d[2]-d[1],d[3]-d[2],d[4]-d[3],d[5]-d[4]),clamp(k-vec4(1,2,3,4),0.,1.));
    return radians(a+(180.+d[0])*clamp((m-.5)*4.,-1.,0.));
}
float airspeedAngle(float knots) {
    const float d[12]=float[12](WYVERN_ASI);
    float k=knots*.02;
    float a=mix(180.,d[0],clamp(knots/60.,0.,1.))+(d[1]-d[0])*clamp((knots-60.)*.025,0.,1.);
    a+=dot(vec4(d[2]-d[1],d[3]-d[2],d[4]-d[3],d[5]-d[4]),clamp(k-vec4(2,3,4,5),0.,1.));
    a+=dot(vec4(d[6]-d[5],d[7]-d[6],d[8]-d[7],d[9]-d[8]),clamp(k-vec4(6,7,8,9),0.,1.));
    a+=dot(vec2(d[10]-d[9],d[11]-d[10]),clamp(k-vec2(10,11),0.,1.));
    return radians(a);
}
float radioAngle(float height) {
    const float d[9]=float[9](WYVERN_RADIO);
    if(height<0.)return radians(-146.);
    float k=height>121.92?height/152.4:height/15.24;
    float a=d[0]+dot(vec4(d[1]-d[0],d[2]-d[1],d[3]-d[2],d[4]-d[3]),clamp(k-vec4(0,1,2,3),0.,1.));
    a+=dot(vec4(d[5]-d[4],d[6]-d[5],d[7]-d[6],d[8]-d[7]),clamp(k-vec4(4,5,6,7),0.,1.));
    return radians(a+9.*clamp(k-8.,0.,1.));
}
float slipAngle(float beta) {
    return sign(beta)*clamp(2.*abs(beta)-.6*max(0.,abs(beta)-radians(10.)),0.,radians(34.));
}
float turnAngle(float rate) {
    return pi-clamp(rate*(11.5/3.),-radians(46.),radians(46.));
}
float oilAngle(float degC) {
    const vec4 d=vec4(WYVERN_OIL);
    return radians(d.x+dot(d.yzw-d.xyz,clamp(degC*.025-vec3(0,1,2),0.,1.)));
}
float conditionAngle(int id,float height) {
    float q=.0;
    float power=clamp(craft.rotors.w,0.,1.);
    float engineRpm=craft.rotors.z*6.5;
    float metres=clamp(craft.instruments.y,-500.,11000.);
    if(id==AIRSPEED)return airspeedAngle(craft.engine.x);
    if(id==VARIOMETER)return radians(-90.+WYVERN_CLIMB*clamp(craft.instruments.w*(60./304.8),-4.,4.));
    if(id==MACH)return machAngle(craft.instruments.x*inversesqrt((1.-2.25577e-5*metres)*115800.01));
    if(id==ENGINE_SPEED)q=engineRpm*.0001;
    if(id==RADIO_HEIGHT)return radioAngle(height);
    if(id==TORQUE) {
        float pressureFactor=craft.instruments.y<=11000.?pow(1.-2.25577e-5*metres,4.25588):
            (.3639/1.225)*exp((11000.-craft.instruments.y)/6342.);
        q=(3670./400.)*power*pressureFactor/mix(11.,11.25,clamp((engineRpm-7800.)*.005,0.,1.));
    }
    // Quasi-steady ancillary readings. The simulation has no independent
    // fuel burn, oil heat state, pressure regulators, trim tabs or gear.
    if(id==FUEL_PRESSURE)q=.14+.66*power;
    if(id==JET_TEMPERATURE)q=.372+.218*power;
    if(id==OIL_PRESSURE)q=.60*(engineRpm/7800.);

    if(id==FUEL_BODY)q=278./300.;
    if(id==FUEL_INNER)q=58./60.;
    if(id==FUEL_OUTER)q=190./200.;
    if(id==FLAP_POSITION)return -.5*pi;
    if(id==AIR_TEMPERATURE)q=(75.-.0065*metres)*.01;
    if(id==OXYGEN)q=.856;
    if(id==CONTACT_HEIGHT)q=metres/3048.;
    if(id==LOAD_METER)q=(4.+craft.instruments.z)/12.;
    if(id==VOLTS)q=engineRpm>1800.?28./30.:.02;
    if(id==AIR_POSITION)return craft.up.w;
    return circle*.77*(clamp(q,0.,1.)-.5);
}

vec3 e2aCompass(vec2 p,float pixel) {
    // A card behind the window rotates in azimuth, seen edge-on.
    float turn=craft.up.w/circle;
    float position=(turn+.105*p.x)*36.;
    int marker=int(round(position));
    int degree=(marker%36+36)%36;
    float x=(position-float(marker))*1.76;
    float ink=stripe(x,.032,5.*pixel)*stripe(p.y+.44,.23,pixel);
    if(degree%3==0) {
        int n=(degree>9&&degree%9!=0)?2:1;
        uint c=degree%9==0?((0x5753454eu>>(8*(degree/9)))&255u):
            (degree>9?48u+uint(degree/10)+(uint(degree%10)+48u)*256u:48u+uint(degree));
        ink=max(ink,word(uvec3(c,0,0),n,vec2(x,p.y-.26),vec2(pixel*3.),.76,1.));
    }
    float cardGrain=dialNoise(vec2(position*4.3,p.y*28.))*(1.-smoothstep(.012,.048,pixel));
    vec3 base=mix(cardBlack*(1.+.14*cardGrain),ivory*(.96+.06*cardGrain),ink);
    float edgeLip=smoothstep(.65,.98,abs(p.y));
    base=mix(base,vec3(.026,.025,.021),.35*edgeLip);
    return mix(base,vec3(.748,.404,.048),stripe(p.x,.012,pixel));
}

vec3 facePaint(int id,vec2 p,vec2 dx,vec2 dy,vec2 depthOffset,vec3 projectionOffset) {
    float pixel=max(.00001,max(length(dx),length(dy)));
    if(id==STANDBY)return e2aCompass(p,pixel);
    float radius=length(p);
    bool large=id<8;
    int i=large?id:id-8;
    vec2 size=large?vec2(.25,.5):vec2(.125,.25);
    vec2 tile=large?vec2(i&3,i>>2):vec2(i&7,i>>3);
    mat2 bearing=id==COMPASS_CARD?intoHand(-craft.up.w):mat2(1);
    const float borderScale=116./256.;
    vec2 uv=(tile+.5+borderScale*(bearing*p))*size;
    // Mips already integrate over square texel cells. Bilinear
    // reconstruction adds variance, so using a whole major axis as a
    // footprint would double-filter the small lettering. Split an
    // oblique pixel along its long derivative, fading out the split
    // before the two rates cross. Rotation never changes the scale.
    float ax=dot(dx,dx),ay=dot(dy,dy);
    float major=max(ax,ay),minor=min(ax,ay);
    float blend=smoothstep(.03,.35,1.-minor/max(major,1.e-12));
    float sigma2=mix(.49*major,.390625*max(.25*major,minor),blend);
    float radiusTexels=large ? 116. : 58.;
    float lod=.5*log2(max(1.,radiusTexels*radiusTexels*sigma2));
    vec4 ink;
    if(blend>0.) {
        vec2 shift=borderScale*(bearing*(ax>ay?dx:dy))*size*(.25*blend);
        ink=.5*(textureLod(scales,uv-shift,lod)+textureLod(scales,uv+shift,lod));
    }else ink=textureLod(scales,uv,lod);
    vec2 marks=large?ink.rg:ink.ba;
    float texels=radiusTexels*pixel;
    if(texels<.84)
        marks=mix(closeScale(id,bearing*p,max(pixel,.0017)),marks,smoothstep(.35,.84,texels));
    if(id==RADIO_HEIGHT)marks=vec2(-1.-craft.engine.w>121.92?marks.y:marks.x,0.);
    // Subtle per-instrument radium/phosphor aging and silk-screen pigment
    // granulation on the matte lacquered dial card.
    float age=fract(float(id)*.381966+.17);
    float keepGrain=1.-smoothstep(.009,.036,pixel);
    float fine=dialNoise(p*38.+float(id)*3.7);
    float coarse=dialNoise(p*9.5-float(id)*2.1);
    float exposure=smoothstep(.92,.25,radius);
    vec3 cardTint=cardBlack*(1.+.16*coarse+.14*fine*keepGrain)
                 +vec3(.0045,.0042,.0034)*smoothstep(.62,.95,fine)*keepGrain;
    // Slight warm yellowing of aged 1950s zinc-sulfide radium paint.
    vec3 agedIvory=mix(ivory,ivory*vec3(1.03,.95,.77),.18+.36*age*exposure)
                  *(1.+.07*fine*keepGrain+.04*coarse);
    vec3 agedPhosphor=mix(phosphor,vec3(.31,.29,.12),.22+.38*age)
                     *(1.+.11*fine*keepGrain+.05*coarse);
    vec3 paint=mix(cardTint,agedIvory,marks.x);
    paint=mix(paint,agedPhosphor,marks.y);
    if(id==AIRSPEED)paint=facePin(paint,vec2(abs(p.x)-.217,p.y),pixel);
    p+=depthOffset;
    projectionOffset.xy-=depthOffset;
    mat2 footprint=mat2(dx,dy);
    float hub=id==AIRSPEED?.061:.073;
    float clearance=-1.-craft.engine.w;
    if(id==HORIZON_BALL) {
        vec2 q=intoHand(-craft.right.w)*p;
        float delta=q.y+clamp(1.33*craft.forward.w,-.755,.755);
        float mask=diskInk(radius,.761,pixel);
        vec3 globe=mix(vec3(.012,.012,.011),vec3(.027,.031,.034),smoothstep(-.012,.012,delta));
        globe=mix(globe,ivory,stripe(delta,.0157,pixel));
        float bank=stripe(q.x,.029,pixel)*stripe(q.y+.65,.104,pixel);
        paint=mix(paint,mix(globe,ivory,bank),mask);
        paint=fixedAircraft(paint,p,pixel);
        hub=.091;
    } else if(id==COMPASS_CARD) {
        float a=stripe(p.x,.017,pixel)*stripe(p.y,.528,pixel);
        a=max(a,stripe(p.x,.264,pixel)*stripe(p.y-.047,.020,pixel));
        a=max(a,stripe(p.x,.11,pixel)*stripe(p.y+.395,.016,pixel));
        a=max(a,diskInk(abs(p.x),max(0.,(p.y-.803)*.52),pixel)*step(.805,p.y));
        paint=mix(paint,vec3(.84,.515,.075),a);
        hub=.042;
    } else if(id==TURN_SLIP) {
        float sideSlip=slipAngle(craft.engine.y);
        float turn=turnAngle(craft.engine.z);
        paint=indexedPointer(paint,intoHand(sideSlip)*p,pixel);
        paint=indexedPointer(paint,intoHand(turn)*p,pixel);
        hub=.209;
    } else if(id==ALTIMETER) {
        float turns=craft.instruments.y/304.8;
        vec2 shortHand=intoHand(turns*circle*.1)*p;
        float ring=abs(length(shortHand-vec2(0,.381))-.109);
        paint=mix(paint,ivory,stripe(shortHand.x,.032,pixel)*stripe(shortHand.y-.143,.145,pixel));
        paint=mix(paint,ivory,stripe(ring,.020,pixel));
        paint=hand(paint,p,turns*circle*.01,.724,.008,footprint,pixel,projectionOffset);
        paint=hand(paint,p,turns*circle,.906,.032,footprint,pixel,projectionOffset);
    } else if(id==CLOCK_FACE) {
        float seconds=options.x;
        paint=hand(paint,p,seconds*(circle/43200.),.55,.044,footprint,pixel,projectionOffset);
        paint=hand(paint,p,seconds*(circle/3600.),.83,.03,footprint,pixel,projectionOffset);
        paint=hand(paint,p,seconds*(circle/60.),.927,.011,footprint,pixel,projectionOffset);
    } else if(id==PNEUMATIC) {
        paint=hand(paint,p,.42*pi,.813,.035,footprint,pixel,projectionOffset);
        for(int k=-1;k<=1;k+=2) {
            vec2 q=p-vec2(.37*k,-.25);
            paint=hand(paint,q,.5*pi,.337,.018,footprint,pixel,projectionOffset);
            paint=pivotCap(paint,length(q),.058,pixel);
        }
    } else if(id==TRIM_POSITION) {
        paint=hand(paint,p,0.,.811,.031,footprint,pixel,projectionOffset);
        paint=hand(paint,p,pi,.811,.031,footprint,pixel,projectionOffset);
    } else if(id==OIL_TEMPERATURE) {
        vec2 shift=p+vec2(0.,.64);
        float temp=47.+16.*clamp(craft.rotors.w,0.,1.);
        paint=hand(paint,shift,oilAngle(temp),1.116,.028,footprint,pixel,projectionOffset);
        float rim=min(p.y+.494,length(shift)-.336);
        paint=mix(vec3(.032,.035,.038),paint,smoothstep(-.032,0.,rim));
        return paint*(1.-.49*stripe(rim+.032,.021,pixel));
    } else if(id==UNDERCARRIAGE) {
        vec2 q=vec2(abs(p.x),p.y);
        float r=min(length(q-vec2(.433,.51)),length(p-vec2(0.,.67)));
        paint=mix(paint,vec3(.054,.013,.008),diskInk(r,.106,pixel));
        float strut=segmentInk(q,vec2(.693,.023),vec2(.603,-.326),.108,pixel);
        strut=max(strut,segmentInk(q,vec2(0.,-.66),vec2(.189,-.66),.106,pixel));
        return mix(paint,vec3(.004,.009,.007),strut);
    } else {
        float a=conditionAngle(id,clearance);
        paint=hand(paint,p,a,.864,.032,footprint,pixel,projectionOffset);
    }
    return pivotCap(paint,length(p),hub,pixel)*(1.-.56*smoothstep(.824,1.03,radius));
}
