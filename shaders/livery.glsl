#include "lettering.glsl"
// BS 381C 640 Extra Dark Sea Grey over 210 Sky, in linear RGB.
const vec3 deck=vec3(.074,.089,.100);
const vec3 pale=vec3(.418,.429,.310);
const vec3 navy=vec3(.011,.022,.066);
const vec3 red=vec3(.570,.024,.016);
const vec3 white=vec3(.79,.80,.77);
const vec3 black=vec3(.007,.009,.011);
#include "naval.glsl"

float paintEdge(float d,float w){return clamp(.5-d/max(1e-6,w),0.,1.);}
vec3 roundel(vec3 base,vec2 point,vec2 footprint,float radius) {
    float r=length(point);
    float pixel=dot(abs(point),footprint)/max(r,.0001);
    vec3 col=mix(base,navy,paintEdge(r-radius,pixel));
    col=mix(col,white,paintEdge(r-radius*(2./3.),pixel));
    return mix(col,red,paintEdge(r-radius*(1./3.),pixel));
}

vec3 bodyPaint(vec3 p,vec3 pixel,mat2x3 dp,float crown,float crownPixel){
    float side=sign(p.x);
    vec2 orient=vec2(side,1.);
    mat2 chart=mat2(dp[0].yz*orient,dp[1].yz*orient);
    float edge=.74+.13*smoothstep(1.6,4.1,p.y);
    vec3 base=mix(pale,deck,paintEdge(edge-crown,crownPixel));
    if(p.y>2.25){
        float ink=navalCode(code272,3,vec2((p.y-3.14)*side,p.z-.105),.665,7.05,codeMean,chart);
        return mix(base,black,ink);
    }
    if(p.y<-.93){
        base=roundel(base,p.yz-vec2(-1.78,.425),pixel.yz,.4572);
        vec2 loc=vec2((p.y+3.58)*side,p.z-.033);
        float legend=navalCode(royalNavy,10,loc,.302,7.60,navyMean,chart);
        float serial=navalCode(vz749,5,loc+vec2(0.,.236),.11,7.60,serialMean,chart);
        return mix(base,black,max(legend,serial));
    }
    return base;
}
vec3 wingPaint(vec3 p,vec3 pixel,mat2x3 dp,bool top){
    vec3 base=top?deck:pale;
    float x=abs(p.x);
    vec2 centre=top?vec2(4.32,-.111):vec2(4.76,.118);
    base=roundel(base,vec2(x,p.y)-centre,pixel.xy,top?.435:.396);
    if(!top){
        vec2 orient=vec2(-1.,1.)*sign(p.x);
        mat2 chart=mat2(dp[0].xy*orient,dp[1].xy*orient);
        float ink=navalCode(vz749,5,vec2(3.20-x,sign(p.x)*p.y),.60,7.60,serialMean,chart);
        base=mix(base,black,ink);
    }
    return base;
}
