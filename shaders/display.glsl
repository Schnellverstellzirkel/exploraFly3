#include "optics_response.glsl"
vec3 encodeSRGB(vec3 rgb) {
    return mix(1.055*pow(max(rgb,vec3(0)),vec3(1./2.4))-.055,12.92*rgb,lessThan(rgb,vec3(.0031308)));
}
float dither(vec2 p) {
    return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));
}
vec3 displayRGB(vec3 light,float exposure,vec2 pixel){
    vec3 rgb=cameraResponse(light*exposure);
    return floor(255.*encodeSRGB(rgb)+dither(pixel))*(1./255.);
}
