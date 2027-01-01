#version 460
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "caster.glsl"
layout(binding=2) uniform sampler2D sceneDepth;
layout(binding=5) uniform sampler3D eddies;
layout(binding=6) uniform sampler2D aircraftMap;
layout(location=0) in vec3 relative;
layout(location=1) flat in vec4 origin;
layout(location=2) flat in mat3 inverseShape;
layout(location=5) flat in vec4 skylight;
layout(location=6) flat in vec3 ground;
layout(location=0) out vec4 color;

float primitive(float x){
    float u=x*x;
    return x*(1.+u*(-2./3.+.2*u));
}

void main(){
    // Map the ray to a unit sphere. Integrate (1-r²)² exactly along
    // the part in front of the nearest opaque surface, in metres.
    vec3 ray=normalize(relative);
    vec3 direction=inverseShape*ray;
    float metres=inversesqrt(dot(direction,direction));
    direction*=metres;
    float centre=-dot(origin.xyz,direction);
    vec3 offset=origin.xyz+centre*direction;
    float h2=1.-dot(offset,offset);
    if(h2<=0.)discard;
    float h=sqrt(h2);
    float nearest=lens.forward.w/dot(ray,lens.forward.xyz);
    float depth=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).r;
    float nearUnit=nearest/metres;
    float a=max(-1.,(nearUnit-centre)/h);
    float b=min(1.,(nearUnit/max(depth,1.e-7)-centre)/h);
    if(a>=b)discard;
    float tau=origin.w*metres*h2*h2*h*(primitive(b)-primitive(a));

    if(tau<.00075)discard;

    // The small remaining density variation is sampled in the same
    // moving air as the clouds. Smooth the finer scale over the column.
    float distance=metres*(centre+.5*h*(a+b));
    vec3 sampleAt=ray*distance;
    vec3 air=vec3(weather.xy+sampleAt.xy,grid.eye.z+sampleAt.z)/16.;
    vec4 billow=textureLod(eddies,air,0.);
    float detail=textureLod(eddies,4.*air+.11*(billow.gba-.5),0.).r;
    float width=metres*h*(b-a);
    tau*=max(.15,1.+1.47*(billow.r-.39)+1.16*(detail-.39)/(1.+width*3.));

    float visibility=skylight.a;
    vec3 q=lightSpace(sampleAt);
    if(visibility>0.&&q.z<1.&&all(lessThan(abs(q.xy-.5),vec2(.5))))
        visibility*=1.-blocker(aircraftMap,q.xy,q.z);
    const float g=.67;
    float d=1.+g*g-2.*g*clamp(dot(ray,sun.xyz),-1.,1.);
    float phase=(1.-g*g)*.07957747*inversesqrt(d*d*d);
    vec3 source=mix(ground,skylight.rgb,.5+.31*ray.z)+direct.rgb*(visibility*phase);
    color=vec4(source,1.-exp(-tau));
}
