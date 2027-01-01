#version 460
#extension GL_GOOGLE_include_directive : require
#include "shoreflora.glsl"
layout(binding=3) uniform sampler2D depthTex;
layout(binding=4) uniform sampler2D canopy;
layout(binding=8) uniform sampler2D cloudLayer;
layout(binding=9) uniform sampler2D crests;
layout(std430,binding=5) readonly buffer Foliage { vec4 centres[]; };
layout(location=0) flat in vec4 centre;
layout(location=1) flat in vec4 axisU;
layout(location=2) flat in vec4 axisV;
layout(location=3) flat in vec4 axisN;
layout(location=4) flat in vec4 beam;
layout(location=5) flat in vec4 correction;
layout(location=6) flat in vec2 detail;
layout(location=0) out vec4 result;

float directShadow(vec3 p,float pixel,float resolution) {
    // Intersect the actual variant at the visible terrain receiver.
    // Two independent reductions avoid dependent branches per plane.
    uint basePlane=uint(axisU.w);
    // Half a SNORM16 step on each position axis bounds the clast
    // plane error by sqrt(3)/(2*32767) diameters. Excess bias creates
    // light leaks at grazing contacts. Keep the existing bank margin.
    bool bank=detail.y<0.;
    float bias=(bank?.00012:.000027)+2.e-6*resolution;
    if(correction.w==0.) {
        // Preserve the full projected quad over curved receivers.
        // Test the compact support of the ambient cap in object space.
        vec3 q=p;
        q.z-=axisV.w;
        if(dot(q,q)>=2.1*axisN.w*axisN.w)discard;
        // The ambient cap cannot occlude its own surface. Keep only
        // receivers strictly outside the quantised clast.
        float outside=-1.;
        for(uint i=0u;i<14u;++i) {
            vec4 plane=planes[basePlane+i];
            outside=max(outside,dot(plane.xyz,p)-plane.w);
        }
        if(outside<bias)discard;
        return 0.;
    }
    float enter=0.,leave=1.98,outside=-1.;
    for(uint i=0u;i<14u;++i) {
        vec4 plane=planes[basePlane+i];
        float cosine=dot(plane.xyz,beam.xyz);
        float offset=dot(plane.xyz,p)-plane.w;
        outside=max(outside,offset);
        float t=-offset/max(.00001,abs(cosine));
        leave=min(leave,cosine>=0.?t:1.98);
        enter=max(enter,cosine<0.?-t:0.);
    }
    float interval=leave-enter;
    // Evaluate the derivatives with the full quad, including lanes
    // over the near side of the hull. The bank flag is per primitive.
    vec2 change=bank?vec2(0.):vec2(dFdxFine(interval),dFdyFine(interval));
    if(outside<bias)discard;
    float radius=.00465*min(2.,enter);
    float softness=2.*radius+1.5*pixel;
    if(!bank && pixel<.05) {
        // Lift the screen gradient into the local receiver plane.
        // Changes along a solar ray leave the interval unchanged.
        // Bound jumps at unrelated foreground silhouettes.
        change*=min(1.,24.*pixel*inversesqrt(max(1.e-14,dot(change,change))));
        vec2 screen=(2.*gl_FragCoord.xy*limits.zw-1.+lens.offset.xy)*vec2(lens.right.w,lens.up.w);
        vec3 g=change.x*lens.right.xyz-change.y*lens.up.xyz-lens.forward.xyz*dot(screen,change);
        float normal=dot(g,sun.xyz)/max(.18,beam.z);
        vec3 slope=g-axisN.xyz*normal;
        // Match the variance of a box pixel, uniform solar disc and
        // unresolved relief to a smoothstep ramp. Relief RMS comes
        // from the cleavage atlas and tapers at physical contact.
        float height=min(.0052*centre.w,.16*enter);
        float inv=1./max(1.e-7,pixel);
        float variance=dot(change,change)/12.;
        variance+=dot(slope,slope)*(.25*radius*radius+height*height)*inv*inv;
        variance+=normal*normal*height*height*inv*inv;
        float width=sqrt(max(.05*pixel*pixel,5.*variance));
        softness=mix(width,softness,smoothstep(.018,.05,pixel));
    }
    float beyond=enter*length(beam.xy);
    return smoothstep(-softness,softness,interval)*(1.-smoothstep(.82,1.16,beyond));
}

float crownShadow(vec3 p) {
    // At distance use one porous ellipsoid per actual stem. Accumulate
    // optical depths before exponentiating once per receiver.
    bool tall=axisV.w>.3;
    bool dwarf=detail.y>=16.*6.;
    vec3 scale=dwarf?1./heathRadii:vec3(5.,5.,tall?3.125:5.);
    vec3 d=beam.xyz*scale;
    float a=dot(d,d),inverse=1./a;
    float path=0.;
    for(uint i=0u;i<6u;++i) {
        vec3 q=(p-centres[uint(detail.y)+i].xyz)*scale;
        float b=dot(q,d);
        float span=sqrt(max(0.,b*b-a*(dot(q,q)-1.)));
        path+=max(0.,-b+span)-max(0.,-b-span);
    }
    float mu=beam.z*beam.z;
    float density=dwarf?heathDensity(abs(beam.z)):
                  tall?2.11+mu*(.82*mu-.55):3.18+mu*(1.47*mu-.83);
    float t=dot(axisV.w*vec3(0.,0.,1.)-p,beam.xyz);
    return (1.-exp2(-density*path*inverse))*(1.-smoothstep(.78,1.42,t*length(beam.xy)));
}

float shrubShadow(vec3 p) {
    if(detail.x<=0.)return crownShadow(p);
    vec3 q=p;
    q.z-=axisV.w;
    vec2 uv=leafMask(uint(-axisU.w)-1u,q,beam.xyz);
    float t=-dot(q,beam.xyz);
    float offset2=max(0.,dot(q,q)-t*t);
    float weight=(1.-smoothstep(.43,.62,offset2))*(1.-smoothstep(.78,1.42,t*length(beam.xy)));
    float value=textureLod(canopy,uv,0.).x*weight*smoothstep(-.37,.0,t);
    if(detail.x>=1.)return value;
    return mix(crownShadow(p),value,detail.x);
}

void main() {
    float z=texelFetch(depthTex,ivec2(gl_FragCoord.xy),0).x;
    vec2 ndc=2.*gl_FragCoord.xy*limits.zw-1.+lens.offset.xy;
    vec3 p=lens.forward.xyz+lens.right.xyz*(ndc.x*lens.right.w)-lens.up.xyz*(ndc.y*lens.up.w);
    // The sea is shaded in the land compute stage and therefore has
    // no dry depth. Reconstruct the visible receiver for a bank shadow.
    bool water=false;
    if(detail.x<0. && p.z<0.) {
        float plane=-p.z*lens.forward.w/max(.01,grid.eye.z+dropAt(centre.xy));
        float waves=grid.eye.z<128.?textureLod(crests,gl_FragCoord.xy*limits.zw,0.).x:0.;
        float surface=max(plane,waves);
        water=surface>z;
        z=max(z,surface);
    }
    float axial=lens.forward.w/max(1.e-7,z);
    vec3 q=(p*axial-centre.xyz)*centre.w;
    vec3 t=vec3(dot(q,axisU.xyz),dot(q,axisV.xyz),dot(q,axisN.xyz));
    float pixel=2.*axial*lens.up.w*limits.w*centre.w;
    bool plant=axisU.w<0.;
    float shadow=plant?shrubShadow(t):directShadow(t,pixel,axial*centre.w);
    t.z-=axisV.w;
    float radial=dot(t,t);
    float sphere=axisN.w;
    float inverse=inversesqrt(max(radial,sphere*sphere));
    float cone=sphere*inverse,cosine=-t.z*inverse;
    float ao=.5*(cosine+sqrt(cosine*cosine+.18*cone*cone))*cone*cone;
    ao*=(plant?.54:.83)*(1.-smoothstep(.85,2.1,radial/(sphere*sphere)));
    float amount=mix(ao,shadow,shadow>ao?correction.w:beam.w);
    if(water) {
        // Leave ambient sky reflection in the shadow of the solar disc.
        amount=max(.86*ao,.68*amount);
    }
    vec3 sky=correction.rgb*(max(0.,shadow-ao)/max(.001,amount));
    // A shadow cast onto solid geometry cannot darken an intervening cloud.
    float clear=1.;
    if(weather.w>0. && grid.eye.z+max(0.,p.z*axial+dropAt(p.xy*axial))>=weather.z) {
        vec4 veil=textureLod(cloudLayer,gl_FragCoord.xy*limits.zw,0.);
        if(veil.w<veil.z*axial*length(p))clear=1.-veil.z;
    }
    result=vec4(sky,clear*clamp(amount,0.,.96));
}
