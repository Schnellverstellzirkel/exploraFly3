#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "airfield_light.glsl"
#include "coverage.glsl"

layout(location=0) in vec3 worldPos;
layout(location=1) in vec3 worldRel;
layout(location=2) in vec3 worldNormal;
layout(location=3) in vec4 coords;
layout(location=4) flat in int part;
layout(location=0) out vec4 hdr;

void main(){
    vec2 uv=coords.xy;
    vec2 footprint=fwidth(uv);
    float h=coords.z;
    float d=length(worldRel);
    vec3 n=normalize(worldNormal);
    vec3 v=-worldRel/max(.0001,d);
    // Project the circular wire section onto the fence plane. Only
    // the component across a strand enlarges its apparent diameter.
    float cosine=max(.02,abs(dot(n,v)));
    float across=dot(v,vec3(-n.y,n.x,0.))/cosine;
    float up=v.z/cosine;
    vec2 slope=.707107*vec2(across+up,across-up);
    float opening=h>2.2&&h<2.65?.0254:.0508;
    float pitch=opening+.00376;
    vec2 duty=min(vec2(1.),(.00376/pitch)*sqrt(1.+slope*slope));
    vec2 thread=vec2(uv.x+uv.y,uv.x-uv.y)*(.707107/pitch);
    vec2 fw=fwidth(thread);
    float a=stripes(thread.x,duty.x,fw.x);
    float b=stripes(thread.y,duty.y,fw.y);
    float postWidth=(h>2.65?.060:.075)*sqrt(1.+across*across);
    float post=stripes(uv.x/coords.w,min(1.,postWidth/coords.w),footprint.x/coords.w);
    float top=h>2.65?2.44:h;
    float stretch=sqrt(1.+up*up);
    float railWidth=h>2.65?.043:.064;
    float rail=segment(uv.y,top-railWidth*stretch,top,footprint.y);
    float cloth=1.-(1.-a)*(1.-b);
    if(h>2.65){
        // The tall posts carry three tensioned strands above the fabric.
        float rise=h-top;
        float gap=rise/3.;
        float strand=stripes((uv.y-top)/gap,min(1.,.004*stretch/gap),footprint.y/gap);
        float upper=segment(uv.y,top,h,footprint.y);
        cloth=mix(cloth,strand,upper);
    }
    float cover=1.-(1.-cloth)*(1.-post)*(1.-rail);
    // The projected sunlit fraction of round stock falls in backlight.
    float phase=max(0.,.5+.5*dot(v,sunlight.xyz));
    vec3 finish=h>2.65?vec3(.148,.157,.166):vec3(.062,.066,.071);
    vec3 wire=finish*(.60+1.12*phase*sqrt(phase));
    hdr=vec4(aerialPerspective(wire,-v,d),cover);
}
