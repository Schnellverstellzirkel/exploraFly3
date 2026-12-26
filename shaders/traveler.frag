#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "traveler.inc"
#include "blade.glsl"
layout(location=0) in vec3 local;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 tex;
layout(location=3) flat in int part;
layout(location=4) noperspective in vec2 scan;
layout(location=0) out vec4 hdr;

float fibre(vec2 xy){
    vec3 hash=fract(xy.xyx*vec3(.1031,.1030,.0973));
    hash+=dot(hash,hash.yzx+33.33);
    return fract((hash.x+hash.y)*hash.z);
}

// Small engraved numerals. Each digit is 3x5 with column zero at left.
float stencil(int digit,vec2 coordinate){
    const int glyphs[10]=int[10](31599,29850,29671,31207,18925,31183,31695,18727,31727,31215);
    ivec2 ix=ivec2(floor(coordinate+vec2(1.5,2.5)));
    if(ix.x<0||ix.x>=3||ix.y<0||ix.y>=5)return 0.;
    return float((glyphs[digit]>>(ix.y*3+ix.x))&1);
}

float card(vec2 p){
    const float stepAngle=3.14159265/6.;
    vec3 shaft=cabinAxes()*vec3(-.09731,.99525,.00316);
    float heading=2.256+atan(shaft.x,shaft.y);
    float angle=atan(p.x,p.y)+heading;
    float r=length(p);
    float number=round(angle/stepAngle);
    float dx=angle-number*stepAngle;
    float fine=dx-(stepAngle/6.)*round(dx/(stepAngle/6.));
    float ticks=(1.-smoothstep(.006,.023,abs(fine)))*
                smoothstep(abs(dx)<.024?.74:.82,.85,r)*(1.-smoothstep(.925,.963,r));
    vec2 uv=vec2(r*sin(dx),.666-r*cos(dx))*31.;
    int textValue=3*int(mod(number,12.));
    float ink=textValue>9?max(stencil(textValue/10,uv+vec2(2.,0.)),
                             stencil(textValue%10,uv-vec2(2.,0.))):stencil(textValue,uv);
    float body=(1.-smoothstep(.01,.031,abs(abs(p.x)-.048)))*(1.-smoothstep(.33,.51,abs(p.y-.127)));
    float wing=(1.-smoothstep(.013,.035,abs(p.y-.14+abs(p.x)*.59)))*(1.-smoothstep(.38,.47,abs(p.x)));
    float tail=(1.-smoothstep(.01,.029,abs(p.y+.29+abs(p.x)*.39)))*(1.-smoothstep(.134,.185,abs(p.x)));
    return max(ink,max(ticks,.32*max(wing,max(body,tail))));
}

vec3 finishPart(vec3 n,vec3 v,vec3 light){
    float facing=abs(dot(v,n));
    float high=smoothstep(-.13,.14,local.z);
    if(part==CompassCase){
        float rim=1.-smoothstep(0.,.042,min(tex.x,1.-tex.x));
        return vec3(.0012,.0038,.0068)+vec3(.028,.039,.037)*rim;
    }
    if(part==CompassBase || part==CompassShade){
        return vec3(.006,.011,.021)*(.62+1.91*tex.y);
    }
    if(part==CompassSide){
        float c=1.-smoothstep(.02,.07,abs(tex.x-.91));
        return mix(vec3(.48,.57,.51),vec3(.19,.27,.25),c);
    }
    if(part==CompassFace){
        float flare=.83+.17*tex.x;
        return vec3(.006,.010,.015)*flare+vec3(.052,.073,.082)*card(tex);
    }
    if(part==ReceiverSide){
        float button=max(abs(tex.x-.374)*7.,abs(tex.y-.42)*2.8);
        float bevel=1.-smoothstep(.07,.22,abs(button-1.));
        vec3 shell=mix(vec3(1.,1.02,1.22),vec3(.011,.015,.025),smoothstep(.14,.68,tex.x));
        return shell*(1.-bevel*.71);
    }
    if(part==ReceiverTop)return vec3(1.06,1.21,.99);
    if(part==ReceiverFace){
        float indicator=length(vec2(tex.x-.48,(abs(tex.y-.192)-.063)*1.69));
        return vec3(.0004,.0012,.0034)*(1.-smoothstep(.42,.64,tex.x))
                             +vec3(.041,.045,.036)*(1.-smoothstep(.01,.043,indicator));
    }
    if(part==Aerial){
        float rim=1.-smoothstep(.08,.4,facing);
        return vec3(.008,.015,.03)+vec3(.17,.18,.27)*rim;
    }
    if(part==Cowling){
        float occlusion=blade(local,light,scan);
        float sky=.90+.10*max(0.,n.z);
        vec3 ambient=vec3(.146,.219,.307)*sky;
        float direct=1.-occlusion*.9;
        vec3 enamel=vec3(.38,.655,.661)*direct;
        float edge=1.-smoothstep(.0,.045,tex.y);
        return (ambient+enamel)*(.935+.146*tex.x)+vec3(.25)*edge*direct;
    }
    if(part==CowlGasket){
        return mix(vec3(1.38,1.69,2.),vec3(.006,.009,.021),smoothstep(.0,.27,tex.y));
    }
    if(part==Felt){
        // Resolve fibres by their physical spacing on the cover.
        vec2 st=local.xy*1024.;
        vec2 dx=dFdx(st),dy=dFdy(st);
        float frequency=max(dot(dx,dx),dot(dy,dy));
        float fuzz=(fibre(floor(st))-.5)*inversesqrt(1.+frequency*.35);
        float knots=fibre(floor(st*.26))-.5;
        float hem=smoothstep(.0,.08,min(tex.y,1.-tex.y)+.04*fuzz);
        return vec3(.226,.255,.279)*(.958+fuzz*.58+knots*.12)*(.049+.951*hem);
    }
    if(part==PanelLip){
        return mix(vec3(.514,.604,.712),vec3(.097,.104,.299),smoothstep(.48,.97,tex.y));
    }
    if(part==Panel)return vec3(.002,.003,.006);
    if(part==Gasket){
        float bevel=1.-tex.y;
        float ridge=exp2(-abs(tex.y-.31)*37.);
        vec3 lip=mix(vec3(.00038,.00074,.00092),vec3(.008,.015,.025),high);
        return lip*(.65+.74*bevel+.45*ridge)+high*vec3(.021,.048,.104)*pow(bevel,6.);
    }
    if(part==FrameLiner){
        vec3 vinyl=mix(vec3(.141,.167,.18),vec3(.205,.233,.236),high);
        float edge=smoothstep(0.,.042,tex.y);
        float returnLip=smoothstep(.04,.10,tex.y)*(1.-smoothstep(.10,.18,tex.y));
        return vinyl*(.72+.28*edge+.069*returnLip+.037*(1.-facing));
    }
    if(part==Reveal){
        return mix(vec3(.046,.075,.103),vec3(.254,.397,.462),
                   smoothstep(.08,.38,tex.y))*(1.-.33*tex.y);
    }
    if(part==PadStitch || part==PadPiping){
        float band=part==PadStitch?.81+.19*smoothstep(0.,.76,tex.y):1.-.10*tex.y;
        return vec3(.228,.255,.261)*band;
    }
    if(part==Headliner){
        return vec3(.158,.159,.138)*((.56+.44*smoothstep(.0,.07,tex.y))*(.67+.33*smoothstep(.10,.39,tex.x)));
    }
    vec3 h=normalize(v+light);
    if(part==Fastener||part==Polished){
        float r=tex.y;
        vec2 uv=r*vec2(cos(6.283185*tex.x),sin(6.283185*tex.x));
        float hole=1.-smoothstep(.04,.12,min(abs(uv.x),abs(uv.y)));
        float slot=hole*(1.-smoothstep(.21,.41,r));
        float surface=.025+.085*smoothstep(.79,.98,r)+.055*(1.-smoothstep(.42,.64,r));
        surface+=.38*max(0.,-uv.y)*exp2(-abs(r-.76)*22.);
        float spec=pow(max(0.,dot(n,h)),32.);
        if(part==Polished)spec+=3.8*pow(max(0.,dot(n,normalize(v+vec3(0.,0.,.42)))),6.);
        return vec3(.94,1.,1.02)*(surface+spec*.6)*(1.-slot*.75);
    }
    return vec3(.012,.022,.038)+vec3(.087)*pow(max(0.,dot(n,h)),13.);
}

void main(){
    vec3 v=normalize(pilot()-local);
    vec3 n=normalize(normal);
    vec3 l=sunlight.xyz*cabinAxes();
    hdr=vec4(sceneScale*finishPart(n,v,l),-1./gl_FragCoord.w);
}
