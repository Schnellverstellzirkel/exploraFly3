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

// A ribbon of residue on the sheet. Use a parabolic centreline in
// surface millimetres. Convolving the two Gaussian sections with the
// ray bundle preserves their area. As for the finer abrasion atlas,
// scattering follows the change of direction along the local tangent.
float ribbon(vec2 delta,vec2 axis,vec2 radius,float bend,vec2 q,float blur2){
    vec2 across=vec2(-axis.y,axis.x);
    vec2 d=vec2(dot(delta,axis),dot(delta,across));
    float slope=bend*d.x/(radius.x*radius.x);
    d.y-=slope*d.x;
    vec2 width2=radius*radius+blur2;
    float footprint=(radius.x*radius.y)*inversesqrt(width2.x*width2.y);
    float along=dot(q,axis+across*(2.*slope));
    return footprint*exp2(-dot(d*d,1./width2))/(1.+12.*along*along);
}

// Sparse rough deposits on the outer face. The ellipses are in surface
// millimetres. Integrating their blurred sections preserves covered area.
// For each unit of extinguished flux use a Gaussian density over changes
// in tangential direction, normalized by ln(2)/(pi * rx * ry).
vec2 inclusion(vec2 d,vec2 q,vec2 radii,float fraction,vec2 slope,vec2 width,float aperture){
    vec2 v=vec2(dot(d,vec2(.963,.270)),dot(d,vec2(-.270,.963)));
    vec2 s=radii*radii+aperture;
    float peak=fraction*radii.x*radii.y*inversesqrt(s.x*s.y);
    float cover=peak*exp2(-dot(v*v,1./s));
    vec2 scatter=(q-slope)/width;
    float phase=.2206356*exp2(-dot(scatter,scatter))/(width.x*width.y);
    return vec2(cover,phase);
}

// The recording pass reads the composited image at the background's
// row offset. Evaluate fine glass features along the ray reaching the
// same sensor row. Both displacements use recordingMotion's rectified
// projection and the five-pixel bound on the delivered lattice.
layout(push_constant) uniform PaneCapture {
    mat3x4 world,body;
    vec4 lattice; // source size and delivery/source scale
    vec4 sensor;
} plate;

vec2 rayTravel(float depth,vec2 centre,float dt){
    if(depth==0.||depth<=-65500.)return vec2(0.);
    vec4 p=vec4(centre,1.,abs(depth)>=64960.?0.:1./max(.001,abs(depth)));
    vec3 last=depth<0.?p*plate.body:p*plate.world;
    if(last.z<=.01)return vec2(0.);
    vec2 shift=(last.xy/last.z-centre)*dt;
    vec2 delivered=shift*plate.lattice.zw;
    return shift*inversesqrt(1.+.04*dot(delivered,delivered));
}

void depositRay(inout Pane p,inout vec2 q,inout vec3 point,vec3 lamp,inout float incidence,
                inout vec2 scan,float depth,float pitch){
    vec2 centre=(scan+.5)*plate.lattice.xy;
    vec2 slope=2.*scan*vec2(lens.right.w,lens.up.w);
    float dt=equisolidPosition(slope).x*plate.sensor.z;
    vec2 scene=rayTravel(depth,centre,dt);
    float glass=-dot(point-pilot(),lens.forward.xyz*cabinAxes());
    slope+=pitch*(rayTravel(glass,centre,dt)-scene);
    scan-=scene/plate.lattice.xy;
    vec3 ray=normalize(lens.forward.xyz+slope.x*lens.right.xyz-slope.y*lens.up.xyz)*cabinAxes();
    ScreenHit hit=screenHit(windshieldShape,pilot(),ray);
    float vertical;
    p=frontScreen(hit,ray,lamp,pitch,q,vertical);
    point=hit.position;
    incidence=dot(lamp,hit.normal);
}

// Three persistent glints identified from their parallax across the
// moving exterior. Both the incident and exit angles can change.
vec3 lowerWear(Pane p,vec2 q,vec3 point,vec3 lamp,float incidence,vec2 scan,vec3 passing,
               float depth,float pitch){
    vec2 mm=p.uv*1000.;
    vec2 delta=mm-vec2(64.5,-172.3);
    vec2 bead=mm-vec2(467.5,-319.3);
    vec2 tip=mm-vec2(514.3,-262.8);
    if(plate.sensor.z!=0.){
        float margin=12.+15000.*p.footprint/plate.lattice.w;
        if(min(dot(delta,delta),min(dot(bead,bead),dot(tip,tip)))>margin*margin)return passing;
        depositRay(p,q,point,lamp,incidence,scan,depth,pitch);
        vec2 shift=p.uv*1000.-mm;
        delta+=shift;
        bead+=shift;
        tip+=shift;
    }
    float aperture=.18e6*p.footprint*p.footprint;
    float margin=144.+18.*aperture;
    vec2 mark;
    if(dot(delta,delta)<margin)
        mark=inclusion(delta,q,vec2(.69,1.58),.039,vec2(-.555,.444),vec2(.05,.134),aperture);
    else if(dot(bead,bead)<margin)
        mark=inclusion(bead,q,vec2(.81,2.1),.061,vec2(-.925,.224),vec2(.05,.101),aperture);
    else if(dot(tip,tip)<margin)
        mark=inclusion(tip,q,vec2(.76,1.76),.036,vec2(-1.,.15),vec2(.054,.065),aperture);
    else return passing;
    // The solar disc subtends about 9 mrad. Its shadow moves across
    // these marks independently of a blade crossing the pilot's ray.
    float lit=max(0.,incidence)*(1.-blade(point,lamp,scan,.0093));
    return mix(passing,vec3(lit*mark.y),mark.x);
}

// The component of a transmitted ray along a groove is conserved.
// Across it, two flanks scatter toward opposite slopes. The solar
// disc and footprint broaden the narrow axis. Each Gaussian carries
// half the area, hence ln(2)/(2*pi) in tangential direction cosines.
vec3 polishBand(vec2 mm,vec2 q,float pitch,float incidence,vec3 passing){
    vec2 delta=mm-vec2(-241.,136.5);
    vec2 local=vec2(dot(delta,vec2(.894,.448)),dot(delta,vec2(-.448,.894)));
    vec2 width2=vec2(23.*23.,5.*5.)+.17e6*pitch*pitch;
    float r2=dot(local*local,1./width2);
    if(r2>=9.)return passing;
    vec3 cover=vec3(.47,.88,.98)*.00160*exp2(-r2)*23.*5.*inversesqrt(width2.x*width2.y);
    float across=dot(q,vec2(-.5555,.8315));
    float along=dot(q,vec2(.8315,.5555));
    float w=inversesqrt(.0034*.0034+1.4*pitch*pitch);
    vec2 slope=(across+vec2(-.246,.246))/.064;
    float phase=.1103178*w/.064*exp2(-along*along*w*w)
               *dot(exp2(-slope*slope),vec2(1.));
    return mix(passing,vec3(max(0.,incidence)*phase),cover);
}

const vec3 haloSpectrum=vec3(.209,.296,.289);

// Worn areas of the front sheet and the edge of its bonded arch.
vec3 frontWear(Pane p,vec2 q,float beam,float bond,float incidence,float halo,vec3 passing){
    vec2 mm=p.uv*1000.;
    // A narrow reflective streak on the forward sheet has two active
    // sections. Their scatter axes are expressed in the local chart.
    const vec2 across=vec2(.84352,.53710);
    const vec2 along=vec2(.53710,-.84352);
    float gap=dot(mm,across)-203.0;
    float run=dot(mm,along);
    float width2=.34+.17e6*p.footprint*p.footprint;
    if(gap*gap<16.*width2 && run>80. && run<414.){
        float area=sqrt(.34/width2)*exp2(-gap*gap/width2);
        vec2 slope=vec2(dot(q,along),dot(q,across));
        vec3 a=vec3((run-228.)/36.,(slope+vec2(.746,.55))*vec2(12.,3.));
        vec3 b=vec3((run-320.)/16.,(slope+vec2(.734,.47))*vec2(13.,10.));
        float grain=.57+.86*vnoise(mm*.14);
        float scatter=.205*exp2(-dot(a,a))+.15*exp2(-dot(b,b));
        passing+=area*scatter*grain*smoothstep(.0,.68,incidence)*vec3(1.,.98,.85);
    }
    vec2 shoulder=(mm-vec2(-238.,192.))*vec2(.009,.014);
    float r2=dot(shoulder,shoulder);
    if(r2>=3.3)return passing;
    passing=polishBand(mm,q,p.footprint,incidence,passing);
    float grain=vnoise(mm*.31);
    float wear=1.-smoothstep(.0,3.3,r2);
    float density=wear*(.80+.40*grain);

    // Redirect a fraction of the existing halo across the worn shoulder.
    // The pair of broad orders separates along the transverse tangent
    // in proportion to wavelength. The coefficients account for escape
    // through the outward hemisphere (research/traveler/sheen.py).
    const vec3 centre=vec3(.390,.316,.257);
    const vec3 radius=vec3(.117,.0948,.0771); // 30% half-width
    const float span=.62;
    vec2 g=mat2(.973045,.230616,-.230616,.973045)*q;
    vec3 a=(g.y-centre)/radius;
    vec3 b=(g.y+centre)/radius;
    vec3 phase=(.1103178/span)*exp2(-g.x*g.x/(span*span))
              *(exp2(-a*a)+exp2(-b*b))/radius;
    vec3 redirected=vec3(.92,.88,.86)*phase;
    passing+=haloSpectrum*vec3(.30,.11,.157)*smoothstep(.45,.80,incidence)
            *wear*(redirected-halo);

    // Broad forward scatter from the sky-facing residue at the bond.
    // Reduce the direct transmission over the same collecting area.
    float layer=beam*.14*density;
    passing=mix(passing,vec3(.015,.93,2.24),layer);
    float blur2=1.0+.32e6*p.footprint*p.footprint;
    float haze=ribbon(mm-vec2(-270.,175.),vec2(.694,.720),vec2(35.,12.),-8.,q,blur2);
    float deposits=ribbon(mm-vec2(-202.,160.),vec2(-.125,.992),vec2(4.,2.),.45,q,blur2)
                  +ribbon(mm-vec2(-203.,177.),vec2(-.125,.992),vec2(16.,4.7),1.,q,blur2)*.40
                  +ribbon(mm-vec2(-275.,187.),vec2(.992,.125),vec2(5.,2.1),-.7,q,blur2);
    float film=beam*(.08*haze+1.02*deposits)*(.14+grain*1.72);
    passing+=film*vec3(.47,.88,.98);
    // A small amber bead of squeeze-out on the measured seal.
    vec2 bead=mm-vec2(-260.,216.5);
    vec2 spread=vec2(7.5,6.)+blur2;
    float coverage=exp2(-dot(bead*bead,1./spread))*sqrt(59.5/(spread.x*spread.y));
    passing=mix(passing,vec3(1.,.49,.14)*(.53+.28*bond),min(1.,coverage*1.26));
    return passing;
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

// A fixed scatter angle in acrylic spans more external directions
// at grazing exits. Use the mean square of a two-term secant of
// Snell's law across the sun-to-eye chord. The curvature term keeps
// a finite width for the broad wear lobe near grazing.
AirColumn frontVeil(float mu,float chord,float vertical,float cosine,float escape,
                    out float halo) {
    float q=1./(1.+11.28*chord);
    float cone=1.88*q*q;
    const float k=1.493*1.493-1.;
    float c2=cosine*cosine,inv=1./(k+c2);
    float roll=k*inv;
    float scale2=inv*(c2+.25*(1.-mu)*(1.-c2)*roll*roll);
    float slope2=27.*vertical*vertical*scale2;
    // Return the lost cosine integral diffusely through the sheet.
    // See research/traveler/veil.py for the hemispherical estimate.
    halo=cone/(1.+(1.-mu)*slope2*slope2*slope2);
    float beam=halo+.052*escape;
    vec3 scatter=vec3(.059,.078,.106)+beam*haloSpectrum;
    scatter+=forwardLobe(mu,190.)*vec3(.125,.222,.224);
    return AirColumn(scatter,1.-.4*cone);
}

// Physical inner edge of the port retainer, in the plane's own basis.
// Below the separate tabs the lip departs from that plane by up to
// 16 mm. Interpolate position, depth and slopes at 5 mm stations.
// Coefficients from research/traveler/glaze.py.
vec4 retainer(float y){
    const vec4 station[7]=vec4[7](
        vec4(.419,14.521,-.231,-2.955),
        vec4(-.049,11.258,-.795,-3.772),
        vec4(-1.749,6.319,-2.472,-5.777),
        vec4(-4.832,.432,-3.322,-5.231),
        vec4(-8.971,-4.469,-4.899,-4.578),
        vec4(-15.011,-9.393,-5.654,-4.363),
        vec4(-24.742,-15.500,-15.597,-9.483));
    float s=clamp(.20*y+5.,0.,6.);
    int i=min(5,int(s));
    float t=s-float(i);
    vec4 a=station[i],b=station[i+1];
    vec2 c=3.*(b.xy-a.xy)-2.*a.zw-b.zw;
    vec2 d=a.zw+b.zw-2.*(b.xy-a.xy);
    return vec4(a.xy+t*(a.zw+t*(c+t*d)),.20*(a.zw+t*(2.*c+t*3.*d)));
}

vec3 retainerReturn(Pane p,vec2 ray,float glare,vec3 passing){
    vec2 mm=p.uv*1000.;
    if(mm.y< -52.||mm.y>30.||abs(mm.x)>53.||p.cosine<.61)return passing;
    vec2 slope=ray/p.cosine;
    // Intersect a constant-height section and refine once for the eye
    // offset. Project onto the normal of the edge as seen from this eye.
    vec4 edge=retainer(mm.y);
    float y=mm.y+edge.y*slope.y/max(.5,1.-slope.y*edge.w);
    edge=retainer(y);
    vec2 normal=normalize(vec2(1.-slope.y*edge.w,slope.x*edge.w-edge.z));
    float gap=dot(vec2(edge.x,y)-edge.y*slope-mm,normal);
    float upper=smoothstep(-4.,12.,y);
    // The lip screens the worn layer. The backing's second image
    // moves by 2 t tan(theta_t) in the 1/8-inch acrylic. On the arch
    // the two exposed tabs replace this folded return.
    float shift=6.35*dot(ray,normal)*inversesqrt(1.493*1.493-1.+p.cosine*p.cosine);
    const float radius=.65;
    float width2=radius*radius+.4e6*p.footprint*p.footprint;
    float d=gap-(.45+upper*shift);
    float profile=exp2(-d*d/width2)*radius*inversesqrt(width2);
    float clip=smoothstep(-25.,-14.,y)*(1.-smoothstep(2.,5.,y))*smoothstep(.61,.74,p.cosine);
    float shade=clip*profile*(.076+glare*(.58-.18*upper));
    return mix(passing,vec3(.09,.11,.13),shade);
}

// The weathered shoulder spreads the transmitted field over a much
// wider cone. Its lower edge receives additional light from the reveal.
// The projected straight section fits the lower post from 65 to 250 mm
// below the turn, set 39 mm proud of the effective side plane.
vec3 shoulderLight(Pane p,vec2 ray,float mu,float exposed,vec3 radiance){
    float reach=1.-smoothstep(.26*.26,.405*.405,dot(p.uv,p.uv));
    float d=1.-mu;
    float tail=d*d*d;
    float diffuse=.48*tail/(tail+.030*.030*.030);
    float veil=reach*exposed*smoothstep(.48,.79,mu)*diffuse;
    vec2 post=p.uv+.039*ray/max(.4,p.cosine);
    float gap=.305*post.y-post.x;
    float shoulder=smoothstep(.030,.120,-p.uv.y)*exp2(-gap*gap/(.048*.048));
    vec3 fill=vec3(.12,.40,.56)+vec3(.68,.79,.43)*exp2(-d*d/(.042*.042));
    return mix(radiance,fill+.38*shoulder,veil);
}

// A direct forward lobe, a second return through the curved retainer
// and transmission through both surfaces. Move the return along the
// change in tangential ray direction. Pane coordinates are in metres.
vec3 portLight(Pane p,vec3 lamp,float mu,vec2 q,vec3 radiance){
    float incidence=dot(portNormal,lamp);
    float exposed=clippedCone(incidence,0.,.39).x;
    // The retainer illuminates the shoulder most strongly.
    float falloff=.180*.180/(.180*.180+dot(p.uv,p.uv));
    float glare=forwardLobe(mu,.85)*smoothstep(.38,.88,mu)*exposed*(.27+.73*falloff);
    // Away from the direct beam the return is lit by the broad blue
    // opening. Its warm component narrows toward the solar bearing.
    vec3 sunlightFill=vec3(.482,.414,.445)-max(0.,dot(portUp,lamp))*vec3(.024,.12,.12);
    // The finer slopes return light specularly. The heavily worn
    // shoulder returns part of the same illumination over a wider cone.
    // Normalize by luminance before apportioning that diffuse flux.
    const vec3 lip=vec3(2.98,3.75,3.02);
    const vec3 y=vec3(.2126,.7152,.0722);
    vec3 returnLight=lip*(dot(y,sunlightFill)/dot(y,lip));
    sunlightFill=mix(sunlightFill,returnLight,.51*falloff*forwardLobe(mu,35.));
    vec3 fill=mix(vec3(.265,.519,.670),sunlightFill,smoothstep(.835,.975,mu));
    Pane roll=p;
    roll.uv+=vec2(.002,.013)-.070*q;
    float glint=edgeScatter(roll,.032,incidence)*(.51*forwardLobe(mu,26.)+.75*forwardLobe(mu,65.));
    // Fine wear carries the narrow scratches. Its local density over
    // 9.6 mm also modulates the broader halo of unresolved deposits.
    vec4 ink=textureLod(paneMarks,p.uv/(.0006*vec2(2048.,1024.)),4.);
    float wear=clamp(.65*ink.r+3.4*ink.a,0.,.6)-.12;
    // The clearing bends along the shoulder. Move its deposit into
    // the two banks. Their joint integral across the wipe is zero.
    vec2 mm=p.uv*1000.;
    vec2 path=mm+vec2(21.,8.);
    float along=dot(path,vec2(-.584,-.812));
    float h=along-18.;
    float across=dot(path,vec2(.812,-.584))+.9-h*(.073+.0016*h)+.9*(ink.g-.5);
    float taper=smoothstep(1.,13.,along)*(1.-smoothstep(36.,57.,along));
    vec3 widths=vec3(3.9,5.2,5.2);
    vec3 width2=widths*widths+.32e6*p.footprint*p.footprint;
    vec3 delta=across+vec3(0.,7.8,-7.8);
    vec3 band=exp2(-delta*delta/width2)*widths*inversesqrt(width2);
    // The retainer screens the deposit from above.
    taper*=clippedCone(-dot(portUp,lamp),-.326,.175).x;
    float clearing=taper*dot(band,vec3(1.,-.45,-.30));
    // Oriented scores spread the solar halo more strongly across
    // the grooves. Both Gaussians have the same area in projected
    // solid angle. Only the scattered light changes direction.
    const vec2 width=vec2(.048,.14);
    float oriented=exp2(-dot(q*q,1./(width*width)));
    float halo=exp2(-dot(q,q)/(width.x*width.y));
    float layer=glare*(1.-.251*clearing)*(1.+.82*(oriented-halo));
    float through=sheetThrough(p.cosine)*exp2(-(.14+1.46*glare*(1.-.041*clearing))/max(.3,p.cosine));
    vec3 scatter=vec3(.014,.019,.027)+layer*fill
                 +forwardLobe(mu,190.)*vec3(.010,.020,.030);
    scatter+=glare*glare*vec3(.150,.152,.155)*wear;
    glint*=(1.+3.*wear)*(1.-.98*clearing);

    // Deposits displaced by wiping collect in broad fans on either side
    // of the cleaned path. Their return narrows toward the sun.
    if(glare>.005&&dot(p.uv,p.uv)<.25*.25){
        float blur2=.36+.32e6*p.footprint*p.footprint;
        float fan=ribbon(mm-vec2(-50.,-7.),vec2(-.64,.768),vec2(47.,21.),5.,q,blur2);
        float arc=1.7*ribbon(mm-vec2(-54.8,-13.8),vec2(.746,.666),vec2(2.8,.72),-1.2,q,blur2)
                  +.50*ribbon(mm-vec2(-61.5,-4.),vec2(-.47,.883),vec2(2.1,.62),-.3,q,blur2)
                  +.68*ribbon(mm-vec2(-64.5,-32.5),vec2(.55,.835),vec2(1.7,.73),-.4,q,blur2);
        float rim=ribbon(mm-vec2(-32.,-38.),vec2(-.59,-.807),vec2(20.,6.5),1.,q,blur2);
        float grain=vnoise(mm*.56);
        scatter+=glare*glare*(.14*fan*(.78+.44*grain)+.72*arc*(.34+1.32*grain)
                            +.43*rim*(.80+.4*grain))*(1.+.6*wear)*vec3(.81,.95,.93);
    }
    vec2 ray=vec2(dot(lamp,portRight),dot(lamp,portUp))-q;
    radiance=shoulderLight(p,ray,mu,exposed,radiance);
    return retainerReturn(p,ray,glare,radiance*through+scatter+glint*lip);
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
