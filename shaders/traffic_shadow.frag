#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "traffic.glsl"
#include "airfield_light.glsl"
#include "solar.glsl"
layout(binding=6) uniform sampler2D depthImage;
layout(location=0) in vec3 relative;
layout(location=1) flat in int instance;
layout(location=0) out vec4 hdr;

// Project a rectangular solid onto the actual receiver height. The third
// separating axis clips the two corners left by an oblique displacement.
float shadowGap(vec3 q,vec2 size,float lo,float hi,vec2 k) {
    vec2 d=q.xy-k*(.5*(lo+hi)-q.z);
    vec2 gap=abs(d)-size-.5*(hi-lo)*abs(k);
    vec2 side=vec2(-k.y,k.x)/max(.001,length(k));
    return max(max(gap.x,gap.y),abs(dot(d,side))-dot(size,abs(side)));
}

void main() {
    float depth=texelFetch(depthImage,ivec2(gl_FragCoord.xy),0).r;
    if(depth<=0.) discard;
    vec3 rel=relative*(lens.forward.w/(depth*dot(relative,lens.forward.xyz)));
    Pose p=poses[instance];
    vec3 q=(rel-p.origin.xyz)*basis(p);
    if(abs(q.z)>.17) discard;
    vec2 size=vec2(p.right.w,p.forward.w);
    vec2 k=sweep(p);
    float body=shadowGap(q,size-.055,.24,p.axles.w,k);
    vec3 cab=q-vec3(0.,.5*(p.cabin.x+p.cabin.y),0.);
    float roof=shadowGap(cab,vec2(size.x-.17,.5*(p.cabin.y-p.cabin.x)-.24),p.axles.w,p.up.w,k);
    float d=length(rel);
    float edge=.037+min(.3,d*lens.up.w/float(textureSize(depthImage,0).y));
    float beam=beamVisibility(observer.xyz+rel,p.up.xyz,.06);
    float shade=.565*beam*(1.-smoothstep(-edge,edge,min(body,roof)));
    vec2 box=abs(q.xy)-size;
    float ao=.60*(1.-smoothstep(-.33,.23,max(box.x,box.y)));
    vec2 tyre=abs(q.xy)-vec2(size.x-.115,p.axles.x);
    ao=max(ao,.92*(1.-smoothstep(.085,.29+edge,length(tyre))));
    // Blend loss of direct light before atmospheric scattering. Include
    // the same path radiance as the deck or ground that won the depth test.
    hdr=vec4(aerialPerspective(vec3(0.),rel/d,d),1.-(1.-shade)*(1.-ao));
}
