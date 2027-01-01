// Artwork follows each gauge in its own physical plane. Tick and pointer
// widths are half widths in face coordinates. Integrate both edges of a
// stroke over the projected pixel so even a subpixel line loses energy.
float band(float distance,float width,float pixel) {
    vec2 edges=clamp(.5+(vec2(width,-width)-abs(distance))/pixel,0.,1.);
    return edges.x-edges.y;
}

float rectInk(vec2 p,vec2 size,float pixel) {
    return band(p.x,size.x,pixel)*band(p.y,size.y,pixel);
}

vec2 clockwise(vec2 p,float a) {
    float c=cos(a),s=sin(a);
    return mat2(c,s,-s,c)*p;
}

float figures(int value,int digits,vec2 p) {
    float x=p.x*.25+.5*float(digits);
    int place=digits-1-int(floor(x));
    if(place<0 || place>=digits || abs(p.y)>=3.)return 0.;
    int factor=place==0?1:place==1?10:place==2?100:place==3?1000:10000;
    return stencil(abs(value)/factor%10,vec2(4.*fract(x)-2.,p.y));
}

const float revolution=6.28318530718;

// Clock angles increase towards the right. Major and minor strokes use
// the same subdivision. Numbers on a rotating compass turn with its card.
float graduation(vec2 p,float pixel,float start,float span,float divisions,
                 float minor,int step,bool turn) {
    float r=length(p);
    if(r<.42)return 0.;
    float pitch=span/divisions;
    float a=mod(atan(p.x,-p.y)-start+pitch*.45,revolution)-pitch*.45;
    if(a>span+.43*pitch)return 0.;
    float i=round(a/pitch);
    float d=a-i*pitch,small=pitch/minor;
    float dg=d-small*round(d/small);
    float major=abs(d)<.48*small?1.:0.;
    float h=.041+.047*major;
    float marks=band(dg*r,.006+.006*major,pixel)*band(r-.955+h,h,pixel);
    if(step==0 || r>.8)return marks;
    int number=int(i)*step;
    int digits=number>=100?3:number>=10?2:1;
    vec2 label=vec2(r*sin(d),.646-r*cos(d));
    if(!turn)label=clockwise(label,start+i*pitch);
    float ink=figures(number,digits,label*(turn||step>=20?43.:32.));
    return max(ink,marks);
}

float pointer(vec2 p,float angle,float reach,float pixel) {
    vec2 q=clockwise(p,-angle);
    float halfWidth=.011+.026*smoothstep(-reach,-.22,q.y);
    return band(q.x,halfWidth,pixel)*band(q.y+.5*(reach-.12),.5*(reach+.12),pixel);
}

// The AA-5 correction table (Fig. 13) has CAS = IAS + 1 mph from
// 60 through 190 mph indicated. Approximate CAS by equivalent airspeed,
// and let the correction fall to zero below the published range.
const float mphToKnots=.86897624;
float indicatedKnots(){
    float mph=flight.x/.44704;
    return (mph-smoothstep(0.,61.,mph))*mphToKnots;
}

// A conventional airspeed / altitude / rate / tach cluster. The right
// upper indicator shows cross-track displacement from runway 12.
vec3 analogue(vec2 p,float pixel) {
    float r=length(p);

    vec3 card=vec3(.0045,.0060,.0078),ink=vec3(.130,.132,.125);
    float marks=0.,hand=0.;
    if(part==ClockLED){
        vec2 q=p*16.;
        int count=int(observer.w);
        float readout=figures(count/60,2,q+vec2(4.5,0.))+
                      figures(count%60,2,q-vec2(4.5,0.));
        vec2 buttons=vec2(abs(p.x)-.27,p.y-.56);
        return card+vec3(.49,.007,.012)*readout+
               vec3(.01,.05,.10)*rectInk(buttons,vec2(.17,.117),pixel);
    }
    if(part==Ammeter){
        marks=graduation(p,pixel,-.86,1.72,4.,4.,0,false);
        hand=pointer(p,-.16,.83,pixel);
    }else if(part==Coordinator){
        vec3 up=vec3(0.,0.,1.)*cabinAxes()*airframe();
        vec2 q=clockwise(p,-atan(up.x,up.z));
        marks=band(p.y,.018,pixel)*band(abs(p.x)-.80,.095,pixel);
        marks+=rectInk(vec2(abs(p.x)-.53,p.y-.46),vec2(.03,.094),pixel);
        float rail=band(p.y-.55+.28*p.x*p.x,.041,pixel)*band(p.x,.61,pixel);
        hand=max(rectInk(q,vec2(.68,.038),pixel),rectInk(q,vec2(.042,.22),pixel));
        return card+marks*ink+rail*ink+hand*vec3(.086,.045,.009);
    }else if(part==Altimeter){
        marks=graduation(p,pixel,0.,revolution,10.,5.,1,false);
        float turns=flight.y/.3048/1000.;
        hand=max(pointer(p,revolution*turns,.86,pixel),
                 pointer(p,revolution*turns*.1,.48,pixel));
        marks+=.67*figures(2992,4,(p-vec2(.72,.02))*76.);
    }else if(part==Climb){
        marks=graduation(p,pixel,1.57079633,revolution,8.,5.,0,false);
        vec2 q=p-vec2(0.,p.y<0.?-.61:.61);
        marks+=figures(10,2,q*29.)+
               figures(20,2,(p-vec2(.58,0.))*29.);
        float rate=clamp(flight.z/.00508,-2000.,2000.);
        hand=pointer(p,-1.57079633+rate*.00157079633,.84,pixel);
    }else if(part==Course){
        marks=graduation(p,pixel,0.,revolution,12.,6.,3,true);
        float dotTrain=length(vec2(mod(p.x+.09,.18)-.09,p.y));
        marks+=band(dotTrain,.018,pixel)*band(p.x,.56,pixel);
        float deviation=clamp(observer.x/75.,-.48,.48);
        hand=max(rectInk(p-vec2(-deviation,0.),vec2(.016,.48),pixel),
                 rectInk(p,vec2(.49,.012),pixel));
        card*=.55;
    }else{
        bool air=part==Airspeed;
        float start=air?0.:-2.34,span=air?5.68:4.85;
        float fraction=air?indicatedKnots()/180.:flight.w/3500.;
        marks=graduation(p,pixel,start,span,air?9.:7.,5.,air?20:5,false);
        hand=pointer(p,start+span*clamp(fraction,0.,1.),.86,pixel);
        float a=mod(atan(p.x,-p.y)-start,revolution)/span;
        // The handbook specifies the operating arcs in calibrated mph.
        float value=air?a*(180./mphToKnots)+1.:a*3500.;
        float green=air?63.:2200.,limit=air?150.:2700.,red=air?190.:2700.;
        vec3 arc=value<limit?vec3(.014,.19,.092):vec3(.28,.158,.013);
        if(value>green && value<red)card+=arc*band(r-.947,.043,pixel);
        if(air && value>61. && value<120.)card+=ink*band(r-.861,.031,pixel);
        if(abs(value-red)<(air?1.5:26.))card+=vec3(.42,.027,.02)*band(r-.89,.11,pixel);
        if(!air)ink*=vec3(1.,.92,.68);
    }
    if(part!=Course){
        // Printed legends stay under the pointer and the same glass.
        ivec3 ids=part==Altimeter?ivec3(23530,29257,9367):   // ALT
                  part==Climb?ivec3(11117,31183,29847):      // VSI
                  part==Airspeed?ivec3(23277,9367,31183):   // KTS
                  part==Tacho?ivec3(23275,4843,23549):     // RPM
                  ivec3(23530,23549,4843);                  // AMP
        vec2 q=(p+vec2(.0,.206))*51.;
        int i=int(floor(q.x*.25+1.5));
        if(i>=0 && i<3)marks+=.75*stencilMask(ids[i],q-vec2(4.*float(i-1),0.));
    }
    float pin=1.-smoothstep(.056,.076,r);
    return mix(card+ink*clamp(marks,0.,1.)+hand*vec3(.237,.242,.230),
               vec3(.028,.031,.028),pin);
}

vec3 primaryFlight(vec2 p,float pixel) {
    mat3 body=cabinAxes()*airframe();
    float bank=atan(-body[0].z,body[2].z);
    float pitch=asin(clamp(body[1].z,-1.,1.));
    vec2 q=clockwise(p*vec2(1.39,1.),bank)-vec2(0.,pitch*2.7);
    vec3 bg=mix(vec3(.005,.071,.238),vec3(.146,.073,.011),smoothstep(-pixel,pixel,q.y));
    float line=band(q.y,.011,pixel)+.75*band(mod(q.y+.1178,.2356)-.1178,.009,pixel)*
               band(q.x,.24,pixel);
    bg+=vec3(.30,.34,.36)*line;
    vec2 crossbar=vec2(abs(p.x)-.24,p.y);
    bg+=vec3(.42,.27,.028)*rectInk(crossbar,vec2(.17,.02),pixel);
    if(abs(p.x)>.64){
        bool left=p.x<0.;
        float value=left?indicatedKnots():flight.y/.3048;
        float scale=left?10.:100.;
        float y=p.y/.32-value/scale;
        float x=abs(p.x)-.81;
        bg*=.37;
        float tape=y>.5?0.:figures(int(-round(y)*scale),left?3:4,
                                    vec2(x*sign(p.x)*69.,fract(y+.5)*16.-8.));
        float ticks=band(fract(y*2.+.5)-.5,.04,pixel*6.)*band(x+.138,.035,pixel);
        bg+=vec3(.14,.20,.25)*(tape+ticks);
        if(abs(p.y)<.13){
            bg=vec3(.001,.003,.008)+vec3(.47,.54,.5)*
               figures(int(round(value)),left?3:4,vec2(x*sign(p.x)*55.,p.y*28.));
        }
    }
    return bg;
}

vec3 rose(vec2 p,float pixel) {
    p.x*=1.39;
    vec3 f=(cabinAxes()*airframe())[1];
    float bearing=2.256+atan(f.x,f.y);
    float ticks=graduation(p,pixel,-bearing,revolution,12.,6.,3,true);
    vec2 q=clockwise(p,bearing-2.256);
    float line=rectInk(q,vec2(.014,.68),pixel);
    float plane=max(rectInk(p,vec2(.29,.022),pixel),rectInk(p,vec2(.022,.20),pixel));
    return vec3(.001,.003,.007)+vec3(.24,.27,.29)*(ticks+plane)+
           vec3(.012,.245,.102)*(line+band(length(p)-.42,.009,pixel));
}

vec3 chart(vec2 p,float pixel) {
#include "airfield_layout.inc"
    bool reader=part==MovingMap;
    vec2 ratio=reader?vec2(1.,2.05):vec2(1.,.5625);
    float metres=reader?1200.:3200.;
    vec2 d=(p-vec2(0.,.23))*ratio;
    vec2 pos=observer.xy+metres*d*vec2(1.,-1.);
    vec3 paper=reader?vec3(.049,.037,.036):vec3(.042,.014,.025);
    vec2 grid=abs(fract(pos*.001+.5)-.5);
    paper+=vec3(.017,.014,.021)*band(min(grid.x,grid.y),.004,metres*pixel*.001);
    float pavement=min(segDist(pos,runway12.xy,runway12.zw),
                       segDist(pos,runway03.xy,runway03.zw));
    float distance=length(pos-vec2(0.,914.));
    float route=band(pos.x,6.,metres*pixel)*float(pos.y<0.);
    paper+=vec3(.072,.03,.067)*band(distance-926.,6.,metres*pixel);
    paper=mix(paper,vec3(.016,.014,.027),band(pavement,17.,metres*pixel));
    paper+=vec3(.12,.005,.087)*route;
    vec2 f=(cabinAxes()*airframe())[1].xy;
    vec2 arrow=clockwise(d,-atan(f.x,f.y));
    float icon=band(segDist(vec2(abs(arrow.x),arrow.y),vec2(0.,-.079),vec2(.055,.058)),.015,pixel);
    paper+=icon*vec3(.16,.29,.48);
    if(reader && (p.y<-.54 || p.y>.78)){
        paper=vec3(.003,.007,.021);
        paper+=vec3(.009,.02,.063)*band(p.y+.79,.089,pixel);
        paper+=vec3(.17,.165,.20)*band(p.y+.85,.035,pixel);
        vec2 tab=vec2(fract(2.5*p.x+.5)-.5,p.y-.9);
        paper+=vec3(.085)*rectInk(tab,vec2(.185,.044),pixel);
        paper+=vec3(.10,.15,.21)*figures(int(flight.y/.3048),4,(p+vec2(.61,.645))*30.);
    }else if(!reader && abs(p.x)>.58){
        paper=vec3(.013,.031,.072);
        float line=band(fract(p.y*2.+.5)-.5,.018,pixel*2.);
        // Selected and standby communication / navigation frequencies.
        int row=int(clamp(floor(2.*p.y+2.),0.,3.));
        ivec4 values=p.x<0.?ivec4(1227,1215,1103,1147):ivec4(1240,1263,1138,1086);
        float field=figures(values[row],4,vec2((p.x-.79*sign(p.x))*49.,
                            (fract(p.y*2.)-.5)*9.));
        paper+=vec3(.062,.119,.162)*(line+field);
    }
    return paper;
}

vec3 deckFinish(vec3 n,vec3 v,vec3 light) {
    float pixel=max(.0001,.5*(length(dFdx(tex))+length(dFdy(tex))));
    float face=abs(dot(v,n));
    vec3 r=reflect(-v,n);
    // Effective solid angle of the clear canopy. A little convexity
    // and a different backing depth on each cover break up reflections.
    vec3 sky=vec3(.19,.245,.31);
    if(part>=Ammeter){
        vec3 base;
        if(part<=Tacho)base=analogue(tex,pixel);
        else if(part==Attitude)base=primaryFlight(tex,pixel);
        else if(part==CompassRose)base=rose(tex,pixel);
        else if(part==Comms){
            int code=fill.x<0.?1200:int(round(flight.y/.3048));
            base=vec3(.006,.004,.006)+vec3(.28,.049,.008)*
                 figures(code,4,tex*vec2(13.,4.7));
        }else base=chart(tex,pixel);
        float edge=part<=Tacho?length(tex):max(abs(tex.x),abs(tex.y));
        float shade=1.-.56*smoothstep(.83,1.,edge);
        vec3 normalDelta=airframe()*vec3(tex.x,0.,-tex.y);
        vec3 ray=reflect(-v,normalize(n+normalDelta*(part<=Tacho?.20:.038)));
        float outside=smoothstep(.04,.31,ray.z)*smoothstep(.21,.45,abs(ray.x));
        // Recessed glasses reflect the two side lights and a narrower
        // band reaching through the rear quarter of the canopy.
        outside+=.54*smoothstep(.29,.52,ray.z)*smoothstep(-.86,-.73,ray.y);
        float bar=band(ray.x+.31*ray.z,.046,.054);
        outside*=1.-.84*bar;
        float fres=.029+.91*pow(clamp(1.-face,0.,1.),5.);
        return base*shade+sky*fres*(.37+3.06*outside);
    }
    if(part==Legend){
        float ink=stencilMask(int(round(fill.x)),tex*vec2(2.,3.));
        return mix(vec3(.004,.006,.008),vec3(.21,.23,.22),ink);
    }
    float upper=smoothstep(-.86,-.35,local.z);
    float underneath=.69+.31*(1.-smoothstep(-.88,-.27,local.z));
    float port=smoothstep(-.8,-.25,-local.x);
    float skylight=.72+.32*max(n.z,0.)+.20*port;
    float matte=part==Powder?.012:part==Bakelite?.005:part==Rubber?.002:
                part==Footwell?.0018:part==Trim?.070:part==Cushion?.026:.012;
    vec3 diffuse=matte*vec3(.83,.94,1.11);
    bool metal=part==Nickel||part==Brushed||part==Screw;
    if(metal)diffuse=vec3(.041,.045,.048);
    if(part==Ivory)diffuse=vec3(.161,.152,.127);
    if(part==RedKnob)diffuse=vec3(.266,.009,.006);
    vec2 coating=(local.xz+local.y*vec2(.81,.26))*1310.;
    float grain=weatherNoise2(coating)*weatherFilter(.64*length(fwidth(coating)));
    float tone=1.+grain*(part==Powder?.26:.12);
    float rough=part==Nickel?.13:metal?.26:.48;
    float strip=smoothstep(.36-rough,.47+rough,r.z)*smoothstep(.19,.43,abs(r.x));
    float fres=pow(max(0.,1.-face),3.);
    vec3 spec=sky*(.18+strip)*(metal?.92:.021+.13*fres);
    if(metal && abs(n.y)<.8){
        float angle=atan(tex.y,tex.x);
        float grooves=.76+.24*cos(32.*angle)*weatherFilter(4.*pixel);
        spec*=grooves;
    }
    float direct=pow(max(0.,dot(r,light)),metal?48.:15.)*max(0.,dot(n,light));
    spec+=vec3(.48,.40,.32)*direct*(metal?1.:.092);
    if(part==Screw){
        vec2 q=clockwise(tex,.9);
        float slot=rectInk(q,vec2(.67,.12),pixel);
        return (diffuse+spec)*(.26+.53*length(tex))*(1.-slot*.91);
    }
    // Estimate blocked flux from the overhang and the deep side reveals.
    vec3 p=local*airframe();
    float side=1.-.53*smoothstep(.27,.59,abs(p.x-.225));
    float lip=.56+.44*smoothstep(.32,.54,-p.z);
    float falloff=.25+.75*smoothstep(-.95,-.56,p.z);
    return (diffuse*skylight*tone+spec)*(.48+.52*upper)*underneath*side*lip*falloff;
}
