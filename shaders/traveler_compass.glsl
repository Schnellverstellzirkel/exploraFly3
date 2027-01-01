#include "traveler_compass.inc"

// The white aeroplane is fixed to the cover. Dimensions in millimetres.
float indexStroke(vec2 p,float fw){
    p.x=abs(p.x);
    vec2 a=vec2(2.35,11.4),b=vec2(13.45,1.3),c=vec2(13.45,-2.),
         d=vec2(1.95,2.85),e=vec2(1.84,-6.5),f=vec2(5.55,-10.65),g=vec2(5.55,-13.);
    float wing=min(segDist(p,a,b),min(segDist(p,b,c),segDist(p,c,d)));
    float tail=min(segDist(p,e,f),min(segDist(p,f,g),segDist(p,g,vec2(0.,-11.45))));
    float body=min(segDist(p,vec2(0.,22.),a),segDist(p,d,e));
    return 1.-smoothstep(.49-fw,.49+fw,min(body,min(wing,tail)));
}

// The scale has a narrow single-stroke alphabet. Distances are in the
// plane of the ink. Adjacent figures share the same stroke width.
float dialStroke(int value,vec2 p){
    vec2 a=vec2(1.34,2.38),b=vec2(1.34,-2.38);
    if(value==0)return abs(length(vec2(p.x,max(0.,abs(p.y)-1.04)))-1.34);
    if(value==1)return min(segDist(p,vec2(.24,b.y),vec2(.24,a.y)),
                           segDist(p,vec2(.24,b.y),vec2(-.84,-1.37)));
    if(value==2){
        float head=max(abs(length(p-vec2(0.,-1.11))-1.27),p.y+1.11-.62*p.x);
        return min(head,min(segDist(p,vec2(1.09,-.45),-b),segDist(p,-b,a)));
    }
    if(value==3||value==18){
        // Two lobes. Turn the upper one through 180 degrees for S.
        vec2 q=value==18&&p.y<0.?-p:vec2(p.x,abs(p.y));
        float arc=max(abs(length(q-vec2(0.,1.19))-1.19),-q.x);
        return min(arc,segDist(q,vec2(-1.04,2.19),vec2(0.,2.38)));
    }
    if(value==4){
        float v=segDist(p,vec2(.68,b.y),vec2(.68,a.y));
        return min(v,min(segDist(p,vec2(.68,b.y),vec2(-1.48,.78)),
                         segDist(p,vec2(-1.48,.78),vec2(1.41,.78))));
    }
    if(value==5||value==6){
        float loop=abs(length(p-vec2(.0,1.08))-1.30);
        if(value==6)return min(loop,min(segDist(p,vec2(-1.27,1.08),vec2(-1.12,-.93)),
            max(abs(length(p-vec2(.16,-1.10))-1.28),max(p.y+1.10,p.x-.20))));
        float top=min(segDist(p,-a,b),segDist(p,-a,vec2(-1.34,.14)));
        float end=segDist(p,vec2(-1.14,2.20),vec2(0.,2.38));
        float middle=segDist(p,vec2(-1.34,.14),vec2(.0,-.22));
        return min(min(top,middle),min(end,max(loop,-p.x)));
    }
    if(value==9){ // E
        float arms=min(segDist(vec2(p.x,abs(p.y)),-b,a),
                       segDist(p,vec2(-1.34,0.),vec2(.82,0.)));
        return min(arms,segDist(p,-a,-b));
    }
    if(value==27){ // W
        vec2 q=vec2(abs(p.x),p.y);
        return min(segDist(q,vec2(1.98,-2.38),vec2(.97,2.38)),
                   segDist(q,vec2(.97,2.38),vec2(0.,-.56)));
    }
    return min(segDist(vec2(abs(p.x),p.y),a,b),segDist(p,-a,a)); // N
}

// A dry vertical card. The shaft follows the projection of the local
// field on the aeroplane's horizontal plane, including magnetic dip.
// The miter gears turn the card as seen through the fixed index.
float compassInk(vec2 p,float fw){
    float radius=length(p);
    if(radius<17.5||radius>35.5)return 0.;
    const vec3 field=vec3(-.813304,-.581839,-1.03734);
    mat3 body=cabinAxes()*airframe();
    vec2 flux=(field*body).xy;
    // At zero magnetic torque use the horizontal field as the datum.
    if(dot(flux,flux)<1.e-8)flux=(vec3(field.xy,0.)*body).xy;
    float angle=atan(p.x*flux.y-p.y*flux.x,dot(p,flux));
    const float stepAngle=3.14159265/6.;
    float number=round(angle/stepAngle);
    float dx=angle-number*stepAngle;
    if(radius>26.7){
        // Ten degree strokes alternate with shorter five degree spots.
        float fine=dx-(stepAngle/3.)*round(dx/(stepAngle/3.));
        vec2 q=vec2(radius*sin(fine),radius*cos(fine));
        float bar=max(abs(q.x)-.61,abs(q.y-31.96)-2.60);
        float dot5=length(vec2(abs(q.x)-2.77,q.y-31.72))-.28;
        return .78*(1.-smoothstep(-fw,fw,min(bar,dot5)));
    }
    vec2 uv=vec2(radius*sin(dx),23.06-radius*cos(dx));
    int value=3*int(mod(number,12.));
    float d=value<=9||value==18||value==27?dialStroke(value==0?-1:value,uv)
           :min(dialStroke(value/10,uv+vec2(1.98,0.)),dialStroke(value%10,uv-vec2(1.98,0.)));
    return 1.-smoothstep(.46-fw,.46+fw,d);
}

// Cosine-weighted solid angle of the circular opening at a point on
// the card. The cover shortens the apparent path through the bezel.
const float dialRecess=1.35,dialAir=2.5,dialCover=1.35,dialIOR=1.49;
const float dialGap=dialRecess+dialAir+dialCover/dialIOR;
float dialAperture(vec2 p){
    float k=dialOpening*dialOpening-dialGap*dialGap-dot(p,p);
    float w=2.*dialGap*dialOpening;
    return .5+.5*k*inversesqrt(k*k+w*w);
}

vec3 compassGlass(vec3 n,vec3 v,vec3 light,float bounce){
    float cosine=max(.04,dot(n,v));
    vec2 tangent=vec2(dot(v,dialRight),dot(v,dialUp));
    // Trace the eye ray to the card through the transparent cover and
    // the air gap. Keep the two layers aligned even from the other seat.
    float inside=inversesqrt(dialIOR*dialIOR-dot(tangent,tangent));
    vec2 p=tex-tangent*(dialAir/cosine+dialCover*inside);
    float fw=max(.02,.42*length(fwidth(tex)));
    float index=indexStroke(tex,fw);
    float ink=compassInk(p,fw);
    float rim=smoothstep(32.,dialOpening,length(tex));
    float exposure=(.12+2.10*bounce)*dialAperture(p);
    vec3 card=vec3(.0039,.0085,.0113)+ink*vec3(.045,.054,.049);
    card*=exposure*(1.-smoothstep(34.1,35.6,length(p)));
    card+=index*vec3(.024,.027,.024)*(.18+1.97*bounce);
    // A low sun through a side window can reach the printed card
    // through the bezel. The aperture clips that light at the rim.
    float lit=max(0.,dot(n,light));
    vec2 shift=vec2(dot(light,dialRight),dot(light,dialUp));
    float stop=1.-smoothstep(dialOpening-1.3,dialOpening,length(p+shift*(dialGap/max(.04,lit))));
    float side=smoothstep(.24,.75,abs(dot(light,airframe()[0])));
    card+=vec3(.39,.378,.31)*lit*side*(ink*stop+.52*index);
    // The aft glazing and roof move in reflection, independently of
    // the turning scale. The top of the case shelters the glass.
    vec3 r=reflect(-v,n);
    float roof=smoothstep(.18,.68,r.z);
    float window=smoothstep(.26,.86,abs(r.x))*(1.-roof);
    vec3 cabin=vec3(.092,.149,.181)+roof*vec3(.078,.095,.105)+window*vec3(.144,.194,.218);
    cabin*=.32+.80*bounce+.77*smoothstep(.24,.45,(cabinAxes()*r).z);
    Abrasion cover=abrasion(paneMarks,tex*.001,.001*length(fwidth(tex)),
                           vec2(dot(v+light,dialRight),dot(v+light,dialUp)));
    // The returned ray also passes the rolled lip. Near the edge the
    // blackened shoulder replaces part of the window reflection.
    vec2 exitPoint=tex-tangent*(dialRecess/cosine);
    cabin*=.25+.75*dialAperture(exitPoint);
    vec3 haze=vec3(.009,.012,.014)*(cover.dust+.10*rim)+cover.glint*vec3(.16,.19,.22);
    // Both side returns feed the turned edge of the cover. Approximate
    // the spread over the round trip to the card by two vertical strips.
    const float span=2.*(dialAir+dialCover);
    vec2 reach=dialOpening+vec2(tex.x,-tex.x);
    vec2 strip=1.-reach*inversesqrt(reach*reach+span*span);
    vec2 incident=max(vec2(0.),dot(light,dialRight)*vec2(-1.,1.));
    haze+=vec3(.009,.017,.024)*dot(strip,.60+2.55*incident);
    return mix(cabin,card,paneTransmission(cosine))+haze;
}

vec3 compassFinish(vec3 n,vec3 v,vec3 light){
    float bounce=max(0.,dot(airframe()[2],light));
    if(part==CompassFace)return compassGlass(n,v,light,bounce);
    AnodizedWeather an=anodizedFinish(local,n);
    vec3 np=normalize(n+an.normalPerturb*.16);
    vec3 r=reflect(-v,np);
    float edge=pow(1.-clamp(abs(dot(n,v)),0.,1.),4.);
    float direct=max(0.,dot(n,light));
    float sky=smoothstep(-.2,.46,r.z);
    if(part==CompassSide){
        // The pale wrap and its rolled rear seam see both the forward
        // sky and a wide solar reflection over the brushed aluminium.
        float seam=1.-smoothstep(.18,.58,abs(fill.x-57.5));
        float rivet=1.-smoothstep(.76,1.24,length(vec2(fill.x-59.7,abs(tex.y-49.)-30.)));
        // Polishing broadens the lobe across the sheet.
        float vertical=dot(r-light,dialUp);
        float glint=.036/(.036+.10*max(0.,1.-dot(r,light))+.45*vertical*vertical);
        float shade=1.-blade(local,light,scan,.0093);
        float lamp=direct*(.30+1.28*glint*glint)*shade;
        float turn=smoothstep(77.,84.,tex.y);
        vec3 base=vec3(.269,.315,.291)*(.83+.17*sky+.16*edge);
        base+=vec3(.927,1.,.846)*lamp;
        return base*(1.-.40*seam-.64*rivet)*(.989-.24*turn)*(.8+.2*an.toneMult);
    }
    if(part==CompassCase){
        if(fill.x<0.){
            vec2 q=abs(tex);
            float slot=max(min(q.x,q.y)-.19,max(q.x,q.y)-1.06);
            float drive=smoothstep(-.14,.14,slot);
            return vec3(.009,.013,.017)*(.26+drive*(.44+.77*sky+direct));
        }
        float wall=abs(dot(n,dialRight));
        float rim=1.-smoothstep(0.,26.,min(tex.x,87.-tex.x));
        float shoulder=smoothstep(83.,105.,tex.y);
        vec3 black=vec3(.0032,.0097,.0146)*(.17+2.34*bounce);
        vec3 wrap=vec3(.009,.015,.020)*(wall+1.03*rim+.42*shoulder)*(.22+2.06*bounce);
        return (black+wrap)*(an.toneMult+.55*edge)+vec3(.023,.026,.027)*direct;
    }
    // Light entering under the hood and under the compensator is
    // mostly reflected off the dashboard and the side windows.
    float level=part==CompassBase?.102:fill.x;
    float window=smoothstep(-.15,.85,abs(r.x));
    float lightness=.34+.78*bounce+.21*window+.32*sky+.51*edge;
    vec3 base=vec3(.66,.88,1.12)*level*lightness*an.toneMult;
    if(part==CompassBase){
        float contact=length(max(abs(vec2(tex.x-43.,fill.x-32.))-vec2(13.,23.),0.));
        base*=.48+.52*smoothstep(.0,12.,contact);
    }
    return base+level*vec3(.98,.95,.89)*(1.14*direct+1.18*metalSun(np,r,light,.072));
}
