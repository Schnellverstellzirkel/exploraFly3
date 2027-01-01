#include "branch_access.glsl"
layout(binding=36) uniform sampler2D branchMap;

float branchFilter(vec4 samples,vec2 w) {
    vec2 row=mix(samples.wx,samples.zy,w.x);
    return mix(row.x,row.y,w.y);
}

float branchTap(vec2 uv,vec2 size,float z) {
    vec4 depth=textureGather(branchMap,uv);
    vec4 blocked=smoothstep(vec4(.020/96.),vec4(.055/96.),depth-z);
    return branchFilter(blocked,fract(uv*size-.5));
}

// Project the actual visible point, including a leaf hanging over the
// ground. The projection axes are shared with the coarser grove pass.
float branchSunlight(vec3 p) {
    vec3 d=p-standBeam.xyz;
    vec2 uv=.5+(.5*standBeam.w)*vec2(dot(d,groveX.xyz),dot(d,groveY.xyz));
    float z=(32.+dot(d,sun.xyz))/96.;
    vec2 size=vec2(textureSize(branchMap,0));
    // The solar disc subtends about 0.53 degrees. Limit the separation
    // of a sparse quadrature as penumbrae grow on the forest floor.
    // Interpolate radii to avoid snapping at a gap between branches.
    vec4 radii=clamp((.00465*96.)*(textureGather(branchMap,uv)-z),.012,.052);
    float spread=branchFilter(radii,fract(uv*size-.5));
    vec2 o=(spread/32.)*vec2(.82,.38);
    float occ=branchTap(uv+o,size,z)+branchTap(uv-o,size,z);
    o=vec2(-o.y,o.x);
    occ+=branchTap(uv+o,size,z)+branchTap(uv-o,size,z);
    return 1.-(.945*.25)*occ;
}

float branchGround(vec3 p,float coarse) {
    float w=branchWeight(p);
    if(w==0.)return coarse;
    return mix(coarse,branchSunlight(p),w);
}

float branchFoliage(vec3 p) {
    float w=branchWeight(p);
    if(w==0.)return 1.;
    // The vertex stage already released the old self-visibility V by w.
    // Approximate (V*(1-w) + w*T) / (V*(1-w) + w) at V=.44 during handoff.
    return mix(1.,branchSunlight(p),w/(.44+.56*w));
}
