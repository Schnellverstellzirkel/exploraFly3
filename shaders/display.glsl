#include "optics_response.glsl"
vec3 encodeSRGB(vec3 rgb) {
    return mix(1.055*pow(max(rgb,vec3(0)),vec3(1./2.4))-.055,12.92*rgb,lessThan(rgb,vec3(.0031308)));
}
float dither(vec2 p) {
    return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));
}
// Display-referred daylight response. A monotone ratio of cubics
// retains shadow detail without lifting black or sacrificing snow contrast.
// Compress chroma only as the brightest channel approaches the gamut.
vec3 photopic(vec3 inputRGB) {
    vec3 rgb=max(inputRGB,vec3(0));
    float y=dot(rgb,vec3(.2126,.7152,.0722));
    float peak=max(rgb.r,max(rgb.g,rgb.b));
    float num=y*(y+.178)+.00596;
    float den=y*(y*(y+.193)+.333)+.00232;
    float headroom=y*(y*.015+.32704)+.00232;
    float excess=num*(peak-y);
    float gain=num/den;
    float a=headroom/max(headroom,excess);
    float b=excess/max(headroom,excess);
    float scale=a*inversesqrt(sqrt(a*a*a*a+b*b*b*b));
    return gain*(y+scale*(rgb-y));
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
    vec3 rgb=compression<0.?photopic(x):cameraResponse(x);
    return floor(255.*encodeSRGB(rgb)+dither(pixel))*(1./255.);
}
vec3 displayRGB(vec3 light,float exposure,vec2 pixel){
    return displayRGB(light,exposure,pixel,0.);
}
