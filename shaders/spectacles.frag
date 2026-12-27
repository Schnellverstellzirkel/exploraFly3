#version 460
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"
#include "rearview.glsl"
#include "optical_sheet.glsl"
layout(early_fragment_tests) in;

void main(){
    // The mirror receives rays from a virtual observer. Use the same
    // direction as the iris, including for the specular response.
    vec3 origin=craft.engine.w>1.5 ? craft.origin.xyz+bodyAxes()*rear.centre.xyz:vec3(0.);
    vec3 v=normalize(origin-relative);
    vec3 n=normalize(normal);
    if(dot(n,v)<0.)n=-n;
    vec2 rt=sheet(clamp(dot(n,v),.001,1.),1.586,.029);
    // A clear, neutral coating suppresses the double surface reflection.
    // Send the recovered power into transmission.
    float coating=smoothstep(.04,.64,abs(dot(n,v)));
    float recovery=.69*coating*rt.x;
    float reflectance=rt.x-recovery;
    float opacity=1.-rt.y-recovery;
    vec3 ray=reflect(-v,n);
    float rough=.10;
    vec3 sky=environment(ray,rough);
    float side=dot(ray,bodyAxes()[2]);
    // The lower hemisphere is occluded by the coaming and panel.
    float opening=smoothstep(-.48,.06,side);
    vec3 radiance=mix(.035*ambient.rgb,sky,opening)*reflectance;
    float nl=dot(n,sun.xyz);
    float lit=visibility();
    if(nl>0.){
        radiance+=direct.rgb*(lit*nl)*specular(n,v,vec3(.014,.019,.023),rough);
    }
    color=vec4(radiance/max(.001,opacity),clamp(opacity,0.,1.));
}
