// Vertex-stage low-frequency illumination for the opaque cabin only.
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 5
#include "cloudlight.glsl"
layout(binding=3) uniform sampler2D occlusion;
layout(location=6) out vec4 exteriorFlux;
layout(location=7) flat out float terrainGate;
layout(location=8) out float skyOpening;

// A cabin lives inside a 2.25 m sphere in aircraft coordinates. Shear
// its projection into the terrain-shadow lattice. Decode every touched
// lattice corner, covering 1, 2 or 4 bilinear patches on a 10 m grid.
vec2 intervalAt(vec2 patchOrigin) {
    vec2 uv=(patchOrigin+1.)*grid.anchor.zw;
    uvec4 q=floatBitsToUint(textureGather(occlusion,uv,0));
    vec4 c,r;
    decodeShadowBounds(q,c,r);
    vec4 low=c-r,high=c+r;
    return vec2(min(min(low.x,low.y),min(low.z,low.w)),
                max(max(high.x,high.y),max(high.z,high.w)));
}
vec2 boundsUnion(vec2 a,vec2 b) {
    return vec2(min(a.x,b.x),max(a.y,b.y));
}
float terrainProof() {
    const float radius=2.25;
    vec2 cell=gridPoint(grid,craft.origin.xy);
    float margin=radius/grid.eye.w+.02;
    vec2 end=vec2(textureSize(occlusion,0))-2.5;
    if(any(lessThan(cell,vec2(1.5+margin))) || any(greaterThan(cell,end-margin)))return -1.;
    vec2 p=sweep.x>0.?cell.yx:cell;
    p.y-=sweep.z*((p.x-sweep.w)*sweep.y);
    vec2 halfSpan=margin*vec2(1.,sqrt(1.+sweep.z*sweep.z));
    if(halfSpan.y>.499)return -1.;
    if(sweep.x>0.){p=p.yx;halfSpan=halfSpan.yx;}
    vec2 a=floor(p-halfSpan),b=floor(p+halfSpan);
    vec2 e=intervalAt(a);
    if(b.x>a.x)e=boundsUnion(e,intervalAt(vec2(b.x,a.y)));
    if(b.y>a.y)e=boundsUnion(e,intervalAt(vec2(a.x,b.y)));
    if(b.x>a.x&&b.y>a.y)e=boundsUnion(e,intervalAt(b));
    float z=grid.eye.z+craft.origin.z;
    return z-radius>=e.y?1.:z+radius<=e.x?0.:-1.;
}

void cockpitIrradiance(vec3 offset) {
    float z=grid.eye.z+offset.z;
    exteriorFlux=vec4(cloudAmbient(offset.xy,z,skyOpening),cloudLight(offset.xy,z));
    terrainGate=terrainProof();
}
