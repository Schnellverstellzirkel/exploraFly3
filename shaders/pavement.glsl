#ifndef FLY_PAVEMENT_GLSL
#define FLY_PAVEMENT_GLSL
#include "azimuth.glsl"

// Both aggregate binder and paint have dielectric interfaces.
float fifthPower(float x){
    float y=x*x;
    return y*y*x;
}

// GGX with height-correlated Smith visibility for unit directions.
float binderGGX(float L,float V,float sum2,float alpha2){
    float h2=clamp((L+V)*(L+V)/max(1.e-8,sum2),0.,1.);
    float d=1.-(1.-alpha2)*h2;
    float D=alpha2/(3.14159265*d*d);
    float v=sqrt(alpha2+(1.-alpha2)*V*V);
    float l=sqrt(alpha2+(1.-alpha2)*L*L);
    float F=.04+.96*fifthPower(1.-.5*sqrt(sum2));
    return .5*D*F/max(1.e-5,L*v+V*l);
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

vec3 roadMarking(float L,float V,float sum2,float visibility){
    float specular=binderGGX(L,V,sum2,.378*.378);
    float entering=1.-.64*fifthPower(1.-L);
    float leaving=1.-.64*fifthPower(1.-V);
    vec3 fill=vec3(.542,.727,.866);
    vec3 beam=entering*leaving*vec3(1.44,1.58,1.76)+specular*vec3(1.12,1.45,1.6);
    return fill*leaving+beam*(L*visibility);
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
float tread(vec2 p,mat2 J,vec2 spacing,float skew,vec2 seed){
    vec2 g=vec2(1.,skew);
    float span=length(g*J);
    vec2 cell=vec2(dot(g,p),p.y)/spacing+seed;
    vec2 id=floor(cell);
    vec2 h=hash22(id+seed);
    vec2 local=fract(cell)-.5;
    float start=(h.x-.5)*.28;
    float travel=abs(local.y-start);
    float pressure=1.-smoothstep(.07,.34,travel);
    float width=mix(.125,.33,h.y);
    float x=local.x-(fract(h.x*79.)-.5)*.34;
    float footprint=span/spacing.x;
    float soft=sqrt(.006+footprint*footprint);
    float across=band(x,width,min(soft,.25));
    float filterWeight=1.-smoothstep(.15,.55,footprint);
    // A trace can remove material as well as lay it down. Age and
    // wheel slip determine how much of the polished surface remains.
    float age=fract(h.y*39.+h.x*23.);
    float s=2.*age-1.;
    return across*pressure*s*filterWeight;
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

vec3 shadeRunway(Pavement strip,vec3 n,vec3 ray,float tape,float sunWeight){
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
    float gear=exp2(-(ax-1.9)*(ax-1.9)/(1.75*1.75));
    float apron=turnPressure(strip);
    float contact=mix(.26*taxi,.185*exp2(-p.x*p.x/(6.45*6.45))+.26*gear,load)
                  +.39*apron;

    float footprint=length(strip.span);
    float grain=stoneVariation(p,footprint);
    float tire=tread(p,strip.J,vec2(.59,26.),.0022,vec2(.37,5.62))
              +tread(p,strip.J,vec2(.41,18.),-.0013,vec2(13.71,.24));
    float rolling=exp2(-p.x*p.x/(3.8*3.8));
    float traffic=(vnoise(p*vec2(2.55,.026))-.5)*bandAtten(2.55*strip.span.x);
    float lanes=(vnoise(p*vec2(6.6,.059)+.5)-.5)*bandAtten(6.6*strip.span.x);
    float deposit=clamp(tire+.55*traffic+.38*lanes,-.85,.85);

    // Broad aggregate scatter and a separate forward lobe for wear.
    float stone=azimuthDiffuse(L,V,sum2,.68);
    float polished=azimuthDiffuse(L,V,sum2,.99);
    vec3 body=vec3(.066,.081,.093);
    vec3 direct=vec3(.356,.344,.392);
    vec3 worn=vec3(.82,1.08,1.05);
    float variance=1.+grain+traffic*.06;
    float pressure=mix(.14*rolling,.52*gear+.18*rolling,load);
    float polish=max(0.,contact*variance+pressure*.46*deposit);
    // Rubber and soot absorb the aggregate return underneath a smoothed
    // track. They do not extinguish its reflection of the sun.
    float exposed=variance-load*(.16*rolling+.08*gear);
    vec3 road=body*(exposed-.32*pressure*deposit)
             +beam*(direct*(stone*exposed)+worn*(polished*polish));
    if(tape>0.){
        float covered=clamp(rolling*(.30+.43*load)+pressure*.65*deposit+.25*grain,0.,.94);
        road=mix(road,roadMarking(L,V,sum2,sunWeight)*(1.+.82*grain),tape*(1.-covered));
    }
    return road;
}
#endif
