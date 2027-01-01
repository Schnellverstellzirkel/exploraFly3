// The depth image includes the displaced walls. Use the same exposure
// chart and the range of the finest patch as the geometry pass. A facet
// can face downward, so a height gradient is insufficient here.
#include "measured_plane.glsl"
#define JOINT_BINDING 37
#include "shear.glsl"
struct RockSample {
    ivec2 pixel;
    ivec2 size;
    Lens camera;
    float z;
    vec3 ray;
    float density;
};

#include "joint_support.glsl"
// The forward deformation is triangular in the two geological charts.
// Unwind it in reverse order. A covector transported with the transpose
// of that inverse can describe an undercut without an "up" assumption.
// The three bands lose slope as their spacing becomes subpixel.
vec4 shearGradient(float a,float z,int k,float radius) {
    vec2 t=slipPhase(a,z,k);
    const vec3 scale=vec3(1.,5.17,26.87);
    const vec3 gain=vec3(1.04,.214,.061);
    vec3 width=radius*scale;
    vec3 keep=1.-smoothstep(vec3(.35),vec3(1.65),width);
    vec4 lo=slipTexel(t,k);
    vec4 mid=slipTexel(t*scale.y,k);
    vec4 hi=slipTexel(t*scale.z,k);
    float d=dot(gain,vec3(lo.x,mid.x,hi.x));
    vec3 g=mat3(lo.yzw,mid.yzw,hi.yzw)*(gain*scale*keep);
    return vec4(d,k==0 ? vec2(g.x-.616*g.y,slipU.z*g.x+.787*g.y):
                         vec2(g.x-.433854129*g.y,slipV.z*g.x+.898794046*g.y),g.z);
}

// Recover the host point before reconstructing its tangent. Sampling at
// the displaced position can move a ledge onto an unrelated slope.
vec2 slipChart(vec3 point,float h,float radius,float gain,out vec3 du,out vec3 dv) {
    vec2 anchor=mod(grid.anchor.xy,4096.)-2048.;
    vec2 xy=anchor*grid.eye.w+grid.eye.xy+point.xy;
    float u=dot(rockU,xy),v=dot(rockV,xy);
    vec4 a=gain*shearGradient(v,h,1,radius);
    vec4 b=gain*shearGradient(u-a.x,h,0,radius);
    du=vec3(rockU-rockV*a.y,-a.z);
    dv=vec3(rockV,-b.z)-b.y*du;
    return gridPoint(grid,point.xy-dualU*a.x-dualV*b.x);
}

// The survey lives in horizontal coordinates. Pull a display pixel back
// through the tangent plane and restrict its covariance to east/north.
// Filter the surveyed slope difference in both directions.
vec4 gradeEstimate(vec2 index,vec3 n,vec3 ray,vec3 forward,float pitch) {
    if(pitch>=15.)return vec4(n,0.);
    vec4 fine=subfacet(index,n,0.);
    if(pitch<=.5||fine.w==0.)return fine;
    float c=dot(n,ray);
    float axial=dot(forward,ray);
    vec2 l=c*forward.xy-dot(forward,n)*ray.xy;
    vec2 v=ray.xy;
    vec2 diag=vec2(c*c)+v*(v-2.*c*n.xy)-l*l;
    float off=v.x*v.y-c*dot(v,n.yx)-l.x*l.y;
    // Invert I + C / 120 + max(0, trace(C) / 480 - 1/40) I.
    // C is the projected covariance above a half-pixel support in metres.
    float scale=(pitch*pitch-.25)*axial*axial*(1./120.)/max(.18*.18,c*c);
    float iso=1.+max(0.,scale*(diag.x+diag.y)*.25-1./40.);
    vec2 a=iso+diag*scale;
    float b=off*scale;
    float w=(1.-smoothstep(8.,15.,pitch))/(a.x*a.y-b*b);
    vec2 stepXY=fine.xy*n.z-n.xy*fine.z;
    vec2 correction=w*(a.yx*stepXY-b*stepXY.yx);
    // Homogeneous gradient coordinates avoid dividing by either rise.
    // A vertical, quantized normal has no finite slope in this chart.
    float retain=.5*w*(a.x+a.y);
    vec3 estimate=n*fine.z+vec3(correction,0.);
    if(min(n.z,fine.z)<.02)estimate=mix(n,fine.xyz,retain);
    return vec4(normalize(estimate),fine.w*retain);
}

float jointFacet(RockSample s,vec3 point,vec2 cell,float h,float pitch,vec3 broad,
                 out vec4 host,out vec3 plane) {
    // All passes carry the actual patch selection from the depth draw.
    float range=2.5*s.density;
    float d=s.camera.forward.w/(s.z*dot(s.camera.forward.xyz,s.ray));
    vec2 index=cell;
    float gain=0.;
    vec3 du=vec3(0.),dv=vec3(0.);
    if(d<.71*range && h>=12.){
        gain=jointWeight(cell)*(1.-smoothstep(.53,.71,d/range));
        if(gain>0.){
            float radius=pitch*inversesqrt(max(.20,-dot(s.ray,broad)));
            index=slipChart(point,h,radius,gain,du,dv);
        }
    }
    host=gradeEstimate(index,broad,s.ray,s.camera.forward.xyz,pitch);
    plane=host.xyz;
    if(gain<=0.)return 0.;
    vec3 geometric=measuredPlane(depthTex,s.pixel,s.size,s.camera,s.z,s.ray);
    plane=geometric;
    vec3 base=host.xyz;
    vec3 tangent=normalize(du*dot(dualU,base.xy)+dv*dot(dualV,base.xy)+vec3(0.,0.,base.z));
    // Keep silhouettes and independently visible strata on the visible
    // side of the drawn surface. Interior lighting sees the smooth field.
    float reliable=smoothstep(-.075,.20,-dot(tangent,s.ray));
    // A unit normal can select a triplanar axis within 54.74 degrees.
    // On fully displaced faces allow another 22.5 degrees to the triangle,
    // so even the worst dominant projection has nonzero support.
    float cosAngle=dot(geometric,tangent);
    vec3 transverse=tangent-geometric*cosAngle;
    float blend=.93*reliable;
    float scale=blend/max(.02,1.-blend*(1.-cosAngle));
    float cone=.41421356*inversesqrt(max(1.e-6,dot(transverse,transverse)));
    vec3 n=normalize(geometric+min(scale,cone)*transverse);
    // Slip is already encoded in the drawn surface. Use exposure to
    // retire the smooth prior, without damping the physical angle twice.
    float w=smoothstep(.02,.48,gain);
    host=vec4(normalize(mix(host.xyz,n,w)),mix(host.w,1.,w));
    return w;
}
