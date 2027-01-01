#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "airfield_light.glsl"
#include "traveler.inc"
#include "traveler_instruments.glsl"
#include "blade.glsl"
#include "weathering.glsl"
#include "fibre.glsl"
#include "traveler_glass.glsl"
#include "abrasion.glsl"
layout(binding=5) uniform sampler2D paneMarks;
layout(location=0) in vec3 local;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 tex;
layout(location=3) flat in int part;
layout(location=4) noperspective in vec2 scan;
layout(location=5) in vec3 fill;
layout(location=0) out vec4 hdr;

// Exact 2D line-segment SDF for crisp anti-aliased cockpit stencils & compass glyphs.
float segDist(vec2 p,vec2 a,vec2 b){
    vec2 pa=p-a,ba=b-a;
    float h=clamp(dot(pa,ba)/max(1e-6,dot(ba,ba)),0.,1.);
    return length(pa-ba*h);
}

// Smoothly filtered 3x5 engraved compass numerals (vintage optically softened ink).
float stencilBit(int mask,ivec2 ix){
    if(ix.x<0||ix.x>=3||ix.y<0||ix.y>=5)return 0.;
    return float((mask>>(ix.y*3+ix.x))&1);
}

float stencilMask(int mask,vec2 coordinate){
    vec2 p=coordinate+vec2(1.,2.);
    ivec2 i=ivec2(floor(p));
    vec2 f=fract(p);
    vec2 u=f*f*(3.-2.*f);
    float a=stencilBit(mask,i);
    float b=stencilBit(mask,i+ivec2(1,0));
    float c=stencilBit(mask,i+ivec2(0,1));
    float d=stencilBit(mask,i+ivec2(1,1));
    float v=mix(mix(a,b,u.x),mix(c,d,u.x),u.y);
    return smoothstep(.24,.76,v);
}

float latchInk(vec2 mm){
    // PUSH, arrow, TO, UNLOCK. Dimensions on the moulding in millimetres.
    const int stencilID[12]=int[12](4843,31597,31183,23533,9367,31599,31597,24573,29257,31599,29263,23277);
    vec2 p=mm-vec2(8.,-25.);
    p=mat2(.997,.081,-.081,.997)*p;
    float inside=1.-smoothstep(-.2,.2,max(abs(p.x)-21.8,abs(p.y)-21.5));
    if(inside<.01)return -1.;
    bool title=p.y< -6.;
    bool pre=p.y<12.;
    vec2 q=title?p-vec2(.1,-11.):p-vec2(-2.2,pre?7.2:15.);
    q/=title?1.83:1.04;
    float count=title?4.:(pre?2.:6.);
    float x=(q.x+2.*count+.5)/4.;
    int k=int(floor(x));
    float text=0.;
    if(k>=0 && float(k)<count){
        text=stencilMask(stencilID[k+(title?0:(pre?4:6))],vec2(4.*fract(x)-2.,q.y));
    }
    vec2 arrow=p-vec2(-12.,-1.);
    float bar=max(abs(arrow.y)-2.3,abs(arrow.x+2.)-5.8);
    float head=max(-arrow.x-1.,abs(arrow.y)+.69*arrow.x-3.7);
    return inside*(1.+max(text,1.-smoothstep(-.22,.22,min(bar,head))))-1.;
}

float stencil(int digit,vec2 coordinate){
    const int glyphs[10]=int[10](31599,29850,29671,31207,18925,31183,31695,18727,31727,31215);
    return stencilMask(glyphs[digit],coordinate);
}

// Cardinal letters N, E, S, W matching the PAI-700 vertical card compass in REF.
float cardinalGlyph(int textValue,vec2 uv){
    if(textValue==9) return stencilMask(29391,uv); // E
    if(textValue==18)return stencilMask(31183,uv); // S
    if(textValue==0){ // N
        float d=min(segDist(uv,vec2(-1.15,-2.0),vec2(-1.15,2.0)),
                min(segDist(uv,vec2( 1.15,-2.0),vec2( 1.15,2.0)),
                    segDist(uv,vec2(-1.15,-2.0),vec2( 1.15,2.0))));
        return 1.-smoothstep(.38,.92,d);
    }
    // W (textValue==27)
    float d=min(min(segDist(uv,vec2(-1.55,-2.0),vec2(-0.85,2.0)),
                    segDist(uv,vec2(-0.85, 2.0),vec2( 0.0,-0.35))),
                min(segDist(uv,vec2( 0.0,-0.35),vec2( 0.85,2.0)),
                    segDist(uv,vec2( 0.85, 2.0),vec2( 1.55,-2.0))));
    return 1.-smoothstep(.36,.88,d);
}

float card(vec2 p){
    const float stepAngle=3.14159265/6.;
    // The card and panel rose use the same measured aircraft datum.
    vec3 shaft=(cabinAxes()*airframe())[1];
    float heading=2.256+atan(shaft.x,shaft.y);
    float angle=atan(p.x,p.y)+heading;
    float r=length(p);
    float number=round(angle/stepAngle);
    float dx=angle-number*stepAngle;
    float fine=dx-(stepAngle/6.)*round(dx/(stepAngle/6.));
    // Slightly softer vintage dial ticks with gentle inner/outer falloff.
    float ticks=(1.-smoothstep(.008,.028,abs(fine)))*
                smoothstep(abs(dx)<.024?.72:.81,.855,r)*(1.-smoothstep(.915,.965,r));
    vec2 uv=vec2(r*sin(dx),.655-r*cos(dx))*30.5;
    int textValue=3*int(mod(number,12.));
    float ink;
    if(textValue==0||textValue==9||textValue==18||textValue==27){
        ink=cardinalGlyph(textValue,uv);
    }else if(textValue>9){
        ink=max(stencil(textValue/10,uv+vec2(2.05,0.)),
                stencil(textValue%10,uv-vec2(2.05,0.)));
    }else{
        ink=stencil(textValue,uv);
    }
    // Vintage miniature aircraft outline silhouette in the center of the card.
    float ax=abs(p.x);
    float nose=segDist(vec2(ax,p.y),vec2(.0,.47),vec2(.055,.26));
    float fuse=segDist(vec2(ax,p.y),vec2(.055,.26),vec2(.048,-.31));
    float wingF=segDist(vec2(ax,p.y),vec2(.055,.15),vec2(.41,-.09));
    float wingB=segDist(vec2(ax,p.y),vec2(.41,-.09),vec2(.050,-.07));
    float tailF=segDist(vec2(ax,p.y),vec2(.048,-.24),vec2(.17,-.34));
    float tailB=segDist(vec2(ax,p.y),vec2(.17,-.34),vec2(.0,-.32));
    float planeD=min(min(nose,fuse),min(min(wingF,wingB),min(tailF,tailB)));
    float plane=(1.-smoothstep(.007,.032,planeD))*.54;
    return clamp(max(ink*.88,max(ticks*.82,plane)),0.,1.);
}

// The vinyl placard is slightly canted on the curved brow. Distances
// are in millimetres on its tangent plane. Retain the footprint of
// each stroke when the pilot glances across the panel.
vec3 browMark(vec3 paint,float wear){
    vec3 mm=1000.*(local-vec3(.40527,.76984,-.25225));
    vec2 p=vec2(dot(mm,vec3(.98484,-.03575,.16977)),dot(mm,vec3(.16380,-.13090,-.97777)));
    float w=max(.08,.55*length(fwidth(p)));
    vec2 edge=abs(p+vec2(5.,0.))-vec2(50.,9.2);
    float plate=1.-smoothstep(-w,w,max(edge.x,edge.y));
    if(plate==0.)return paint;
    float d=100.;
    if(p.x< -34.){
        vec2 q=p+vec2(41.8,0.);
        d=min(segDist(vec2(abs(q.x),q.y),vec2(4.,-5.8),vec2(4.,5.8)),
              segDist(q,vec2(-4.,-5.8),vec2(4.,5.8)));
    }else if(p.x< -18.||(p.x>-.6&&p.x<14.)){
        // The two round letters share one punch.
        vec2 q=p-vec2(p.x< -18.?-27.:6.9,0.);
        d=abs(length(q*vec2(1.,.809))-4.76);
    }else if(p.x<0.){
        vec2 q=p+vec2(7.1,0.);
        d=min(segDist(vec2(abs(q.x),q.y),vec2(3.9,-5.8),vec2(3.9,5.8)),
              segDist(q,vec2(-3.9,0.),vec2(3.9,0.)));
    }else if(p.x<25.5){
        d=min(segDist(p,vec2(16.7,-5.8),vec2(16.7,5.8)),
              segDist(p,vec2(16.7,5.8),vec2(23.4,5.8)));
    }else{
        vec2 q=p-vec2(30.5,0.);
        d=min(segDist(q,vec2(-2.8,-5.8),vec2(-2.8,5.8)),
              segDist(vec2(q.x,abs(q.y)),vec2(-2.8,5.8),vec2(0.,5.8)));
        if(q.x>0.)d=min(d,abs(length(q*vec2(1.,.93))-5.4));
    }
    float ink=1.-smoothstep(1.05-w,1.05+w,d);
    return mix(paint,mix(vec3(.0016,.0023,.0045),vec3(.075,.085,.098),ink)*wear,plate);
}

// Fast GGX microfacet specular term for local cabin hardware reflections.
float cabinGGX(vec3 n,vec3 v,vec3 l,float rough){
    vec3 h=normalize(v+l);
    float nh=max(0.,dot(n,h));
    float a=max(.04,rough*rough);
    float a2=a*a;
    float d=nh*nh*(a2-1.)+1.;
    return a2/(3.14159265*max(1e-5,d*d));
}

#include "traveler_panel.glsl"
#include "traveler_wing.glsl"

// Finite solar reflection on turned metal. Across a small cylinder the
// normal can sweep appreciably within a pixel. Integrating the two linear
// slopes adds (dx² + dy²) / 12 to the normal variance. Reflection doubles
// the angle and 1 - cos(theta) is approximately half its square.
float metalSun(vec3 n,vec3 r,vec3 light,float width){
    vec3 x=dFdx(n),y=dFdy(n);
    float cone=width+(dot(x,x)+dot(y,y))*(1./6.);
    float d=cone+max(0.,1.-dot(r,light));
    return max(0.,dot(n,light))*width*cone/(d*d);
}

#include "traveler_receiver.inc"

// A common dimmer drives the four light pipes. Integrate a rectangular
// current pulse over the exposure at this physical sensor row. At 30 Hz
// the carrier aliases near 10 Hz. A continuous observer sees the mean.
float indicatorPower(){
    const float duty=.331,carrier=470.,offset=.04129;
    const float frequency=carrier-offset;
    if(lens.offset.w<0.)return duty;
    vec2 t=2.*scan*vec2(lens.right.w,lens.up.w);
    float shutter=lens.offset.z;
    float delay=dot(sensorPosition(t),rotor.yz)*shutter/max(.0001,rotor.w);
    // Drop whole turns before adding the small oscillator offset.
    float turns=carrier*fract(observer.w)-offset*observer.w+frequency*delay+.1882;
    float span=max(.0001,frequency*shutter);
    vec2 phase=fract(turns)+.5*duty+vec2(-.5,.5)*span;
    vec2 charge=floor(phase)*duty+min(fract(phase),vec2(duty));
    return clamp((charge.y-charge.x)/span,0.,1.);
}

// Back-printed legends under the clear face. Average the ink coverage
// when the two-millimetre symbols no longer resolve into strokes.
float indicatorLegend(vec2 p,float lamp,float fw){
    p.y-=5.3;
    float width=lamp==1.?1.9:(lamp==2.?2.4:3.7);
    float box=max(abs(p.y)-1.2,abs(p.x)-width);
    float band=1.-smoothstep(-fw,fw,box);
    if(band<=0.)return 0.;
    float d;
    if(lamp==0.){
        d=min(abs(max(abs(p.x)-2.9,abs(p.y)-.8)),length(p-vec2(3.55,0.)));
    }else if(lamp==1.){
        d=abs(length(vec2(abs(p.x)-.68,p.y))-.96);
    }else if(lamp==2.){
        d=min(abs(length(p)-.86),abs(p.y)+max(0.,2.-abs(p.x)));
    }else{
        // Received signal strength.
        float bar=round(clamp(p.x,-3.,3.));
        float h=.65+.11*bar;
        d=max(abs(p.x-bar),abs(p.y+h-1.)-h);
    }
    float stroke=1.-smoothstep(.19-fw,.19+fw,d);
    return band*mix(stroke,.43,smoothstep(.15,.55,fw));
}

// Intersect a beam in case coordinates. A short chord fades across a
// rolled edge. Diffuse window fill stays visible.
const mat3 caseAxes=mat3(radioRight,-radioForward,-radioUp);
float caseShade(vec3 origin,vec3 d,vec3 extent,float roll){
    vec3 inv=mix(vec3(-1.),vec3(1.),greaterThanEqual(d,vec3(0.)))/max(abs(d),vec3(1.e-6));
    vec3 a=-origin*inv,b=(extent-origin)*inv;
    vec3 near=min(a,b),far=max(a,b);
    float start=max(0.,max(near.x,max(near.y,near.z)));
    float end=min(far.x,min(far.y,far.z));
    return smoothstep(.0,1.5*roll,end-start);
}

float receiverOcclusion(vec3 p,vec3 light){
    return caseShade((p-radioCorner)*caseAxes,light*caseAxes,radioSize,radioRadius);
}

// Near-field occlusion of the headlining by the lock and its strike.
// The two broad contact footprints are in cabin space, in metres.
float latchDistance(vec3 p){
    vec3 q=p-vec3(.181,.464,.241);
    vec3 lid=abs(vec3(q.x+.061*q.y+.082*q.z,q.y-.30*q.z,q.z+.30*q.y-.096*q.x));
    vec3 edge=max(lid-vec3(.053,.068,.023),0.);
    vec3 rail=max(abs(p-vec3(.181,.542,.206))-vec3(.060,.007,.018),0.);
    return min(length(edge),length(rail));
}
float latchShade(vec3 p){
    return .54+.46*smoothstep(0.,.042,latchDistance(p));
}

vec3 finishPart(vec3 n,vec3 v,vec3 light){
    if(part==CanopyPost||part==RoofPad){
        TrimGrain trim=moldedTrimGrain(local,n);
        if(part==RoofPad)return vec3(.155,.156,.136)*(.94+.08*trim.toneMult)*latchShade(local);
        float high=smoothstep(-.13,.14,local.z);
        vec3 vinyl=mix(vec3(.138,.161,.172),vec3(.202,.226,.228),high);
        return vinyl*trim.toneMult;
    }
    if(part==RolledEdge){
        vec3 r=reflect(-v,n);
        float direct=max(0.,dot(n,light));
        float window=smoothstep(-.30,.55,r.y);
        float sky=smoothstep(-.20,.31,r.z);
        float fres=pow(max(0.,1.-abs(dot(n,v))),3.);
        vec3 radiance=vec3(.91,.97,1.04)*(.07+.57*window+.39*sky+.53*fres);
        float beam=direct+1.23*metalSun(n,r,light,.056);
        radiance+=vec3(1.3,1.22,1.18)*beam*(1.-blade(local,light,scan,.0093));
        return radiance*tex.x;
    }
    if(part==WingSkin||part==WingTipLight)return wingFinish(n,v,light);
    if(part>=Powder)return deckFinish(n,v,light);
    float facing=abs(dot(v,n));
    float fres=pow(1.-clamp(facing,0.,1.),4.);
    float high=smoothstep(-.13,.14,local.z);
    // Primary sky/window bounce light coming from forward-left through the windscreen.
    vec3 skyBounce=normalize(vec3(-.38,.78,.48));
    vec3 cowlBounce=normalize(vec3(-.15,.62,-.77));

    if(part>=TopCover){
        vec3 r=reflect(-v,n);
        float sky=smoothstep(-.1,.94,dot(r,cowlBounce));
        float side=smoothstep(.03,.97,dot(r,normalize(vec3(-.88,.18,-.44))));
        float window=max(0.,dot(n,normalize(vec3(-.78,.11,-.62))));
        // The underside is sheltered from the sun, but sees the lit
        // dashboard and cowling through the gap below the guide.
        float bounce=max(0.,dot(airframe()[2],light));
        if(part==TopCover){
            TrimGrain tg=moldedTrimGrain(local,n);
            float ink=latchInk(tex);
            vec3 marking=mix(vec3(.001,.002,.004),vec3(.071,.077,.089),max(0.,ink));
            // Self-shadow towards the catch. The port edge of the
            // moulding sees daylight through the side window.
            float end=1.-smoothstep(17.,62.,tex.y+.37*tex.x);
            float rim=1.-smoothstep(-58.,-16.,tex.x);
            float screw=smoothstep(2.6,6.2,length(tex-vec2(-35.,1.)));
            vec3 paint=vec3(.167,.154,.117)*(.34+.66*end)*tg.toneMult;
            paint*=(.73+.40*window+.32*rim)*(.53+.47*screw);
            paint*=1.-.44*smoothstep(23.,49.,fill.x);
            return mix(paint,marking,smoothstep(-1.,0.,ink))*(.22+2.10*bounce)
                   +.007*sky+.027*side*(.21+fres);
        }
        if(part==Indicator)return vec3(.014,.002,.005)*(.50+.95*bounce+.36*window)+.002*sky;
        if(part==Lever)return vec3(.001,.003,.005)+.004*sky+.003*side+.005*fres;
        AnodizedWeather an=anodizedFinish(local*2.,n);
        // The channel shades the inboard part of the strike.
        float shade=smoothstep(.14,.17,local.x)*smoothstep(.529,.538,local.y);
        vec3 metal=vec3(.79,.94,1.05)*fill.x*an.toneMult;
        if(part==Backing)metal*=1.-.44*shade;
        float diffuse=.11+2.95*bounce;
        float gloss=pow(sky,5.)+.72*pow(side,4.);
        return metal*diffuse*(.71+.28*sky+.14*window)
               +vec3(.17,.18,.19)*gloss*(.063+fres);
    }
    if(part==CompassCase){
        AnodizedWeather an=anodizedFinish(local,n);
        vec3 np=normalize(n+an.normalPerturb*1.6);
        float rough=clamp(.26+an.roughDelta,.15,.44);
        // Satin-gloss dark anodized bezel with curved sky/cabin reflection gradient.
        float leftChamfer=1.-smoothstep(0.,.068,tex.x);
        float rightChamfer=1.-smoothstep(0.,.055,1.-tex.x);
        float topMount=1.-smoothstep(0.,.14,tex.y);
        float lowerBevel=smoothstep(.74,1.,tex.y);
        float skySheen=cabinGGX(np,v,skyBounce,rough)*.026;
        float topGrad=(1.-.45*smoothstep(.08,.85,tex.y))*(.70+.30*tex.x);
        vec3 body=vec3(.0049,.0085,.0129)*an.toneMult*(.72+.50*topGrad);
        // Subtle satin sky wrap on the upper/side housing & bright left chamfered edge.
        body+=vec3(.013,.021,.028)*(fres*.60+skySheen)*an.cornerWrap;
        body+=vec3(.013,.016,.018)*pow(leftChamfer,2.)*(.72+.28*an.cornerWrap);
        body+=vec3(.017,.023,.029)*pow(rightChamfer,1.8);
        body+=vec3(.022,.028,.032)*topMount*(.5+.5*an.cornerWrap);
        body+=vec3(.014,.019,.024)*lowerBevel*(1.-tex.x*.35);
        return body;
    }
    if(part==CompassBase || part==CompassShade){
        AnodizedWeather an=anodizedFinish(local,n);
        vec3 np=normalize(n+an.normalPerturb*1.4);
        float bounce=cabinGGX(np,v,cowlBounce,.28)*.065;
        // Curved underside catches bright metallic bounce from sunlit cowling & sky.
        float offset=(tex.y-.54)/.26;
        float chinWrap=exp(-offset*offset)*(part==CompassBase?1.:.45);
        float frontLip=1.-smoothstep(0.,.18,tex.y);
        vec3 baseCol=vec3(.009,.015,.023)*(.58+1.55*tex.y)*an.toneMult;
        baseCol+=vec3(.145,.175,.192)*chinWrap*(.58+.42*fres)*an.cornerWrap;
        baseCol+=vec3(.048,.060,.072)*(frontLip*.65+bounce);
        return baseCol;
    }
    if(part==CompassSide){
        AnodizedWeather an=anodizedFinish(local,n);
        vec3 np=normalize(n+an.normalPerturb*1.8);
        // Satin brushed light-anodized housing wall catching sky light + soft seam crease.
        float seamLine=1.-smoothstep(.010,.038,abs(tex.x-.915));
        float frontChamfer=1.-smoothstep(0.,.065,tex.x);
        float bottomLip=smoothstep(.935,1.,tex.y);
        float topShade=smoothstep(0.,.12,tex.y);
        float verticalGrad=mix(1.01,.896,tex.y)*mix(1.015,.885,tex.x);
        vec3 sideCol=mix(vec3(.487,.554,.508),vec3(.16,.18,.18),seamLine*.86)
                    *verticalGrad*(.68+.32*an.toneMult);
        // Soft sunlit anodized sheen & front chamfer edge catchlight.
        float sheen=cabinGGX(np,v,skyBounce,.34)*.055;
        sideCol+=vec3(.052,.073,.065)*(sheen+frontChamfer*.16*an.cornerWrap);
        sideCol*=mix(1.,.54,bottomLip)*(.94+.06*topShade);
        return sideCol;
    }
    if(part==CompassFace){
        float r=length(tex);
        // Curved dome glass cover optical normal (subtly convex toward pilot).
        vec3 T,B;
        weatherBasis(n,T,B);
        vec3 domeN=normalize(n+T*(tex.x*.34)+B*(tex.y*.34));
        float through=paneTransmission(abs(dot(v,domeN)));
        // Subtle aged plexiglass micro-haze & fine cover dust.
        Abrasion cover=abrasion(paneMarks,tex*.033,.033*length(fwidth(tex)),
                                  vec2(dot(v+light,T),dot(v+light,B)));
        float rimFilm=smoothstep(.95,1.,r);
        // Dial sits recessed inside housing -> soft vignette shadow on upper-right & outer rim.
        float bezelAO=1.-smoothstep(.87,1.01,r)*.42;
        float shadeDir=clamp(.78-.20*tex.x-.14*tex.y,.42,1.08);
        float dialInk=card(tex);
        float inkAge=.88+.12*weatherNoise2(tex*18.);
        vec3 cardBase=vec3(.0065,.0098,.0145)*shadeDir*bezelAO;
        vec3 cardPaint=vec3(.044,.055,.056)*dialInk*inkAge*shadeDir*bezelAO;
        // The domed cover sees the roof and the side windows behind the
        // pilot. Their reflections follow the eye across the turning card.
        vec3 reflected=reflect(-v,domeN);
        float roof=smoothstep(.12,.59,reflected.z);
        float windows=smoothstep(.24,.83,abs(reflected.x))*(1.-roof);
        vec3 cabin=vec3(.119,.181,.216)+roof*vec3(.063,.090,.105)
                  +windows*vec3(.215,.284,.330);
        vec3 haze=vec3(.013,.016,.019)*(cover.dust+.18*rimFilm)
                 +cover.glint*vec3(.16,.19,.22);
        return mix(cabin,cardBase+cardPaint,through)+haze;
    }
    // One finite beam and one instantaneous rotor phase serve the
    // exposed upper cabin, the portable receiver and the engine cover.
    bool exposed=part==ReceiverSide||part==ReceiverTop||part==ReceiverFace||part==Aerial
                ||part==ReceiverPad||part==Cowling||part==Felt;
    float direct=exposed?1.-blade(local,light,scan,.0093):1.;
    if(part==ReceiverSide||part==ReceiverTop){
        // The tall, thin aerial shades the lid. The plug overhangs its
        // inset side plate. Both attachments block the direct beam.
        vec3 p=(local-radioCorner)*caseAxes;
        vec3 d=light*caseAxes;
        if(part==ReceiverTop){
            p-=paddlePivot;
            p.x-=paddleSlope*p.z;
            d.x-=paddleSlope*d.z;
            vec3 centre=vec3(0.,0.,-paddleHalf.z);
            direct*=1.-caseShade(p-centre+paddleHalf,d,2.*paddleHalf,.0027);
        }else{
            direct*=1.-caseShade(p-plugCentre+plugHalf,d,2.*plugHalf,.0018);
        }
        AnodizedWeather an=anodizedFinish(local,n);
        vec3 np=normalize(n+an.normalPerturb);
        vec3 r=reflect(-v,np);
        float sky=smoothstep(-.25,.78,r.z);
        float nl=max(0.,dot(np,light));
        // The upper return sees a large sky aperture. The recessed
        // socket and the narrow wall see more of the directional light.
        float roof=smoothstep(-.07,.6,dot(np,radioUp));
        float diffuse=.105+.18*sky+.093*roof;
        float beam=(.94-.14*roof)*nl+1.3*metalSun(np,r,light,.107);
        vec3 shell=vec3(.69,.85,1.08)*(diffuse+direct*beam)*an.toneMult;
        if(part==ReceiverTop){
            // Clearance in the lid for the folded aerial. The exposed
            // edge catches the beam, the opposite wall sees the sky.
            vec2 hinge=1000.*p.xy;
            float bed=length(vec2(hinge.x,hinge.y-clamp(hinge.y,3.,48.)))-9.8;
            float aa=max(.12,.45*length(fwidth(hinge)));
            float lid=smoothstep(-.002,-.001,p.z);
            float groove=lid*(1.-smoothstep(.0,.48+aa,abs(bed)));
            float recess=lid*(1.-smoothstep(-aa,aa,bed));
            float glaze=.55*direct*smoothstep(-1.,1.,hinge.x);
            return shell*(1.-.085*recess+(.44*glaze-.28)*groove);
        }
        float side=max(0.,dot(np,-radioRight));
        float aperture=direct*smoothstep(0.,.16,dot(-radioRight,light));
        shell+=vec3(.078,.096,.135)*side*side*mix(.32+.68*aperture,1.,roof);
        shell*=1.-.79*smoothstep(.34,.9,tex.x);
        // Rolled edges of the two openings in the aluminium side plate.
        vec2 uv=tex.yx*(1000.*radioSize.yz);
        vec2 port=uv-vec2(43.,18.7);
        vec2 box=abs(port)-vec2(23.,1.);
        float opening=length(max(box,0.))+min(0.,max(box.x,box.y))-3.65;
        float lip=1.-smoothstep(.0,1.35,abs(opening));
        shell=mix(shell,vec3(.194,.223,.275)*(.43+aperture*.78),1.-smoothstep(-.6,.6,opening));
        shell*=1.-.62*lip;
        shell+=vec3(.24,.28,.37)*lip*(.28+direct*1.32)*smoothstep(2.,4.,port.y);
        vec2 vent=abs(uv-vec2(61.,27.))-vec2(3.2,.48);
        float slot=length(max(vent,0.));
        float edge=1.-smoothstep(.20,1.,abs(slot-1.6));
        shell=mix(shell,vec3(.007,.011,.014),1.-smoothstep(.25,1.15,slot));
        shell+=vec3(.21,.26,.34)*direct*edge;
        // Parting line and openings in the rolled lower return.
        float aa=max(.1,.45*length(fwidth(uv)));
        float joint=1.-smoothstep(0.,.39+aa,abs(uv.y-18.7));
        float repeat=clamp(round((uv.x-18.)/3.6),0.,14.);
        vec2 cut=abs(uv-vec2(18.+3.6*repeat,32.7));
        float grille=length(vec2(cut.x,max(0.,cut.y-1.)))-.86;
        shell*=1.-.27*joint*smoothstep(.0,1.3,opening);
        shell*=.39+.61*smoothstep(-aa,aa,grille);
        return shell;
    }
    if(part==ReceiverPad){
        direct*=1.-receiverOcclusion(local,light);
        vec3 r=reflect(-v,n);
        float sky=smoothstep(.1,.78,r.z);
        float gloss=metalSun(n,r,light,.12);
        float gap=dot(radioCorner-local,radioUp)-radioSize.z;
        float aperture=1.-.88*smoothstep(-.006,0.,gap);
        return vec3(.002,.004,.009)+aperture*vec3(.021,.031,.047)*sky
             +vec3(.73,.88,1.)*direct*(.014*max(0.,dot(n,light))+.48*gloss);
    }
    if(part==ReceiverFace){
        AnodizedWeather an=anodizedFinish(local,n);
        vec3 np=normalize(n+an.normalPerturb);
        vec3 r=reflect(-v,np);
        float sky=smoothstep(-.4,.7,r.z);
        vec2 mm=(tex.yx-vec2(0.,.5))*(1000.*radioSize.xz);
        float lightwell=1.-smoothstep(5.,11.,mm.y);
        vec3 smoked=vec3(.0019,.0054,.0124)*(.16+.84*lightwell)*an.toneMult;
        smoked+=vec3(.013,.019,.036)*(.25*fres+.23*sky*lightwell);
        smoked+=vec3(.5,.53,.58)*direct*metalSun(np,r,light,.018);

        // The labels and recessed lenses share a physical pitch. Integrate
        // the edges across the projected footprint of the clear cover.
        float pitch=13.95;
        float lamp=clamp(round((mm.x-22.6)/pitch),0.,3.);
        vec2 p=mm-vec2(22.6+lamp*pitch,0.);
        float radius=length(p);
        float fw=max(.1,.45*length(fwidth(mm)));
        vec2 window=abs(mm-vec2(500.*radioSize.x,0.))-vec2(47.,1.4);
        float seal=length(max(window,0.))-7.9;
        float rim=1.-smoothstep(.0,.6+fw,abs(seal));
        smoked+=vec3(.002,.003,.004)*rim*smoothstep(.0,7.,mm.y);
        smoked*=1.-.22*rim;
        float lensMask=1.-smoothstep(1.34-fw,1.34+fw,radius);
        smoked+=vec3(.053,.081,.090)*indicatorLegend(p,lamp,fw);
        vec3 colour=lamp==1.?vec3(.003,.005,.14):vec3(.87,1.53,1.44);
        // A shallow convex light pipe with a reflective retaining ring.
        float ring=1.-smoothstep(.0,.32+fw,abs(radius-1.53));
        float dome=sqrt(max(0.,1.-.49*radius*radius));
        vec3 pane=normalize(np+.39*(p.x*radioRight-p.y*radioUp));
        float catchlight=smoothstep(.08,.72,reflect(-v,pane).z);
        smoked*=1.-.35*ring;
        return smoked+lensMask*(.001+.005*catchlight+colour*indicatorPower()*(.61+.56*dome));
    }
    if(part==Aerial){
        TrimGrain tg=moldedTrimGrain(local*1.6,n);
        vec3 np=normalize(n+tg.normalPerturb*.65);
        // The thin moulded return is lit through the side window.
        vec3 r=reflect(-v,np);
        float sky=smoothstep(-.30,.65,r.z);
        float rim=fres*max(0.,1.-facing);
        float gloss=metalSun(np,r,light,.038);
        float edge=smoothstep(.45,.98,abs(dot(np,radioRight)));
        vec3 rubber=vec3(.031,.050,.091)*tg.toneMult;
        rubber+=vec3(.34,.42,.6)*(rim+.27*edge)*(.26+.53*sky);
        float lit=.11*max(0.,dot(np,light))+(1.4+3.*rim)*gloss;
        rubber+=vec3(.92,.97,.99)*direct*lit;
        return rubber;
    }
    if(part==Cowling){
        EnamelWeather ew=agedEnamel(local,n,.45,false);
        vec3 np=normalize(n+ew.normalPerturb*.65);
        vec3 r=reflect(-v,np);
        vec3 world=cabinAxes()*r;
        // Scattering in the pigmented layer. Regularise the reciprocal
        // sum of the two cosines for unresolved slopes near tangency.
        float nl=max(0.,dot(np,light));
        float scatter=nl/(nl+facing+.17);
        float sky=.90+.10*max(0.,np.z);
        vec3 pigment=vec3(.170,.308,.461)*sky+vec3(.373,.655,.597)*scatter*direct;
        // The rough clear coat sees both sides of the horizon. Diffuse
        // sky and ambient reflection survive the moving blade shadow.
        vec3 field=vec3(.205,.233,.21);
        vec3 dome=skyLight(world);
        vec3 reflected=mix(field,dome,smoothstep(-.18,.18,world.z));
        vec3 coat=vec3(.172,.212,.227)+.096*reflected;
        // The narrow lobe sees the dark back of the blade against
        // the sky. Limit the loss to the available coat reflection.
        // The mirror ray and the solar shadow share a shutter sample.
        float opening=smoothstep(-.04,.085,world.z);
        if(opening>0.){
            vec3 back=vec3(.023,.037,.0567);
            vec3 narrow=min(coat-back,.34*max(vec3(0.),dome-back));
            coat-=narrow*opening*blade(local,r,scan,.054);
        }
        float width=clamp(.035+ew.roughDelta,.016,.095);
        vec3 glint=vec3(1.,.98,.96)*metalSun(np,r,light,width)*direct;
        return pigment*ew.albedoMult+fres*coat+.16*glint;
    }
    if(part==CowlGasket){
        TrimGrain tg=moldedTrimGrain(local*1.3,n);
        if(fill.x>.5){
            // Compressed seal in the gap between the trim and the pile.
            float opening=.70+.30*max(0.,n.z);
            return vec3(.005,.007,.012)*tg.toneMult*opening;
        }
        vec3 np=normalize(n+tg.normalPerturb*.65);
        vec3 r=reflect(-v,np);
        float sky=smoothstep(.20,.92,np.z);
        vec3 ambient=vec3(.002,.003,.006)+sky*(vec3(.575,.65,.71)+.40*skyLight(cabinAxes()*r));
        float sun=1.-blade(local,light,scan,.0093);
        float beam=.45*max(0.,dot(np,light))+1.2*metalSun(n,r,light,.118);
        return (ambient+vec3(.91,.97,.99)*sun*beam)*tg.toneMult;
    }
    if(part==Felt){
        CarpetRelief cf=mattedCarpetFelt(local,tex,n,v);
        vec3 np=normalize(n+cf.normalPerturb);
        float nv=clamp(dot(np,v),.001,1.);
        float nl=max(0.,dot(np,light));
        float absorption=.58+.42*cf.crevice;
        // The same scan continues inside the windshield. Only near
        // the tip of the swept disc can the blade reach this surface.
        direct*=1.-receiverOcclusion(local,light);
        float scattering=3.14159265*nl*fibreLobe(np,v,light,nv,nl);
        // Exposure to the sky opening falls along the instrument coaming.
        float aperture=.947-.068*smoothstep(.35,1.,tex.y);
        vec3 sky=vec3(.86,.95,1.04)*(.68+.32*max(0.,dot(np,skyBounce)));
        // Approximate the relative area projected by the raised tufts.
        // Unresolved fibre slopes keep it finite near grazing incidence.
        float base=max(0.,dot(n,light));
        float incidence=nl*inversesqrt(base*base+.018);
        float groundLight=(.174+.066*cf.crevice+.020*cf.sunFade)*(.94*incidence);
        float fill=.027+.094*fibreIntegral(nv);
        float nap=absorption*(.16+.08*cf.height)*scattering;
        float relief=.84+.32*cf.height+.08*cf.fineFibre;
        vec3 col=sky*aperture*(fill+direct*(groundLight+nap)*relief);
        float frontLipBoost=1.+.22*exp(-tex.y*9.5)*cf.height;
        // Loose millimeter curved wool threads & raised lint loops catching grazing sky light.
        col+=vec3(.54,.56,.58)*cf.strayThread*(.025+.44*frontLipBoost*direct);
        col*=.034+.966*cf.hemMask;
        return col;
    }
    if(part==PanelLip){
        TrimGrain tg=moldedTrimGrain(local,n);
        if(fill.x>.5){
            // Bound edge of the mat, seen against the bright shelf.
            return vec3(.003,.005,.009)*tg.toneMult*(1.-.52*tex.y);
        }
        // The rolled brow sees the clear sky through the windshield.
        // Test the sun ray against the height of the raised binding.
        vec3 np=normalize(n+tg.normalPerturb*.65);
        vec3 r=reflect(-v,np);
        float aperture=smoothstep(.57,.98,np.z);
        vec3 sky=skyLight(cabinAxes()*r);
        float nl=max(0.,dot(np,light));
        float gloss=metalSun(n,r,light,.115);
        float visibility=smoothstep(-.002,.002,tex.x*light.z-tex.y*light.y);
        float beam=visibility*(1.-blade(local,light,scan,.0093));
        vec3 col=vec3(.004,.006,.014)+aperture*(vec3(.365,.402,.446)+.326*sky);
        col+=vec3(.98,.97,.99)*beam*(.16*nl+1.6*gloss);
        return col*tg.toneMult;
    }
    if(part==Panel){
        TrimGrain tg=moldedTrimGrain(local*1.2,n);
        vec3 np=normalize(n+tg.normalPerturb);
        vec3 reflected=reflect(-v,np);
        // Dark pebble grain. The sky return is broad across the rolled
        // top, and the face below picks up the side windows.
        float side=smoothstep(.03,.6,abs(reflected.x));
        float top=exp(-tex.y*33.);
        vec3 body=vec3(.0081,.0116,.0152)*(1.+.14*side);
        vec3 roll=vec3(.001,.002,.033);
        vec3 col=mix(body,roll,top)*tg.toneMult;
        return browMark(col,.88+.12*tg.toneMult);
    }
    if(part==Gasket){
        TrimGrain tg=moldedTrimGrain(local*1.4,n);
        vec3 np=normalize(n+tg.normalPerturb*.85);
        float seam=smoothstep(0.,.07,1.-tex.y);
        float ridge=exp2(-abs(tex.y-.31)*34.);
        float sheen=cabinGGX(np,v,skyBounce,.44)*.0003;
        vec3 rubber=vec3(.00127,.00324,.00492)*(.60+.40*seam);
        // The gasket catches a warmer return within the solar aureole.
        float warmth=smoothstep(.835,.943,-dot(v,light));
        vec3 response=vec3(.850,.852,.922)+warmth*vec3(.290,-.041,-.040);
        return (rubber+fill*response)*(1.+.23*ridge)*tg.toneMult+sheen;
    }
    if(part==FrameLiner){
        // Matte thermoformed shell. Diffuse fill from the opposite window
        // and a warmer return from the sunlit deck and cowl.
        float bounce=max(0.,dot(airframe()[2],light));
        vec3 tint=mix(vec3(.138,.165,.181),vec3(.197,.224,.228),high);
        vec3 col=tint*(vec3(.69,.74,.79)+fill.z+vec3(.79,.67,.55)*bounce);
        // Millimetre-scale stipple across the formed sheet.
        vec2 uv=vec2(dot(local,vec3(.82,.57,0.)),dot(local,vec3(.30,-.43,.85)));
        col*=1.+.037*weatherNoise2(uv*785.)*weatherFilter(length(fwidth(uv))*785.);
        // Deeper flange on the upright. A softly rolled return runs up
        // from the recessed joint to a broad land facing the side light.
        float post=1.-smoothstep(-.058,.031,local.z);
        float arch=smoothstep(.055,.132,local.z);
        float recess=1.-smoothstep(-.002,.007+.005*post+.004*arch,tex.y);
        float land=smoothstep(.003+.007*post,.011+.009*post+.010*arch,tex.y)
                  *(1.-smoothstep(.025,.038+.009*post,tex.y));
        float contact=1.-smoothstep(0.,.002,tex.y);
        col*=1.-(.36+.21*post-.27*arch)*recess+(.12-.04*post-.06*arch)*land
               -.15*arch*contact;
        vec3 sideLight=vec3(.014,.019,.024)+vec3(.009,.015,.020)*post;
        col+=sideLight*(1.-smoothstep(0.,.023,fill.y));
        // Solid angles of the lock rail and the wider housing. Account
        // separately for the seam under the pad and the fastener seats.
        float d=latchDistance(local);
        float occlusion=.34/(1.+38000.*d*d)+.22/(1.+420.*d*d);
        float groove=.66+.34*smoothstep(0.,.007,tex.x);
        float seat=1.-.36*exp2(-max(0.,fill.x-.0042)*840.);
        return col*((1.-occlusion)*groove*seat);
    }
    if(part==Reveal){
        TrimGrain tg=moldedTrimGrain(local,n);
        // The window rebate has a dark seal, a thin rolled metal retainer
        // and a much broader moulded land. Both faces see the same edge.
        bool farSide=local.x>0.;
        mat3 body=airframe();
        vec3 p=local-portBend;
        vec2 uv=farSide?(local*body).yz-vec2(.372,.046):vec2(dot(p,portRight),dot(p,portUp));
        Pane sheet=Pane(uv,1.,length(fwidth(local)));
        float incidence=dot(farSide?body[0]:portNormal,light);
        float bend=farSide?edgeScatter(sheet,.025,incidence):rolledEdgeLight(sheet,light);
        float upper=smoothstep(-.018,.001,uv.y);
        float brush=weatherNoise2(sheet.uv*525.)*weatherFilter(sheet.footprint*525.);
        float offset=tex.y+.062*(tg.toneMult-1.)+.017*brush;
        float rounding=smoothstep(.03,.24,offset);
        float shoulder=smoothstep(-.006,.010,uv.y);
        float land=smoothstep(.213,.254,offset-.113*upper-.192*shoulder);
        float grime=1.-.26*smoothstep(.84,1.,offset);
        vec3 rubber=mix(vec3(.042,.057,.063),vec3(.110,.137,.144),rounding);
        // A recessed lip looks into the bright patch on the sheet.
        rubber+=vec3(.068,.073,.076)*(1.-upper)*max(0.,incidence);
        vec3 trim=vec3(.318,.452,.515)*(.97-.13*offset);
        // The small return facing the sun catches its reflection along
        // the tangent. Account for the pixel span across the metal strip.
        float projected=max(.01,fwidth(tex.y));
        vec3 delta=light+v;
        vec3 tangent=dFdx(local)*dFdy(tex.y)-dFdy(local)*dFdx(tex.y);
        tangent*=inversesqrt(max(1.e-24,dot(tangent,tangent)));
        float along=dot(delta-.20*tg.normalPerturb,tangent)+.048*brush;
        float scatter=1./(1.+13.*dot(delta,delta)+128.*along*along);
        float polish=smoothstep(-.33,.28,.8*brush+.35-20.*tg.roughDelta-.7*tg.grime);
        // The small return flares into a wider flange above the bend.
        float rolled=smoothstep(.002,.016,uv.y);
        float approach=smoothstep(-.046,-.018,uv.y);
        // A folded edge presents two facing arcs separated by a shadowed
        // groove. The upper fold exposes a much broader second face.
        float flare=(.014+.23*approach+.24*upper+.27*rolled)*max(0.,incidence)*scatter;
        float radius=.021+.012*upper+.009*rolled;
        float width=sqrt(radius*radius+.16*projected*projected);
        float vSpan=(offset-.053-.067*upper+.044*rolled)/width;
        float bevel=radius/width*exp2(-vSpan*vSpan);
        float fold=.020+.028*upper;
        float broad=sqrt(fold*fold+.16*projected*projected);
        float across=(offset-.117-.109*upper-.119*rolled-.024*brush)/broad;
        float second=fold/broad*exp2(-across*across)*smoothstep(-.016,.005,uv.y);
        float grazing=along+.077+.116*brush;
        float returnLight=1./(1.+38.*grazing*grazing);
        vec3 glint=vec3(1.08,1.,.51)*bevel*flare*(4.4+19.*polish)
                  +vec3(1.06,1.,.61)*second*flare*returnLight*(4.+19.*polish);
        vec3 finish=mix(rubber,trim,land)*grime+vec3(.053,.046,.017)*bend;
        return finish*(1.+1.64*(tg.toneMult-1.))+glint+vec3(.041)*bevel;
    }
    if(part==PadStitch || part==PadPiping){
        // The narrow binding turns down toward the bright coaming.
        // Its tucked edge sees less of the cabin than the rolled bead.
        float bounce=max(0.,dot(airframe()[2],light));
        float band=part==PadStitch?.81+.17*smoothstep(0.,.80,tex.y):.98-.055*tex.y;
        vec3 lightup=vec3(.49,.53,.58)+vec3(1.14,1.05,.94)*bounce;
        float occlusion=1.-.27/(1.+530.*pow(latchDistance(local),2.));
        TrimGrain trim=moldedTrimGrain(local*1.5,n);
        return vec3(.224,.249,.255)*lightup*band*occlusion*(.67+.33*trim.toneMult);
    }
    if(part==Headliner){
        TrimGrain tg=moldedTrimGrain(local*.85,n);
        if(fill.x>0.){
            // Return behind the catch. Its underside sees the sky through
            // the windscreen, the upper edge tucks under the header.
            float aperture=1.-smoothstep(.007,.053,fill.x);
            float rim=1.-smoothstep(.0,.004,fill.x);
            vec3 tint=mix(vec3(.161,.180,.191),vec3(.232,.259,.252),aperture);
            return tint*tg.toneMult*latchShade(local)+.046*rim+.042*fres;
        }
        float seamAO=(.54+.46*smoothstep(.0,.08,tex.y))*(.67+.33*smoothstep(.10,.39,tex.x));
        return vec3(.155,.156,.136)*seamAO*(.94+.08*tg.toneMult)*latchShade(local);
    }
    vec3 h=normalize(v+light);
    if(part==Fastener){
        // Integrate the bright openings with the roughness of each finish.
        // The flats on the nut and the rounded collar reflect them from
        // their own geometric normals, including when the eye moves.
        AnodizedWeather an=anodizedFinish(local*4.,n);
        vec3 metal=normalize(n+an.normalPerturb*(1.+.8*tex.y));
        vec3 r=reflect(-v,metal);
        float width=mix(.72,.16,tex.y);
        float screen=smoothstep(.47-width,.62+width,dot(r,normalize(vec3(.095,.93,.28))));
        float side=smoothstep(.59-width,.78+width,dot(r,normalize(vec3(-.84,.39,-.21))));
        float lights=.48*screen+.52*side+2.6*metalSun(metal,r,light,.048);
        float starboard=smoothstep(.64,.94,dot(r,normalize(vec3(.75,-.34,-.53))));
        lights+=.79*starboard*smoothstep(.59,.79,tex.y);
        vec3 reflected=vec3(.194,.201,.198)+tex.y*vec3(.54,.56,.58)*lights;
        return vec3(.024,.024,.022)+.84*tex.x*an.toneMult*reflected;
    }
    if(part==Polished){
        float r=tex.y;
        float rimAO=1.-smoothstep(.74,.98,r)*.78;
        float dome=sqrt(max(0.,1.-r*r*.75));
        float glint=pow(max(0.,dot(n,normalize(v+vec3(0.,0.,.42)))),6.)*3.6
                   +pow(max(0.,dot(n,h)),36.)*1.2;
        return vec3(.94,1.,1.04)*(.14*dome+glint*.55)*rimAO;
    }
    // Glossy insulation catches the bright edge of the aperture.
    vec3 r=reflect(-v,n);
    float sky=smoothstep(-.36,.71,r.y)*smoothstep(-.76,.04,r.z);
    float highlight=pow(max(0.,dot(r,light)),8.);
    return vec3(.016,.012,.014)+vec3(.061,.070,.084)*sky+
           vec3(.24,.18,.126)*highlight+vec3(.050,.047,.044)*fres;
}

void main(){
    vec3 v=normalize(pilot()-local);
    vec3 n=normalize(normal);
    vec3 l=sunlight.xyz*cabinAxes();
    vec3 color=finishPart(n,v,l);
    // Exterior skin is resolved through the same optical path as the
    // runway. Coverage values in [0,1] belong to the world.
    hdr=(part==Cowling||part==WingSkin||part==WingTipLight)?vec4(color,skinCoverage):vec4(sceneScale*color,-1./gl_FragCoord.w);
}
