#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "lettering.glsl"
#include "panorama.glsl"
#include "air.glsl"
#include "sky.glsl"
#include "shadow.glsl"
#include "caster.glsl"
#include "aircraftlight_sun.glsl"
#include "aircraftlight.glsl"
#include "cabin_optics.glsl"
layout(early_fragment_tests) in;
layout(binding=2) uniform sampler2D chart;
layout(binding=4,std140) uniform Navigation {
    vec4 atlas, motion;
    vec4 trail[16];
};
layout(binding=3) uniform sampler2D occlusion;
layout(binding=8) uniform sampler2D surround;
layout(location=0) in vec3 localPos;
layout(location=1) in vec3 relative;
layout(location=2) in vec3 normal;
layout(location=3) in vec4 details;
layout(location=5) in float skyShift;
layout(location=6) in vec4 exteriorFlux;
layout(location=7) flat in float terrainGate;
layout(location=8) in float skyOpening;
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

float chartNoise(vec2 p) {
    vec2 i=floor(p),f=fract(p),u=f*f*(3.-2.*f);
    vec2 i1=i+1.;
    vec4 qx=fract(vec2(i.x,i1.x)*.1031).xyxy;
    vec4 qy=fract(vec2(i.y,i1.y)*.1030).xxyy;
    vec4 qz=fract(vec2(i.x,i1.x)*.0973).xyxy;
    vec4 d4=qx*(qy+33.33)+qy*(qz+33.33)+qz*(qx+33.33);
    vec4 h=fract(((qx+d4)+(qy+d4))*(qz+d4));
    return mix(mix(h.x,h.y,u.x),mix(h.z,h.w,u.x),u.y);
}

// Use the panel's irradiance, terrain horizon and moving aircraft shadow.
// A distant exterior camera can omit the small cockpit shadow map.
float chartSun(vec3 n){
    if(exteriorFlux.w<=0.)return 0.;
    float terrainVis=terrainGate<0.?airLight(occlusion,gridPoint(grid,relative.xy),grid.eye.z+relative.z):terrainGate;
    float vis=terrainVis*exteriorFlux.w;
    if(vis<=0.)return 0.;
    vec2 d=abs(cockpitProjection(lightSpace(relative).xy)-.5);
    if(focusWeight()>0.&&max(d.x,d.y)<.49&&textureSize(cockpitMap,0).x>1)
        return vis*aircraftSunAt(cockpitMap,relative,n,1.,focusScale());
    return vis*cabinOpening(localPos,transpose(bodyAxes())*sun.xyz,.1);
}

void main() {
    vec3 n=normalize(normal),v=normalize(-relative);
    float view=clamp(dot(v,n),0.,1.);
    // The top edge of the chartMount quad is horizontal in aircraft
    // coordinates. Its actual normal fixes both tangent signs.
    vec3 T=normalize(cross(craft.up.xyz,n)),B=cross(n,T);
    const vec2 mmToUv=.0005/chartHalf;
    // Refract from the cover surface to the active layer at 0.8 mm.
    vec2 shift=vec2(dot(T,v),dot(B,v))*(.8*inversesqrt(1.25+view*view))*mmToUv;
    vec2 uv=details.xy-shift;
    vec2 p=uv*vec2(360.,480.);
    vec2 dp=max(fwidth(p),vec2(.65));
    vec2 edge=min(p,vec2(360.,480.)-p);
    vec2 border=smoothstep(-.5*dp,dp+.65,edge);
    vec3 lcd=p.y<62.||p.y>418.?strip(p,dp,p.y>418.):terrain(p,dp);
    float activeArea=border.x*border.y;

    // A bonded anti-reflective cover, with higher scatter where it has
    // been handled. Smears stay on the glass as the underlying map moves.
    vec2 glass=details.xy;
    float film=chartNoise(glass*vec2(7.,11.));
    float speck=chartNoise(glass*vec2(38.,49.)+film);
    float smudge=smoothstep(.57,.90,film)*mix(.15,1.,speck);
    float rough=.143+.125*smudge;
    vec3 f0=vec3(.0044,.0036,.0048)+smudge*.006;
    float grazing=1.-view;
    float g2=grazing*grazing;
    vec3 cover=mix(f0,vec3(1.),g2*g2*grazing);
    vec3 ray=reflect(-v,n);
    float visible=cabinOpening(localPos,transpose(bodyAxes())*ray,rough);
    vec3 sheen=.059*exteriorFlux.rgb;
    if(visible>0.)sheen=mix(sheen,.89*exteriorRadiance(surround,ray,rough),visible);

    float nl=max(0.,dot(n,sun.xyz));
    float vis=nl>0.?chartSun(n):0.;
    vec3 sunBeam=direct.rgb*(vis*nl);
    vec3 highlight=vec3(0.);
    if(vis>0.){
        vec3 h=normalize(v+sun.xyz);
        float nh=clamp(dot(n,h),0.,1.),vh=clamp(dot(v,h),0.,1.);
        float a=rough*rough,a2=a*a;
        float d=nh*nh*(a2-1.)+1.;
        float mask=nl*sqrt(a2+(1.-a2)*view*view)+view*sqrt(a2+(1.-a2)*nl*nl);
        vec3 F=mix(f0,vec3(1.),pow(1.-vh,5.));
        highlight=sunBeam*F*(.5*a2/(pi*d*d*max(mask,.00001)));
    }
    vec3 dome=exteriorFlux.rgb;
    vec3 daylight=dome*pi+direct.rgb*(max(0.,sun.z)*exteriorFlux.w);
    vec3 throughSky=meanSky(n,dome,skyOpening)*aircraftSky(n.z,details.z,skyShift)*details.z;
    vec3 incident=throughSky+sunBeam/pi;
    // White combines a dimmable backlight and a diffuse daylight return
    // through the colour filters. A shadow on the glass cannot switch
    // off the backlight. Apply the interface reflection only once.
    vec3 white=chartBacklight(daylight)+.11*incident;
    vec3 drive=.0025+.004*g2+lcd*mix(lcd,vec3(1.),.29);
    vec3 panel=white*drive*(activeArea*(1.-.55*g2));
    vec3 scatter=incident*(.0028+.003*smudge);
    color=vec4(mix(panel,sheen,cover)+highlight+scatter,-1./gl_FragCoord.w);
}
