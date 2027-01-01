#ifndef FLY_PAVEMENT_GLSL
#define FLY_PAVEMENT_GLSL
#include "azimuth.glsl"
#include "binder.glsl"

// Two smoothly interpolated components fixed to the pavement.
vec2 patchSlopes(vec2 p){
    vec2 i=floor(p);
    vec2 f=fract(p);
    vec2 t=f*f*(3.-2.*f);
    vec2 a=mix(hash22(i),hash22(i+vec2(1.,0.)),t.x);
    vec2 b=mix(hash22(i+vec2(0.,1.)),hash22(i+1.),t.x);
    return mix(a,b,t.y)-.5;
}

// A scuffed patch favours a small range of facet slopes. Translate
// the GGX density in slope space, retaining a normalised distribution.
// At distance the mean slope converges to zero and the whole wheel
// path shares the measured roughness. Masking uses the larger scale.
float trackGGX(Pavement strip,vec3 n,vec3 ray,float L,float V,float sum2){
    const vec2 rough=vec2(.448,.280);
    const vec2 cells=vec2(14.8,2.1);
    vec2 p=cells*strip.local;
    vec2 shape=cells*strip.span;
    float weight=bandAtten(length(shape));
    vec2 slope=patchSlopes(p)*vec2(.59,.34)*weight;
    // Four times the variance of the resolved mean, rounded to .001.
    // This preserves the curvature of the filtered central peak to
    // first order. See research/traveler/aggregate.md.
    vec2 alpha2=rough*rough-vec2(.064,.021)*(weight*weight);

    vec3 tangent=vec3(strip.axes[0],0.);
    tangent=normalize(tangent-n*dot(n,tangent));
    float u=dot(tangent,sunlight.xyz),v=dot(tangent,-ray);
    float hz=L+V;
    vec2 hx=vec2(u+v,dot(cross(n,tangent),sunlight.xyz-ray))-slope*hz;
    float inv=sum2/max(1.e-8,hz*hz+dot(hx,hx/alpha2));
    float D=(1./3.14159265)*inversesqrt(alpha2.x*alpha2.y)*inv*inv;
    const float ax=rough.x,ay=rough.y;
    float light=sqrt(ay*ay+(1.-ay*ay)*L*L+(ax*ax-ay*ay)*u*u);
    float view=sqrt(ay*ay+(1.-ay*ay)*V*V+(ax*ax-ay*ay)*v*v);
    return smithGGX(L,V,sum2,D,light,view);
}

// Broad specular reflection from compacted taxiway binder. The
// sealed fraction and abraded shoulders are resolved separately.
vec3 taxiwayGlint(vec3 normal,vec3 ray,float visibility){
    vec3 h=sunlight.xyz-ray;
    float L=clamp(dot(normal,sunlight.xyz),0.,1.);
    float V=clamp(dot(normal,-ray),0.,1.);
    float reflection=binderGGX(L,V,dot(h,h),.473*.473);
    return vec3(1.95,2.17,1.77)*(L*visibility*reflection);
}

vec3 roadMarking(float L,float V,float sum2,float visibility,float yellow){
    float specular=binderGGX(L,V,sum2,.373*.373);
    float entering=1.-.62*fifthPower(1.-L);
    float leaving=1.-.548*fifthPower(1.-V);
    vec3 fill=vec3(.549,.739,.818);
    vec3 beam=entering*leaving*vec3(.516,.573,.644);
    vec3 glint=specular*vec3(.463,.659,.706);
    if(yellow>0.){
        // P-620 traffic yellow relative to white. At shallow angles more
        // projected area belongs to the clear, partly embedded beads.
        float exposed=exp2(-.30*(1.-V)/max(.01,V));
        float incoming=exp2(-.30*(1.-L)/max(.01,L));
        vec3 pigment=vec3(.337,-.376,-.965)*(yellow*exposed);
        fill*=1.+.855*pigment;
        beam*=1.+incoming*pigment;
    }
    return fill*leaving+(beam+glint)*(L*visibility);
}

// Rolling contact accumulates along both landing directions. The threshold
// can be displaced from the start of usable pavement. Aiming distance is
// shortened on a short strip. All lengths are in the local strip frame.
float touchdown(Pavement strip){
    float distance=min(strip.local.y-(strip.strip==0?210.73:0.),strip.extent-strip.local.y);
    float scale=min(1.,strip.extent/1600.);
    return smoothstep(-16.,346.,distance/scale);
}

// A wheel leaves pressure on a finite part of a path. Successive passes
// have different lateral offsets, run lengths, tread widths and headings.
// Keep support strictly inside the cell including the filtered shoulders.
// The two staggered populations are independent in survey space.
// Return signed polish, exposed shoulder area and deposited rubber.
vec3 tread(vec2 p,mat2 J,vec2 spacing,float skew,vec2 seed,float scour){
    vec2 g=vec2(1.,skew);
    vec2 cell=vec2(dot(g,p),p.y)/spacing+seed;
    vec2 id=floor(cell);
    vec2 h=hash22(id+seed);
    vec2 local=fract(cell)-.5;
    float start=(h.x-.5)*.28;
    float travel=local.y-start;
    float pressure=1.-smoothstep(.07,.34,abs(travel));
    float width=mix(.125,.33,h.y);
    float bend=(h.x-.5)*.24;
    float steer=(fract(h.y*31.)-.5)*.32+bend*travel;
    float x=local.x-(fract(h.x*79.)-.5)*.22-steer*travel-.057*scour;
    g.y-=(steer+bend*travel)*spacing.x/spacing.y;
    float footprint=length(g*J)/spacing.x;
    float soft=sqrt(.006+footprint*footprint);
    float across=band(x,width,min(soft,.25));
    float lengthwise=length(vec2(J[0].y,J[1].y))/spacing.y;
    float filterWeight=1.-smoothstep(.15,.55,max(footprint,lengthwise));
    // A trace can remove material as well as lay it down. Age and
    // wheel slip determine how much of the polished surface remains.
    float age=fract(h.y*39.+h.x*23.);
    float s=2.*age-1.;
    // Scour shifts load between the shoulders. One can disappear.
    // The total lateral reach stays below .497 cell, even at full blur.
    float edge=clamp(1.43*s+2.92*scour,-1.,1.);
    float a=clamp(footprint,.044,.25);
    float ridge=band(x-.20*width,.29*(1.+edge)*width,a)
               +band(x+.20*width,.29*(1.-edge)*width,a);
    float burnish=.034+1.03*smoothstep(.06,.77,age-.55*scour);
    return vec3(across*s,ridge*burnish,across*(1.04-.62*age))*pressure*filterWeight;
}

// Fractured aggregate and dark matrix. One irregular chip per lattice
// corner, 4 to 14 mm across. Even the widest softened edge cannot reach
// the next cell, so only four candidates contribute. Correct the mean
// coverage before the projected area passes into the aggregate average.
float mineralChips(vec2 p,float width){
    vec2 g=rot67*p*70.+.56*patchSlopes(rot37*p*43.);
    vec2 i=floor(g),f=fract(g);
    vec2 a=hash22(i),b=hash22(i+vec2(1.,0.));
    vec2 c=hash22(i+vec2(0.,1.)),d=hash22(i+1.);
    vec4 u=vec4(a.x,b.x,c.x,d.x),v=vec4(a.y,b.y,c.y,d.y);
    vec4 x=f.x-vec4(0.,1.,0.,1.)-.78*(u-.5);
    vec4 y=f.y-vec4(0.,0.,1.,1.)-.78*(v-.5);
    vec4 r=.15+.33*fract(21.3*u+11.7*v);
    vec4 skew=.8*(fract(16.*u+7.*v)-.5);
    vec4 diagonal=abs(x)+abs(y);
    vec4 dist=max(x*x+y*y+skew*x*y,.63*diagonal*diagonal);
    float edge=.017+min(.103,20.*width);
    vec4 area=1.-smoothstep(r*r-edge,r*r+edge,dist);
    vec4 value=.55+.90*fract(9.7*u+19.2*v);
    float amount=dot(area,value)/max(1.,dot(area,vec4(1.)));
    float coarse=(amount-.305)*bandAtten(55.*width);
    float fines=(vnoise(rot37*p*185.)-.5)*bandAtten(185.*width);
    return (.44*coarse+.82*fines)*(1.-smoothstep(.012,.042,width));
}

// A value field at a physical scale, damped along both projected axes.
// Keep the slowly varying lithology when the fine chip field is subpixel.
float stoneVariation(vec2 p,float width){
    float wide=(vnoise(rot37*p*.46)-.5)*bandAtten(.46*width);
    float medium=(vnoise(rot67*p*2.7+4.2)-.5)*bandAtten(2.7*width);
    float grit=0.;
    if(width<.38){
        float w=1.-smoothstep(.042,.38,width);
        grit=w*bandAtten(14.*width)*(vnoise(rotN41*p*14.)-.5);
    }
    float rock=wide*.11+medium*.12+grit*(.17+.20*smoothstep(.03,.16,width));
    if(width<.042) rock+=mineralChips(p,width);
    return rock;
}

// Trace a wheel turning onto the runway to the sensed pavement
// beyond the verge. Consider both directions of travel.
float turnRadius(Pavement strip){return 1.35*(strip.halfWidth+7.);}

float turnSurface(Pavement strip,float side,float lead,float minLevel){
    vec2 axis=strip.axes[1];
    vec2 origin=strip.strip==0?runway12.xy:runway03.xy;
    vec2 hit=origin+strip.axes*vec2(sign(strip.local.x)*side,strip.local.y);
    vec2 uv=(hit-airMin)/airSpan;
    vec2 offset=axis*lead/airSpan;
    float lod=clamp(log2(max(1.,.5*strip.span.y)),minLevel,2.5);
    float incoming=textureLod(airfield,uv-offset,lod).b;
    float outgoing=textureLod(airfield,uv+offset,lod).b;
    return max(incoming,outgoing);
}

// A fillet can be fully paved and still see little wheel traffic.
// Recover the signed distance on the straight part of the taxiway
// at the tangent of the turning circle, then fade to the local wear.
float apronPolish(Pavement strip){
    float radius=turnRadius(strip);
    float side=abs(strip.local.x);
    float end=min(strip.local.y,strip.extent-strip.local.y);
    float reach=min(radius-side,end+6.);
    if(reach<=0.)return 1.;
    float lead=radius-sqrt(side*(2.*radius-side));
    float turn=smoothstep(.52,.96,turnSurface(strip,radius,lead,.5));
    return 1.-.63*(1.-turn)*smoothstep(0.,6.,reach);
}

float turnPressure(Pavement strip){
    float side=abs(strip.local.x);
    float shoulder=strip.halfWidth+7.;
    float radius=turnRadius(strip);
    float lead=sqrt(shoulder*(2.*radius-shoulder))
              -sqrt(max(.01,side*(2.*radius-side)));
    // Departures tend to use the whole length, arrivals have several
    // turnoffs. Concentrate the turning pressure near the physical ends.
    float remaining=min(strip.local.y,strip.extent-strip.local.y);
    float lineup=1.-smoothstep(0.,3.*shoulder,remaining);
    float paved=smoothstep(.16,1.,turnSurface(strip,shoulder,lead,1.));
    return paved*smoothstep(0.,6.,side)*mix(.2,1.,lineup);
}

vec3 shadeRunway(Pavement strip,vec3 n,vec3 ray,vec2 tape,float sunWeight){
    vec3 sun=sunlight.xyz;
    vec3 h=sun-ray;
    float sum2=dot(h,h);
    float L=clamp(dot(n,sun),0.,1.);
    float V=clamp(dot(n,-ray),0.,1.);
    float beam=L*sunWeight;
    vec2 p=strip.local;
    float load=touchdown(strip);

    // Low-speed traffic follows the strip axis and smooths the curved
    // entrances. The main gear carries most of the load after touchdown.
    float ax=abs(p.x);
    float taxi=exp2(-p.x*p.x/(2.45*2.45));
    float gear=exp2(-(ax-2.22)*(ax-2.22)/(1.1*1.1));
    float apron=turnPressure(strip);
    float contact=mix(.26*taxi,.178*exp2(-p.x*p.x/(4.55*4.55))+.31*gear,load)
                  +.39*apron;

    float footprint=length(strip.span);
    float grain=stoneVariation(p,footprint);
    vec2 scale=vec2(12.4,.86);
    float scuff=(vnoise(scale*p+3.26)-.5)*bandAtten(length(scale*strip.span));
    vec3 tire=tread(p,strip.J,vec2(.59,26.),.0022,vec2(.37,5.62),scuff)
             +tread(p,strip.J,vec2(.41,18.),-.0013,vec2(13.71,.24),scuff);
    float rolling=exp2(-p.x*p.x/(3.8*3.8));
    float traffic=(vnoise(p*vec2(2.55,.026))-.5)*bandAtten(2.55*strip.span.x);
    float lanes=(vnoise(p*vec2(6.6,.059)+.5)-.5)*bandAtten(6.6*strip.span.x);
    float deposit=clamp(tire.x+.55*traffic+.38*lanes,-.85,.85);

    // At higher sun angles the broad aggregate lobe alone misses the
    // forward peak. The polished lanes expose more smooth binder.
    float stone=azimuthDiffuse(L,V,sum2,mix(.976,.998,load));
    float binder=binderGGX(L,V,sum2,.411*.411);
    float polished=.227*stone+2.38*binder;
    vec3 body=mix(vec3(.050,.098,.125),vec3(.043,.092,.116),load);
    vec3 direct=mix(vec3(.145,.103,.084),vec3(.181,.141,.119),load);
    vec3 mineral=load*vec3(.090,.057,.032);
    vec3 worn=vec3(.759,1.102,1.068+.069*load);
    float reflectance=1.+grain+traffic*.06;
    float pressure=mix(.14*rolling,.42*gear+.16*rolling,load);
    float polish=max(0.,contact*(1.+.44*grain)+pressure*.21*deposit);
    // A mix of narrow and wide gear paths deposits absorbing rubber.
    // Surface reflection from burnished patches survives on top.
    float mainGear=exp2(-(ax-3.46)*(ax-3.46)/(1.35*1.35));
    float heavyGear=exp2(-(ax-5.60)*(ax-5.60)/(2.84*2.84));
    float slip=smoothstep(0.,.09,load)*min(1.,.86*mainGear+.37*heavyGear);
    float covered=load*(.09*rolling+.22*gear)+.10*slip;
    float rubber=slip*clamp(tire.x+.24*traffic+.45*lanes,-.4,.8);
    float soot=slip*(.047+.73*clamp(tire.z+.34*traffic+.79*lanes-.65*scuff,0.,1.));
    float smoothBinder=max(0.,.31+1.27*scuff+.63*lanes+.49*traffic);
    vec3 under=(direct*stone+mineral*binder)*max(0.,reflectance-1.16*covered)
              +worn*(polished*polish)*(1.-.30*rubber)
              +vec3(.78,.83,.88)*(smoothBinder*slip*binder);
    vec3 road=body*max(0.,reflectance-.46*covered-.10*pressure*deposit)
             +vec3(.031,.024,.025)*slip+vec3(.010,.010,.008)*(load*rolling)
             +beam*under*(1.-.75*soot);
    float spin=slip*smoothstep(.04,.21,load)*(1.33-.33*slip);
    if(tire.y*spin>0.){
        vec2 chips=vec2(8.,.98);
        float wear=(vnoise(chips*p)-.5)*bandAtten(length(chips*strip.span));
        float glaze=.45*min(.98,tire.y*spin*max(0.,1.+2.65*wear+2.35*grain));
        float gleam=beam*trackGGX(strip,n,ray,L,V,sum2);
        road+=glaze*(vec3(4.93,4.52,4.01)*gleam-.16*road);
    }
    // On the parallel section the guide also carries repeated nose wheels.
    tape.y*=1.-.12*rolling;
    float coverage=tape.x+tape.y;
    if(coverage>0.){
        // Paint is abraded in longitudinal streaks along both wheel paths.
        // Filter the fine variation independently of the wider tyre marks.
        vec2 frequency=vec2(11.5,.84);
        float streak=(vnoise(frequency*p)-.5)*bandAtten(length(frequency*strip.span));
        float wornPaint=rolling*(.27+.57*load+(.18+.34*load)*lanes)+.13*gear*(1.-load);
        float wear=clamp(wornPaint+pressure*.84*deposit+.19*grain+.09*soot+.57*apron,0.,.96);
        vec3 paint=roadMarking(L,V,sum2,sunWeight,tape.y/coverage);
        paint*=1.+.56*grain+.24*streak;
        road=mix(road,paint,min(1.,coverage)*(1.-wear));
    }
    return road;
}
#endif
