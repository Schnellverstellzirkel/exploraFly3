#ifndef TRAVELER_SCREEN_GLSL
#define TRAVELER_SCREEN_GLSL

// The two unresolved faces of clear acrylic. Sum all internal bounces
// for s and p separately, then average the two transmissions.
float sheetThrough(float cosine) {
    const float i2=1.493*1.493,k=i2-1.;
    float c2=cosine*cosine;
    float s=2.*c2+k,p=(i2*i2+1.)*c2+k;
    return cosine*sqrt(c2+k)*((p+i2*s)/(p*s));
}

// Scatter from the rounded upper bond. Fit the lip to the measured
// arch in cabin metres. A finite source near the ray illuminates the
// bond and the worn strip immediately beneath it.
float archScatter(ScreenHit hit,vec3 ray,vec3 lamp,float mu,float pitch){
    if(mu<=.776||hit.position.z<=-.046)return 0.;
    float x=hit.position.x;
    float lip=.11749+x*(.44013+x*(-1.03794+1.38031*x));
    float h=abs(lip-hit.position.z);
    float width2=.008*.008+pitch*pitch;
    float roll=width2/(width2+h*h);
    float offset=dot(lamp-ray,hit.normal);
    float alignment=1./(1.+30.*offset*offset);
    float angle=forwardLobe(mu,10.)*smoothstep(.776,.904,mu);
    float exposed=smoothstep(-.046,.048,hit.position.z);
    return 1.16*exposed*angle*alignment*roll;
}

// Keep the narrow solar response round.
AirColumn frontVeil(float mu,float chord) {
    float q=1./(1.+11.28*chord);
    float cone=1.88*q*q;
    vec3 scatter=vec3(.059,.078,.106)+cone*vec3(.209,.296,.289);
    scatter+=forwardLobe(mu,190.)*vec3(.125,.222,.224);
    return AirColumn(scatter,1.-.4*cone);
}

// A direct forward lobe, a second return through the curved retainer
// and transmission through both surfaces. Move the return along the
// change in tangential ray direction. All lengths are in metres.
vec3 portLight(Pane p,vec3 lamp,float mu,vec2 q,vec3 radiance){
    float incidence=dot(portNormal,lamp);
    float exposed=clippedCone(incidence,0.,.39).x;
    // The retainer illuminates the shoulder most strongly.
    float falloff=.180*.180/(.180*.180+dot(p.uv,p.uv));
    float glare=forwardLobe(mu,.85)*smoothstep(.38,.88,mu)*exposed*(.27+.73*falloff);
    float through=sheetThrough(p.cosine)*exp2(-(.14+1.46*glare)/max(.3,p.cosine));
    // Away from the direct beam the return is lit by the broad blue
    // opening. Its warm component narrows toward the solar bearing.
    vec3 sunlightFill=vec3(.482,.414,.445)-max(0.,dot(portUp,lamp))*vec3(.024,.12,.12);
    vec3 fill=mix(vec3(.265,.519,.670),sunlightFill,smoothstep(.835,.975,mu));
    vec3 scatter=vec3(.014,.019,.027)+glare*fill
                 +forwardLobe(mu,190.)*vec3(.010,.020,.030);
    Pane roll=p;
    roll.uv+=vec2(0.,.012)-.067*q;
    float glint=edgeScatter(roll,.040,incidence)*forwardLobe(mu,26.);
    // Fine wear carries the narrow scratches. Its local density over
    // 9.6 mm also modulates the broader halo of unresolved deposits.
    vec4 ink=textureLod(paneMarks,p.uv/(.0006*vec2(2048.,1024.)),4.);
    float wear=clamp(.65*ink.r+3.4*ink.a,0.,.6)-.12;
    // A broad wipe along the inner shoulder displaces forward-scattering
    // residue. Its location and dimensions are fixed to the acrylic.
    vec2 path=p.uv+vec2(.026,.008);
    float along=dot(path,vec2(-.584,-.812));
    float across=dot(path,vec2(.812,-.584))+.003*(ink.g-.5);
    float taper=smoothstep(-.003,.009,along)*(1.-smoothstep(.033,.054,along));
    float wipe=exp2(-across*across/(.0036*.0036))*taper;
    // The retainer screens the deposit from above.
    wipe*=clippedCone(-dot(portUp,lamp),-.326,.175).x;
    scatter+=glare*glare*vec3(.150,.152,.155)*(wear-.14*wipe);
    through*=1.+.052*wipe*glare;
    glint*=(1.+2.5*wear)*(1.-(.88-.5*wear)*wipe);
    return radiance*through+scatter+glint*vec3(3.80,3.82,3.08);
}

// The port pilot looks across the cabin through a second window on the
// starboard side. The forward chart ends at the far canopy post.
vec3 starboardLight(vec3 eye,vec3 ray,vec3 lamp,float mu,float pitch,vec3 radiance,
                    vec3 passing,inout Pane pane,inout vec2 q,out float joint){
#include "traveler_axis.inc"
    // Same 4.55 degree roll as traveler::datum().
    vec3 lateral=normalize(right*.9968484+cross(right,axis)*.0793292);
    vec3 up=cross(lateral,axis);
    vec3 centre=lateral*.766+axis*.40;
    vec3 p=eye+ray*(dot(centre-eye,lateral)/max(.05,dot(lateral,ray)));
    joint=1.-smoothstep(.378,.44,dot(axis,p));
    if(joint>0.){
        Pane rightPane=flatScreen(eye,ray,pitch,centre,lateral,axis,up);
        vec3 delta=lamp-ray;
        if(joint>.5){
            pane=rightPane;
            q=vec2(dot(delta,axis),dot(delta,up));
        }
        float transmission=sheetThrough(rightPane.cosine);
        float light=max(0.,dot(lateral,lamp))*forwardLobe(mu,4.5);
        vec3 side=radiance*(.93*transmission)+vec3(.02,.031,.05)+light*vec3(.18,.22,.25);
        passing=mix(passing,side,joint);
    }
    return passing;
}
#endif
