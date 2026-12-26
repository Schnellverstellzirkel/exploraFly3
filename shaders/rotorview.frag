#version 460
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"
#include "rotorview.glsl"

layout(depth_less) out float gl_FragDepth;

vec3 surfaceNormal(vec3 p,vec3 ray,float hand,out float angle) {
    float r=max(length(p.xz),.001);
    vec2 radial=p.xz/r;
    vec3 tangent=vec3(radial.y,0.,-radial.x)*hand;
    vec2 uv=foilUv(r,p.y,spanAt(r).xy);
    vec4 shape=textureLod(sections,uv,0.);
    vec4 n=textureLod(sections,uv+vec2(0.,(2.*levels())/float(textureSize(sections,0).y)),0.);
    vec3 outwards=vec3(radial.x,0.,radial.y);
    vec3 a=n.x*tangent+n.y*outwards+vec3(0.,shape.z,0.);
    vec3 b=n.z*tangent+n.w*outwards+vec3(0.,shape.w,0.);
    bool lower=dot(a,ray)<dot(b,ray);
    vec3 best=lower?a:b;
    angle=lower?shape.x:shape.y;
    return dot(best,best)>.001?normalize(best):-ray;
}
// The angular midpoint locates a chord. Project back to the curved face
// with one Newton step, using the normal stored in the section.
vec3 propNormal(vec3 p,vec3 ray,float hand,float time) {
    float angle;
    vec3 n=surfaceNormal(p,ray,hand,angle);
    float residual=wrapBlade(hand*(atan(p.x,p.z+1.e-10)-phaseAt(hand))-time-angle);
    float velocity=hand*(n.x*p.z-n.z*p.x);
    float dt=-residual*velocity/min(-.045,dot(n,ray));
    return surfaceNormal(p+ray*clamp(dt,-.09,.09),ray,hand,angle);
}
vec3 propRadiance(vec3 p,vec3 ray,float hand,float tip,float time) {
    vec3 n=bodyAxes()*propNormal(p,ray,hand,time);
    float r=length(p.xz);
    vec3 v=-bodyAxes()*ray;
    vec3 hit=bodyAxes()*(p+vec3(0.,hubY(hand),0.))+craft.origin.xyz;
    vec3 base=mix(vec3(.012,.014,.016),vec3(.84,.49,.032),tip);
    float rough=.43;
    if(r<.487){base=vec3(.007,.009,.011);rough=.63;}
    vec3 f0=vec3(.042);
    float nv=clamp(dot(n,v),.001,1.),nl=max(0.,dot(n,sun.xyz));
    vec3 diffuse=base*.96;
    float altitude=grid.eye.z+hit.z;
    vec3 skyIrradiance=mix(vec3(.057,.062,.047)*max(.0,sun.z)/pi,
        cloudAmbient(hit.xy,altitude),.5+.5*n.z);
    float vis=cloudLight(hit.xy,altitude)*airLight(occlusion,gridPoint(grid,hit.xy),altitude)*
              planeShade(aircraftMap,hit,n);
    vec3 beam=direct.rgb*(vis*nl)*(diffuse/pi+specular(n,v,f0,rough));
    vec3 shine=environment(reflect(-v,n),rough)*mix(f0,vec3(1.-rough),pow5(1.-nv));
    return beam+skyIrradiance*diffuse+shine;
}

// Rotated grid over a pixel. Only subpixel blades and thin grazing
// projections need spatial samples in addition to the angular filter.
vec2 subpixel(int i,int count) {
    if(count==1)return vec2(0.);
    if(count==4)return (vec2(i,(2*i+1-i/2)%4)+.5)*.25-.5;
    return (vec2(i,(8+5*i)%16)+.5)*.0625-.5;
}

// Accumulate the angle band visible up to a point on the chord. Measure
// azimuth from one known ray hit to keep the phase unwrapped on grazing rays.
float prefixExposure(vec3 p,vec3 d,float hand,Trace h,vec2 origin,float phase,
                     float cut,float travel,float pixel,float full) {
    if(cut<=min(h.depth.x,h.depth.y))return 0.;
    if(cut>=max(h.depth.x,h.depth.y))return full;
    vec3 q=p+d*cut;
    vec2 g=foilAt(craft.instruments.z,q.y,spanAt(craft.instruments.z).xy).xy;
    float a=phase+hand*atan(q.x*origin.y-q.z*origin.x,dot(q.xz,origin));
    vec2 sub=h.depth.x<h.depth.y?vec2(h.angle.x,a-g.x):vec2(a-g.y,h.angle.y);
    sub=clamp(sub,h.angle.xx,h.angle.yy);
    sub-=period*round((sub.x+sub.y)*(.5/period));
    return exposed(sub,travel,pixel);
}

// The colour boundary is a cylinder. Its two intersections split the
// visible angle into tip, inboard and tip intervals along the ray.
float yellowFraction(vec3 p,vec3 d,float hand,Trace h,float t,float pixel,
                     float travel,float angular) {
    float edge=craft.instruments.z;
    vec3 origin=p+h.depth.x*d;
    vec2 ends=vec2(length(origin.xz),length(p.xz+h.depth.y*d.xz));
    if(max(ends.x,ends.y)+pixel<edge)return 0.;
    vec2 point=p.xz+t*d.xz;
    float r=length(point);
    float slope=dot(point,d.xz)/max(.001,r);
    float span=abs(slope)*abs(h.depth.y-h.depth.x);
    span*=min(1.,travel/max(.00001,h.angle.y-h.angle.x));
    float ramp=clamp(.5+(r-edge)/max(.0001,length(vec2(pixel,span))),0.,1.);
    float a=dot(d.xz,d.xz),b=dot(p.xz,d.xz);
    float det=b*b-a*(dot(p.xz,p.xz)-edge*edge);
    float range=abs(h.depth.y-h.depth.x)*sqrt(a);
    if(det<=0.||range<pixel)return ramp;
    vec2 cuts=(vec2(-1.,1.)*sqrt(det)-b)/max(.00001,a);
    float phi=h.angle.x+foilAt(ends.x,origin.y,spanAt(ends.x).xy).y;
    float full=exposed(h.angle,travel,angular);
    float entry=prefixExposure(p,d,hand,h,origin.xz,phi,cuts.x,travel,angular,full);
    float exitOnly=prefixExposure(p,d,hand,h,origin.xz,phi,cuts.y,travel,angular,full);
    float amount=1.+(entry-exitOnly)/max(.00001,full);
    return mix(ramp,clamp(amount,0.,1.),smoothstep(1.,3.,range/pixel));
}

void main(){
    float hand=sign(float(material));
    vec3 u=localPos-vec3(0.,hubY(hand),0.);
    vec3 v=normalize(transpose(bodyAxes())*relative);
    vec3 dx=dFdx(v),dy=dFdy(v);
    float range=length(relative);
    float pixel=range*max(length(dx),length(dy));
    float chord=pixel/max(.19,abs(v.y));
    int count=pixel>.10?16:(chord>.055?4:1);
    float stepSize=pixel*inversesqrt(float(count));
    float travel=max(.00001,shutterAngle());
    float covered=0.,open=0.,depth=0.,tip=0.,time=0.;
    vec3 position=vec3(0.);
    bool farRow=abs(material)==2;
    for(int i=0;i<count;i++){
        vec2 shift=subpixel(i,count);
        vec3 delta=shift.x*dx+shift.y*dy;
        vec3 p=u+range*delta,d=v+delta;
        float first=-min(.25,2.*pixel);
        float r=max(.25,length(p.xz));
        float oblique=length(d.xz)/max(.25,abs(d.y));
        float slope=dot(p.xz,vec2(-d.z,d.x))/(r*max(.25,abs(d.y)));
        float footprint=max(.00001,stepSize*sqrt(1.+slope*slope)/r);
        Trace h=sweepBlade(p,d,hand,travel+footprint,first);
        float alpha=exposed(h.angle,travel,footprint);
        float front=0.;
        if(farRow&&(alpha>0.||count>1)){
            vec3 other=p+vec3(0.,hubY(hand)-hubY(-hand),0.);
            Trace nearTrace=sweepBlade(other,d,-hand,travel+footprint,-range);
            front=exposed(nearTrace.angle,travel,footprint);
            if(front>0.){
                float both=overlap(h.angle,nearTrace.angle,length(vec2(travel,footprint)));
                alpha=clamp(alpha-both,0.,1.-front);
            }
        }
        open+=1.-front;
        if(alpha<=.00001)continue;
        vec2 mean=meanHit(h,travel);
        float t=mean.x;
        time+=alpha*mean.y;
        position+=alpha*(p+d*t);
        float spread=stepSize*sqrt(max(1.,1.+oblique*oblique-slope*slope));
        tip+=alpha*yellowFraction(p,d,hand,h,t,spread,travel,footprint);
        depth+=alpha*t;
        covered+=alpha;
    }
    if(covered<=.00001)discard;
    depth/=covered;
    tip/=covered;
    time/=covered;
    float alpha=min(1.,covered/max(.00001,open));
    vec3 q=position/covered;
    float z=1./gl_FragCoord.w+depth*dot(bodyAxes()*v,lens.forward.xyz);
    gl_FragDepth=min(gl_FragCoord.z,lens.forward.w/max(.0001,z));
#ifdef ROTOR_MASK
    color=vec4(hand>0.?1.:0.,hand<0.?1.:0.,tip,alpha);
    if(craft.controls.w>0.)color.rgb=propNormal(q,v,hand,time)*.5+.5;
#else
    color=vec4(propRadiance(q,v,hand,tip,time),alpha);
#endif
}
