// The depth image includes the displaced walls. Use the same exposure
// chart and the range of the finest patch as the geometry pass. A facet
// can face downward, so a height gradient is insufficient here.
#include "measured_plane.glsl"
struct RockSample {
    ivec2 pixel;
    ivec2 size;
    Lens camera;
    float z;
    vec3 ray;
};

float jointWeight(vec2 cell) {
    uvec2 p=uvec2(ivec2(floor(cell*.5)));
    if(any(greaterThanEqual(p,uvec2(8192))))return 0.;
    uint tile=jointPages[p.y>>11u][p.x>>11u];
    if(tile==0u)return 0.;
    p&=2047u;
    uint page=gradeWords[tile+(p.y>>3u)*256u+(p.x>>3u)];
    if(page==0u)return 0.;
    vec4 w=unpackUnorm4x8(gradeWords[page+(p.y&7u)*8u+(p.x&7u)]);
    vec2 f=fract(cell*.5);
    vec2 v=mix(w.xy,w.zw,f.y);
    return mix(v.x,v.y,f.x);
}
float jointFacet(RockSample s,vec2 cell,float h,inout vec4 host) {
#ifdef PANORAMA
    const float lower=96.;
#else
    const float lower=168.;
#endif
    float range=2.5*clamp(.125*float(s.size.y)/s.camera.up.w,lower,2048.);
    float d=s.camera.forward.w/(s.z*dot(s.camera.forward.xyz,s.ray));
    if(d>=.71*range || h<12.)return 0.;
    float gain=jointWeight(cell)*(1.-smoothstep(.53,.71,d/range));
    if(gain<=0.)return 0.;
    vec3 n=measuredPlane(depthTex,s.pixel,s.size,s.camera,s.z,s.ray);
    // Slip is already encoded in the drawn surface. Use exposure to
    // retire the smooth prior, without damping the physical angle twice.
    float w=smoothstep(.02,.48,gain);
    host=vec4(normalize(mix(host.xyz,n,w)),mix(host.w,1.,w));
    return w;
}
