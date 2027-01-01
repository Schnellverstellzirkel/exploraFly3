#ifndef FLY_PAVEMENT_GLSL
#define FLY_PAVEMENT_GLSL
#include "azimuth.glsl"

// Both aggregate binder and paint have dielectric interfaces.
float fifthPower(float x){
    float y=x*x;
    return y*y*x;
}

// Dielectric Fresnel and height-correlated Smith visibility.
float smithGGX(float L,float V,float sum2,float D,float light,float view){
    float F=.04+.96*fifthPower(1.-.5*sqrt(sum2));
    return .5*D*F/max(1.e-5,L*view+V*light);
}

float binderGGX(float L,float V,float sum2,float alpha2){
    float h2=clamp((L+V)*(L+V)/max(1.e-8,sum2),0.,1.);
    float d=1.-(1.-alpha2)*h2;
    float D=alpha2/(3.14159265*d*d);
    float v=sqrt(alpha2+(1.-alpha2)*V*V);
    float l=sqrt(alpha2+(1.-alpha2)*L*L);
    return smithGGX(L,V,sum2,D,l,v);
}

// Sliding tyres smooth the aggregate more in the direction of travel.
// In the local tangent frame x is across the wheel path. Recover the
// longitudinal squared component from the other two projections.
float trackGGX(vec2 across,vec3 n,vec3 ray,float L,float V,float sum2){
    const float ax=.392,ay=.288;
    vec3 tangent=vec3(across,0.);
    tangent=normalize(tangent-n*dot(n,tangent));
    float u=dot(tangent,sunlight.xyz),v=dot(tangent,-ray);
    float h2=max(sum2,1.e-8);
    float hz=L+V,hx=u+v;
    float d=h2-(1.-ay*ay)*hz*hz+(ay*ay/(ax*ax)-1.)*hx*hx;
    float inv=h2/max(d,ay*ay*h2);
    float D=ay*ay*ay/(3.14159265*ax)*inv*inv;
    float light=sqrt(ay*ay+(1.-ay*ay)*L*L+(ax*ax-ay*ay)*u*u);
    float view=sqrt(ay*ay+(1.-ay*ay)*V*V+(ax*ax-ay*ay)*v*v);
    return smithGGX(L,V,sum2,D,light,view);
}

// Broad specular reflection from the compacted taxiway binder. The
// roughness comes from the fit in research/traveler/asphalt.py.
vec3 taxiwayGlint(vec3 normal,vec3 ray,float visibility){
    vec3 h=sunlight.xyz-ray;
    float L=clamp(dot(normal,sunlight.xyz),0.,1.);
    float V=clamp(dot(normal,-ray),0.,1.);
    float reflection=binderGGX(L,V,dot(h,h),.512*.512);
    return vec3(1.80,2.03,2.05)*(L*visibility*reflection);
}

vec3 roadMarking(float L,float V,float sum2,float visibility,float yellow){
    float specular=binderGGX(L,V,sum2,.373*.373);
    float entering=1.-.62*fifthPower(1.-L);
    float leaving=1.-.62*fifthPower(1.-V);
    vec3 fill=vec3(.542,.727,.866);
    vec3 beam=entering*leaving*vec3(.516,.573,.644);
    vec3 glint=specular*vec3(.46,.58,.61);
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
vec2 tread(vec2 p,mat2 J,vec2 spacing,float skew,vec2 seed){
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
    float x=local.x-(fract(h.x*79.)-.5)*.25-steer*travel;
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
    // Narrow, burnished ribs have a harder boundary than the tyre mark.
    float a=clamp(footprint,.018,.25);
    float ridge=band(x-.25*width,(.30+.19*s)*width,a)
               +band(x+.25*width,(.30-.19*s)*width,a);
    return vec2(across*s,ridge*(.38+.62*age))*pressure*filterWeight;
}

// A value field at a physical scale, damped along both projected axes.
// Keep the slowly varying lithology when the fine chip field is subpixel.
float stoneVariation(vec2 p,float width){
    float wide=(vnoise(rot37*p*.46)-.5)*bandAtten(.46*width);
    float medium=(vnoise(rot67*p*2.7+4.2)-.5)*bandAtten(2.7*width);
    float grit=0.;
    if(width<.24){
        float w=1.-smoothstep(.018,.24,width);
        grit=w*bandAtten(22.*width)*(vnoise(rotN41*p*22.)-.5);
    }
    return wide*.15+medium*.09+grit*.22;
}

// A wheel turning onto the runway sweeps a circular path. Trace it out
// to the sensed pavement beyond the verge, where the survey distinguishes
// a taxiway from the runway itself. Consider both directions of travel.
float turnPressure(Pavement strip){
    float side=abs(strip.local.x);
    float shoulder=strip.halfWidth+7.;
    float radius=1.35*shoulder;
    float lead=sqrt(shoulder*(2.*radius-shoulder))
              -sqrt(max(.01,side*(2.*radius-side)));
    vec2 axis=strip.axes[1];
    vec2 origin=strip.strip==0?runway12.xy:runway03.xy;
    vec2 hit=origin+strip.axes*vec2(sign(strip.local.x)*shoulder,strip.local.y);
    vec2 uv=(hit-airMin)/airSpan;
    vec2 offset=axis*lead/airSpan;
    float lod=clamp(log2(max(1.,.5*strip.span.y)),1.,2.5);
    float incoming=textureLod(airfield,uv-offset,lod).b;
    float outgoing=textureLod(airfield,uv+offset,lod).b;
    // Departures tend to use the whole length, arrivals have several
    // turnoffs. Concentrate the turning pressure near the physical ends.
    float remaining=min(strip.local.y,strip.extent-strip.local.y);
    float lineup=1.-smoothstep(0.,3.*shoulder,remaining);
    float paved=smoothstep(.16,1.,max(incoming,outgoing));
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
    vec2 tire=tread(p,strip.J,vec2(.59,26.),.0022,vec2(.37,5.62))
             +tread(p,strip.J,vec2(.41,18.),-.0013,vec2(13.71,.24));
    float rolling=exp2(-p.x*p.x/(3.8*3.8));
    float traffic=(vnoise(p*vec2(2.55,.026))-.5)*bandAtten(2.55*strip.span.x);
    float lanes=(vnoise(p*vec2(6.6,.059)+.5)-.5)*bandAtten(6.6*strip.span.x);
    float deposit=clamp(tire.x+.55*traffic+.38*lanes,-.85,.85);

    // At higher sun angles the broad aggregate lobe alone misses the
    // forward peak. The polished lanes expose more smooth binder.
    float stone=azimuthDiffuse(L,V,sum2,mix(.976,.998,load));
    float binder=binderGGX(L,V,sum2,.411*.411);
    float polished=.227*stone+2.38*binder;
    vec3 body=mix(vec3(.058,.106,.133),vec3(.037,.093,.112),load);
    vec3 direct=mix(vec3(.134,.092,.075),vec3(.201,.139,.119),load);
    vec3 mineral=load*vec3(.096,.082,.059);
    vec3 worn=vec3(.759,1.102,1.068+.123*load);
    float variance=1.+grain+traffic*.06;
    float pressure=mix(.14*rolling,.52*gear+.22*rolling,load);
    float polish=max(0.,contact*variance+pressure*.46*deposit);
    // Rubber and soot absorb the aggregate return underneath a smoothed
    // track. They do not extinguish its reflection of the sun.
    float slip=smoothstep(0.,.09,load)*exp2(-(ax-3.3)*(ax-3.3)/(1.26*1.26));
    float covered=load*(.09*rolling+.22*gear)+.10*slip;
    float rubber=slip*clamp(tire.x+.24*traffic+.45*lanes,-.4,.8);
    vec3 road=body*(variance-.46*covered-.32*pressure*deposit)
             +beam*((direct*stone+mineral*binder)*(variance-1.20*covered)+worn*(polished*polish))
                  *(1.-.30*rubber);
    // The heavier, wider wheel paths can leave a directional dielectric
    // sheen on top of the broader marking as they spin up.
    if(tire.y*slip>0.){
        vec2 chips=vec2(19.,1.6);
        float wear=(vnoise(chips*p)-.5)*bandAtten(length(chips*strip.span));
        float glaze=.77*min(.87,tire.y*slip*(1.+1.86*wear));
        float gleam=beam*trackGGX(strip.axes[0],n,ray,L,V,sum2);
        road+=glaze*(vec3(4.93,4.52,4.01)*gleam-.25*road);
    }
    // On the parallel section the guide also carries repeated nose wheels.
    tape.y*=1.-.12*rolling;
    float coverage=tape.x+tape.y;
    if(coverage>0.){
        // Paint is abraded in longitudinal streaks along both wheel paths.
        // Filter the fine variation independently of the wider tyre marks.
        vec2 frequency=vec2(11.5,.84);
        float streak=(vnoise(frequency*p)-.5)*bandAtten(length(frequency*strip.span));
        float wornPaint=rolling*(.27+.54*load+(.16+.27*load)*lanes)+.13*gear*(1.-load);
        float wear=clamp(wornPaint+pressure*.85*deposit+.18*grain+.57*apron,0.,.96);
        vec3 paint=roadMarking(L,V,sum2,sunWeight,tape.y/coverage);
        paint*=1.+.82*grain+.20*streak;
        road=mix(road,paint,min(1.,coverage)*(1.-wear));
    }
    return road;
}
#endif
