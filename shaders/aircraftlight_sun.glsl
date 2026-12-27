#include "aircraftlight_focus.glsl"
layout(binding=14) uniform sampler2D cockpitMap;
#include "rotorview-pcf.glsl"

// Retain the occluded weight and two height moments. Limit distant
// blockers in the contact test, keeping their true height for penumbrae.
vec3 shadowMoments(vec4 weight,vec4 mask,vec4 height) {
    vec4 w=weight*mask;
    return vec3(dot(w,vec4(1.)),dot(w,clamp(height,0.,1.5)),dot(w,height));
}

vec3 shadowQuartet(sampler2D atlas,vec2 centre,float size,vec2 shift,
                   vec4 tilt,vec2 rise,float z,float nl,vec4 weight) {
    vec4 depth=textureGather(atlas,(centre+shift)/size);
    vec4 height=(depth-z)*(size*nl)+tilt+dot(shift,rise);
    vec4 mask=step(1e-8,depth)*smoothstep(.16,.32,height);
    return shadowMoments(weight,mask,height);
}

// Convolve the comparison field with [1 2 2 2 1] on each axis and
// interpolate continuously between texels. The four corners have total
// weight 16 out of 64. Where even that cannot change the result, stop
// after the axial taps. Never blur raw depths across silhouettes.
float shadowContour(sampler2D atlas,vec3 q,float size,float nl,vec2 rise,
                    vec2 f,vec4 tilt,vec4 mask,vec4 height,float raw,float area,float scale) {
    if(area>=.75)return raw;
    vec2 c=floor(q.xy*size-.5)+1.;
    vec4 l=vec4(1.,2.,2.,1.)-f.x,r=vec4(1.,0.,0.,1.)+f.x;
    vec4 b=vec4(2.,2.,1.,1.)-f.y,t=vec4(0.,0.,1.,1.)+f.y;
    vec3 sum=shadowMoments(vec4(4.),mask,height);
    sum+=shadowQuartet(atlas,c,size,vec2(-2,0),tilt,rise,q.z,nl,2.*l);
    sum+=shadowQuartet(atlas,c,size,vec2(2,0),tilt,rise,q.z,nl,2.*r);
    sum+=shadowQuartet(atlas,c,size,vec2(0,-2),tilt,rise,q.z,nl,2.*b);
    sum+=shadowQuartet(atlas,c,size,vec2(0,2),tilt,rise,q.z,nl,2.*t);
    if(scale==1.&&((raw==0.&&sum.x<=2.)||(raw==1.&&sum.x>=46.)))return raw;
    sum+=shadowQuartet(atlas,c,size,vec2(-2,-2),tilt,rise,q.z,nl,l*b);
    sum+=shadowQuartet(atlas,c,size,vec2(2,-2),tilt,rise,q.z,nl,r*b);
    sum+=shadowQuartet(atlas,c,size,vec2(-2,2),tilt,rise,q.z,nl,l*t);
    sum+=shadowQuartet(atlas,c,size,vec2(2,2),tilt,rise,q.z,nl,r*t);

    // Keep near contacts and isolated thin casters on the small kernel.
    // Restore the edge width about the original 50% coverage contour.
    float mean=sum.x/64.;
    float separated=smoothstep(.32,1.1,sum.y/max(2.,sum.x));
    float support=1.-smoothstep(.55,.75,abs(raw-mean));
    float blend=separated*support*(1.-smoothstep(.3,.75,area));
    // Estimate the solar disc radius projected from the local mean
    // blocker distance. Keep the penumbra inside the six-texel support.
    float radius=sunRadius*sum.z/max(.001,sum.x*(nl/scale));
    float soft=scale>1.?smoothstep(.85,2.4,radius):0.;
    float threshold=mix(.285,.028,soft);
    return mix(raw,smoothstep(threshold,1.-threshold,mean),blend);
}

// Orthographic map in aircraft-centred light space. Evaluate each texel
// against the continuous receiver tangent, before bump mapping. A facet
// normal derived from screen derivatives would abruptly switch off the
// entire triangle at the terminator even where its smooth skin is lit.
float aircraftSunAt(sampler2D atlas,vec3 p,vec3 n,float area,float scale) {
    float nl=dot(n,sun.xyz);
    if(nl<=0.)return 0.;
    float size=float(textureSize(atlas,0).x);
    float metre=1./(lightX.w*size*scale);
    float slope=sqrt(max(0.,1.-nl*nl));
    vec3 q=lightSpace(p+n*(.25*slope*metre));
    if(scale>1.)q.xy=cockpitProjection(q.xy);

    // Snap the gather to the quartet centre so the hardware cannot
    // choose a neighbouring quartet by rounding a near-edge fraction.
    vec2 gridPos=q.xy*size-.5;
    vec2 f=fract(gridPos);
    vec4 depth=textureGather(atlas,(floor(gridPos)+1.)/size);
    vec4 dx=vec4(0.,1.,1.,0.)-f.x;
    vec4 dy=vec4(1.,1.,0.,0.)-f.y;
    vec2 rise=vec2(dot(n,lightX.xyz),dot(n,lightY.xyz))/lightX.w;
    vec4 tilt=dx*rise.x+dy*rise.y;
    vec4 distanceToPlane=(depth-q.z)*(size*scale*nl)+tilt;
    const float bias=.16;
    vec4 mask=step(vec4(1e-8),depth)*smoothstep(vec4(bias),vec4(2.*bias),distanceToPlane);
    vec2 row=mix(mask.wx,mask.zy,f.x);
    float blocked=shadowContour(atlas,q,size,nl*scale,rise,f,tilt,mask,distanceToPlane,
                                mix(row.x,row.y,f.y),area,scale);
    return 1.-movingOcclusion(atlas,q,size,nl,rise,depth,mask,f,blocked,scale);
}

// Explicit weight is zero for older probe blocks. Cockpit views have
// always populated the fine map, including the reflected eye.
float focusWeight(){
    return craft.origin.w>.5 ? 1. : pilotEyes.w;
}

// Differential projected pixel area in texels. Evaluate before any
// fragment-dependent lighting test, including the solar terminator.
float aircraftSun(sampler2D atlas,vec3 p,vec3 n) {
    vec2 coordinate=lightSpace(p).xy;
    float size=float(textureSize(atlas,0).x);
    vec2 uv=coordinate*size;
    float area=abs(determinant(mat2(dFdx(uv),dFdy(uv))));
    float local=1.,outer=1.;
    if(focusWeight()>0.&&textureSize(cockpitMap,0).x>1) {
        vec2 d=abs(cockpitProjection(coordinate)-.5);
        float radius=max(d.x,d.y);
        if(radius<.49) {
            float ratio=focusScale()*float(textureSize(cockpitMap,0).x)/size;
            local=aircraftSunAt(cockpitMap,p,n,area*ratio*ratio,focusScale());
            outer=1.-focusWeight()*(1.-smoothstep(.43,.49,radius));
            if(outer<=0.)return local;
        }
    }
    return mix(local,aircraftSunAt(atlas,p,n,area,1.),outer);
}

// Analytic wire and blade intersections have their own integration
// domains. Adjacent fragments need not hit the same surface.
float aircraftSunPoint(sampler2D atlas,vec3 p,vec3 n) {
    return aircraftSunAt(atlas,p,n,1.,1.);
}
