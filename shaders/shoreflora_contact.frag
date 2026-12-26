#version 460
#extension GL_GOOGLE_include_directive : require
#include "shoreflora.glsl"
layout(binding=3) uniform sampler2D depthTex;
layout(location=0) flat in vec4 centre;
layout(location=1) flat in vec4 axisU;
layout(location=2) flat in vec4 axisV;
layout(location=3) flat in vec4 axisN;
layout(location=4) flat in vec4 beam;
layout(location=5) flat in vec4 correction;
layout(location=0) out vec4 result;

float directShadow(vec3 p,float pixel) {
    // Intersect the actual variant at the visible terrain receiver.
    // Two independent reductions avoid dependent branches per plane.
    uint basePlane=uint(axisU.w);
    float enter=0.,leave=1.98;
    for(uint i=0u;i<14u;++i) {
        vec4 plane=planes[basePlane+i];
        float cosine=dot(plane.xyz,beam.xyz);
        float t=(plane.w-dot(plane.xyz,p))/max(.00001,abs(cosine));
        leave=min(leave,cosine>=0.?t:1.98);
        enter=max(enter,cosine<0.?-t:0.);
    }
    float softness=min(2.,enter)*.0093+1.5*pixel;
    float beyond=enter*length(beam.xy);
    return smoothstep(-softness,softness,leave-enter)*(1.-smoothstep(.82,1.16,beyond));
}

void main() {
    float z=texelFetch(depthTex,ivec2(gl_FragCoord.xy),0).x;
    vec2 ndc=2.*gl_FragCoord.xy*limits.zw-1.+lens.offset.xy;
    vec3 p=lens.forward.xyz+lens.right.xyz*(ndc.x*lens.right.w)-lens.up.xyz*(ndc.y*lens.up.w);
    float axial=lens.forward.w/max(1.e-7,z);
    vec3 q=(p*axial-centre.xyz)*centre.w;
    vec3 t=vec3(dot(q,axisU.xyz),dot(q,axisV.xyz),dot(q,axisN.xyz));
    float pixel=2.*axial*lens.up.w*limits.w*centre.w;
    float shadow=beam.w>.002?directShadow(t,pixel):0.;
    t.z-=axisV.w;
    float radial=dot(t,t);
    float sphere=axisN.w;
    float inverse=inversesqrt(max(radial,sphere*sphere));
    float cone=sphere*inverse,cosine=-t.z*inverse;
    float ao=.5*(cosine+sqrt(cosine*cosine+.18*cone*cone))*cone*cone;
    ao*=.83*(1.-smoothstep(.85,2.1,radial/(sphere*sphere)));
    float amount=mix(ao,shadow,shadow>ao?correction.w:beam.w);
    vec3 sky=correction.rgb*(max(0.,shadow-ao)/max(.001,amount));
    result=vec4(sky,clamp(amount,0.,.96));
}
