#include "optics_response.glsl"
vec3 encodeSRGB(vec3 rgb) {
    return mix(1.055*pow(max(rgb,vec3(0)),vec3(1./2.4))-.055,12.92*rgb,lessThan(rgb,vec3(.0031308)));
}
float dither(vec2 p) {
    return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));
}
// A 1% diffuse surface in the incident field. The first two moments of
// this response give a local adapting signal weighted toward shade.
float shadeWeight(vec3 x) {
    const float pivot=(.18/.82)*.01/(3.14159265359*12.5/250.);
    return pivot/(pivot+max(0.,dot(x,vec3(.2126,.7152,.0722))));
}

vec3 photopic(vec3 inputRGB,vec2 surround) {
    vec3 rgb=max(inputRGB,vec3(0));
    // At a broad edge the centre predicts adaptation more accurately
    // than a mixture of both sides. A small marking more than two
    // standard deviations out instead belongs to its surround.
    float q=shadeWeight(rgb);
    float mean=surround.x;
    float delta=mean-q;
    float variance=max(0.,surround.y-mean*mean);
    float guide=.003/(.003+variance+.25*delta*delta);
    float contrast=smoothstep(1.,4.,delta*delta/(variance+.001));
    float local=q+delta*mix(guide,1.,contrast);
    float t=dot(rgb,vec3(.2126,.7152,.0722))/.22;
    rgb*=1.+4.*local*local/(1.+t*t);
    float y=dot(rgb,vec3(.2126,.7152,.0722));
    float peak=max(rgb.r,max(rgb.g,rgb.b));
    // y*num/(y*num+headroom) is monotone. Asymptotic headroom in 1/y
    // preserves more highlight contrast on an SDR display.
    float num=y*y+.013;
    float headroom=y*(y*.345+.135)+.0078;
    float excess=num*(peak-y);
    float gain=num/(y*num+headroom);
    float a=headroom/max(headroom,excess);
    float b=excess/max(headroom,excess);
    float scale=a*inversesqrt(sqrt(a*a*a*a+b*b*b*b));
    return gain*(y+scale*(rgb-y));
}

vec3 encodeDisplay(vec3 rgb,vec2 pixel){
    return floor(255.*encodeSRGB(rgb)+dither(pixel))*(1./255.);
}

vec3 displayRGB(vec3 light,float exposure,vec2 pixel,float compression){
    vec3 x=light*exposure;
    if(compression>0.){
        const float card=3.14159265359*12.5/250.;
        const float grey=.18/.82;
        const float pivot2=grey*grey*(.90/card);
        const float dark=grey/512.;
        float y=max(0.,dot(x,vec3(.2126,.7152,.0722)));
        x*=exp2(.5*compression*log2(1.+pivot2/(y*y+dark*dark)));
    }
    vec3 rgb=compression<0.?photopic(x,vec2(shadeWeight(x),0.)):cameraResponse(x);
    return encodeDisplay(rgb,pixel);
}
vec3 displayRGB(vec3 light,float exposure,vec2 pixel){
    return displayRGB(light,exposure,pixel,0.);
}
