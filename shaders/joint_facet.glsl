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
    return vec4(d,k==0 ? vec2(g.x-.616*g.y,.052407779*g.x+.787*g.y):
                         vec2(g.x-.433854129*g.y,.140540835*g.x+.898794046*g.y),g.z);
}

vec3 transportedPlane(vec3 point,float h,vec3 prior,float radius,float gain) {
    vec2 anchor=mod(grid.anchor.xy,4096.)-2048.;
    vec2 xy=anchor*grid.eye.w+grid.eye.xy+point.xy;
    float u=dot(rockU,xy),v=dot(rockV,xy);
    vec4 a=gain*shearGradient(v,h,1,radius);
    vec4 b=gain*shearGradient(u-a.x,h,0,radius);
    vec3 du=vec3(rockU-rockV*a.y,-a.z);
    vec3 dv=vec3(rockV,-b.z)-b.y*du;
    vec2 index=gridPoint(grid,point.xy-dualU*a.x-dualV*b.x);
    vec3 low=terrainNormal(textureLod(climate,gridUv(grid,index),0.).rg);
    vec3 base=normalize(mix(prior,low,smoothstep(.15,.91,gain)));
    vec3 n=du*dot(dualU,base.xy)+dv*dot(dualV,base.xy)+vec3(0.,0.,base.z);
    return normalize(n);
}

float jointFacet(RockSample s,vec3 point,vec2 cell,float h,inout vec4 host,inout vec3 plane) {
    // A clipped frustum can exhaust its patch list and be reselected.
    // Always use the interval of the surface that produced the depth.
    float range=2.5*s.density;
    float d=s.camera.forward.w/(s.z*dot(s.camera.forward.xyz,s.ray));
    if(d>=.71*range || h<12.)return 0.;
    float gain=jointWeight(cell)*(1.-smoothstep(.53,.71,d/range));
    if(gain<=0.)return 0.;
    vec3 geometric=measuredPlane(depthTex,s.pixel,s.size,s.camera,s.z,s.ray);
    plane=geometric;
    float pitch=2.*d*s.camera.up.w/float(s.size.y);
    float footprint=pitch*inversesqrt(max(.20,-dot(s.ray,host.xyz)));
    vec3 tangent=transportedPlane(point,h,host.xyz,footprint,gain);
    // Keep silhouettes and independently visible strata on the visible
    // side of the drawn surface. Interior lighting sees the smooth field.
    float reliable=smoothstep(-.075,.20,-dot(tangent,s.ray));
    vec3 n=normalize(mix(geometric,tangent,.93*reliable));
    // Slip is already encoded in the drawn surface. Use exposure to
    // retire the smooth prior, without damping the physical angle twice.
    float w=smoothstep(.02,.48,gain);
    host=vec4(normalize(mix(host.xyz,n,w)),mix(host.w,1.,w));
    return w;
}
