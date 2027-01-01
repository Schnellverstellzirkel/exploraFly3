#include "coverage.glsl"

// Local coordinates in metres, fence height and true post interval.
// Evaluate over the camera or solar footprint in the same fence plane.
float meshCoverage(vec4 coords,vec3 n,vec3 v){
    vec2 uv=coords.xy;
    vec2 footprint=fwidth(uv);
    float h=coords.z;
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
    return 1.-(1.-cloth)*(1.-post)*(1.-rail);
}
