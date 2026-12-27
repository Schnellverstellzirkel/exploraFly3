#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "lettering.glsl"
#include "panorama.glsl"
layout(early_fragment_tests) in;
layout(binding=2) uniform sampler2D chart;
layout(binding=4,std140) uniform Navigation {
    vec4 atlas, motion;
    vec4 trail[16];
};
layout(binding=8) uniform sampler2D surround;
layout(location=1) in vec3 relative;
layout(location=2) in vec3 normal;
layout(location=3) in vec4 details;
layout(location=0) out vec4 color;

float segment(vec2 p,vec2 a,vec2 b) {
    vec2 ab=b-a;
    return length(p-a-ab*clamp(dot(p-a,ab)/max(1.e-6,dot(ab,ab)),0.,1.));
}
float ink(float d,float w,float pixel) {
    return clamp(.5+(w-d)/pixel,0.,1.);
}

uint number(float value,int count,bool leadingZeros) {
    if(value<0.)return 0x2d2d2d2du;
    uint n=uint(min(9999.,value)+.5);
    uint code=0u;
    for(int i=0;i<count;++i) {
        uint digit=i>0&&n==0u&&!leadingZeros?32u:48u+n%10u;
        code=(code<<8)|digit;
        n/=10u;
    }
    return code;
}

vec3 strip(vec2 p,vec2 dp,bool top) {
    // Two cells per ribbon. All distances on the LCD are in display pixels.
    bool left=p.x<180.;
    p.x-=left?90.:270.;
    if(top)p.y-=418.;
    uint label=top?(left?0x4b5254u:0x544c41u):(left?0x484d4bu:0x4c4741u); // TRK ALT / KMH AGL
    float value=top?(left?motion.w:craft.instruments.y):(left?motion.z:-1.-craft.engine.w);
    bool track=top&&left;
    int count=track?3:4;
    float guide=word(uvec3(label,0,0),3,p-vec2(-59,31),dp,16.,.86);
    float text=word(uvec3(number(value,count,track),0,0),count,p-vec2(23,31),dp,33.,.94);
    vec3 fill=vec3(.048,.101,.149)+vec3(.088,.13,.16)*ink(90.-abs(p.x),1.,dp.x);
    vec3 c=mix(fill,vec3(.44,.84,.93),guide);
    return mix(c,top?vec3(.99,.97,.86):vec3(1.,.86,.34),text);
}

// A small aeroplane symbol with a high-contrast casing. Heading can
// disagree with ground track in a crosswind or a sideslip.
float plane(vec2 p) {
    p.x=abs(p.x);
    return min(min(segment(p,vec2(0.,-17.),vec2(0.,19.))-3.4,
                   segment(p,vec2(0.,6.),vec2(23.,2.))-3.),
               segment(p,vec2(0.,-12.),vec2(9.,-14.))-2.3);
}

vec3 terrain(vec2 xy,vec2 dp) {
    float pix=max(dp.x,dp.y);
    vec2 p=xy-vec2(180.,188.);
    vec2 forward=motion.xy,right=vec2(forward.y,-forward.x);
    vec2 offset=mat2(right,forward)*p;
    vec2 uv=atlas.xy+offset*atlas.z;
    // Area sampling when several cartographic cells fit in a camera pixel.
    vec2 r=.25*right*max(dp.x*atlas.z-1./512.,0.);
    vec2 u=.25*forward*max(dp.y*atlas.z-1./512.,0.);
    vec4 soil=(textureLod(chart,uv+r+u,0.)+textureLod(chart,uv+r-u,0.)+
               textureLod(chart,uv-r+u,0.)+textureLod(chart,uv-r-u,0.))*.25;
    vec3 c=soil.rgb*(1.-.86*soil.a*(1.-soil.a));
    vec3 dark=vec3(.026,.052,.08);
    // 1 km rings and track extension, on the same metric scale as the map.
    float ring=abs(fract(length(p)*.01+.5)-.5)*100.;
    c=mix(c,dark,.38*ink(ring,.94,pix));
    if(p.y>0.) {
        float dash=abs(fract(p.y/22.)-.5)*22.;
        c=mix(c,dark,ink(max(abs(p.x)-2.,dash-6.),0.,pix));
    }
    float d=100.;
    for(int i=0;i<int(atlas.w);i++)
        d=min(d,segment(p,trail[i].xy,trail[i].zw));
    c=mix(c,vec3(.95,.90,.86),ink(d,4.,pix));
    c=mix(c,vec3(.67,.03,.43),ink(d,2.4,pix));
    vec2 nose=vec2(dot(craft.forward.xy,right),dot(craft.forward.xy,forward));
    nose=dot(nose,nose)>.001?normalize(nose):vec2(0.,1.);
    float edge=plane(vec2(dot(p,vec2(nose.y,-nose.x)),dot(p,nose)));
    c=mix(c,vec3(1.),ink(edge,3.8,pix));
    c=mix(c,dark,ink(edge,0.,pix));

    vec2 q=xy-vec2(37.,380.);
    c=mix(c,dark,ink(length(q),28.,pix));
    vec2 north=vec2(right.y,forward.y);
    float a=dot(q,north),b=abs(dot(q,vec2(north.y,-north.x)));
    float point=max(b+.34*a-7.5,-a-9.-b*.61);
    c=mix(c,vec3(1.,.96,.81),ink(point,0.,pix));
    c=mix(c,vec3(.97,.28,.13),ink(max(point,a*-1.),0.,pix));

    // Vertical speed relative to level flight. The highlighted midpoint
    // remains legible even when the bar reaches the +/- 10 m/s end stops.
    vec2 bar=xy-vec2(342.,240.);
    float h=clamp(craft.instruments.w,-10.,10.)*13.;
    c=mix(c,dark,.86*ink(max(abs(bar.x)-10.,abs(bar.y)-135.),0.,pix));
    float stem=max(abs(bar.x)-6.,abs(bar.y-.5*h)-.5*abs(h));
    c=mix(c,h>=0.?vec3(.24,1.,.54):vec3(1.,.34,.16),ink(stem,0.,pix));
    c=mix(c,vec3(1.),ink(max(abs(bar.x)-13.,abs(bar.y)-1.75),0.,pix));

    vec2 rule=xy-vec2(66.,92.);
    float tick=min(abs(abs(rule.x)-50.),abs(rule.x));
    float line=min(max(abs(rule.x)-50.,abs(rule.y)-1.6),max(tick-1.6,abs(rule.y-3.)-5.));
    c=mix(c,vec3(1.),ink(line,2.,pix));
    c=mix(c,dark,ink(line,0.,pix));
    c=mix(c,dark,.86*ink(max(abs(rule.x-91.)-31.,abs(rule.y)-13.),0.,pix));
    return mix(c,vec3(1.),word(uvec3(0x4d4b31u,0,0),3,rule-vec2(91.,0.),dp,18.,.91));
}

void main() {
    vec2 p=details.xy*vec2(360.,480.);
    vec2 dp=max(fwidth(p),vec2(.65));
    vec3 lcd=p.y<62.||p.y>418.?strip(p,dp,p.y>418.):terrain(p,dp);
    vec3 n=normalize(normal),v=normalize(-relative);
    float view=clamp(dot(v,n),0.,1.);
    float cover=.018+.26*pow(1.-view,5.);
    vec3 ray=reflect(-v,n);
    float opening=smoothstep(.04,.44,dot(ray,craft.up.xyz));
    vec3 sheen=mix(ambient.rgb*.13,exteriorRadiance(surround,ray,.22),opening);
    // Backlight is in the same scene-linear units as the panel lamps.
    // Tone mapping, glasses exposure, focus and shutter apply afterwards.
    // A transflective instrument combines its dimmable backlight with
    // daylight returned through the colour filters.
    float illuminance=dot(ambient.rgb*3.14159+direct.rgb*max(sun.z,0.),vec3(.21,.72,.07));
    float white=clamp(.19*illuminance,.00017,.023)+.035*illuminance*details.z;
    vec3 light=(.003+lcd*mix(lcd,vec3(1.),.21))*(white*(.42+.58*view));
    color=vec4(mix(light,sheen,cover),-1./gl_FragCoord.w);
}
