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
layout(location=7) flat in vec4 flow;
layout(location=0) out vec4 color;

float primitive(float x){
    float u=x*x;
    return x*(1.+u*(-2./3.+.2*u));
}

// Air labels follow the weather. Compress the local longitudinal
// coordinate to advect those labels faster over the loaded foil.
// Both scales tile at the world weather period and use metric units.
vec3 upstream(vec3 p){
    vec3 q=p-flow.xyz*(flow.w*dot(p-wingCentre.xyz,flow.xyz));
    return vec3(weather.xy+q.xy,grid.eye.z+q.z);
}

float pocket(vec3 air,float r2,float strength){
    vec4 billow=textureLod(eddies,air/8.,0.);
    float f=clamp(dot(billow.rgb-vec3(.39,.5,.5),vec3(2.33,.81,-.55)),-1.,1.)*strength;
    // The undisturbed radius is 1/1.18. Even the fullest pocket
    // falls to zero before the proxy boundary at unit radius.
    float k=max(0.,1.-r2*(1.3924-.3924*f));
    return k*k*(1.+.67*f);
}

void main(){
    // Intersect a unit sphere and integrate its quartic envelope on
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
    float mid=.5*(a+b);
    float width=metres*h*(b-a);
    if(origin.w*width*h2*h2<.00075)discard;
    float tau;
    vec3 sampleAt=ray*(metres*(centre+h*mid));
    if(flow.w>0.){
        // Three Gauss-Legendre samples resolve a quartic exactly,
        // approximating its deformation inside this expanded bound.
        float strength=.55+.45*smoothstep(.04,.31,flow.w);
        float extent=.387298335*(b-a);
        vec3 u=mid+extent*vec3(-1.,0.,1.);
        vec3 r2=1.-h2*(1.-u*u);
        vec3 delta=ray*(.387298335*width);
        float front=5.*pocket(upstream(sampleAt-delta),r2.x,strength);
        float middle=8.*pocket(upstream(sampleAt),r2.y,strength);
        float back=5.*pocket(upstream(sampleAt+delta),r2.z,strength);
        float sum=front+middle+back;
        tau=origin.w*width*(sum/18.);
        if(tau<.00075)discard;
        sampleAt+=delta*((back-front)/sum);
    }else{
        // Smooth fine variation across the thin vortex column.
        tau=origin.w*metres*h2*h2*h*(primitive(b)-primitive(a));
        vec3 air=upstream(sampleAt)/16.;
        vec4 billow=textureLod(eddies,air,0.);
        float detail=textureLod(eddies,4.*air+.11*(billow.gba-.5),0.).r;
        tau*=max(.15,1.+1.47*(billow.r-.39)+1.16*(detail-.39)/(1.+width*3.));
    }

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
