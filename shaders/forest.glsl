#include "scene.glsl"
#include "pages.glsl"
layout(push_constant) uniform ForestBlock {PageEye eyeIndex;vec4 pixel;vec4 lod;vec4 meshLod;};

uint forestMix(uint seed) {
    uint z=seed*0x9e3779b1u;
    return z^(z>>16);
}
float forestNearJitter(uint seed) {
    return float(forestMix(seed)&255u)*(1./255.);
}
float forestFarJitter(uint seed) {
    return float((forestMix(seed)>>8)&255u)*(1./255.);
}
// Shared zoom-aware LOD limit and transition band for 3D boughs and impostors.
float forestLimit(uint seed) {
    return (meshLod.w+48.*forestNearJitter(seed))*lod.x;
}
float forestFadeStart(float limit) {
    return max(0.,limit-max(lod.z,limit*lod.y));
}
float forestFadeFactor(float d,float limit) {
    return smoothstep(forestFadeStart(limit),limit,d);
}
// Temporally jittered Interleaved Gradient Noise (Jimenez 2014).
// Deterministic when TAA is off (lod.w == 0), rotates across 64 low-discrepancy
// phases when TAA is active so cross-fade dithering resolves invisibly.
float forestDither(vec2 coord) {
    vec2 p=floor(coord)+5.588238*lod.w;
    return fract(52.9829189*fract(dot(p,vec2(0.06711056,0.00583715))));
}

#ifdef FOREST_VERTEX
layout(binding=1,std430) readonly buffer Trunks { uvec2 stems[]; };
layout(binding=2,std430) readonly buffer Batches { uvec2 groups[]; };

struct Stem { vec3 base; float height, extent; uint seed, kind; };
Stem rootAt(uint index,uint page) {
    uvec2 word=stems[index];
    ivec2 tile=ivec2(page&2047u,(page>>11)&2047u);
    vec2 xy=pageRelative(tile,word.x,eyeIndex);
    float h=float(word.y&65535u)*.0625-128.-grid.eye.z;
    uint z=word.x*0x7feb352du;
    z^=z>>16;
    z*=0x846ca68bu;
    z^=z>>16;
    uint height=(word.y>>16)&255u,extent=word.y>>24;
    uint kind=(z&255u)<(extent>height*2u?170u:65u)?2u:((z>>10)&1u);
    return Stem(vec3(xy,h),float(height)*(1./6.),float(extent)/32.,z,kind);
}
#else
#include "air.glsl"
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 4
#include "cloudlight.glsl"
#include "mist.glsl"
layout(binding=3) uniform sampler2D occlusion;
layout(binding=5) uniform sampler3D scatter;
layout(binding=6) uniform sampler3D through;
#define CLOUD_VIEW_BINDING 7
#include "cloudview.glsl"

vec4 forestLight(vec3 position,vec3 sunlit,vec3 skylit) {
    vec2 cell=gridPoint(grid,position.xy);
    float height=grid.eye.z+position.z+dropAt(position.xy);
    float lit=airLight(occlusion,cell,height)*cloudLight(position.xy,height);
    vec3 surface=direct.rgb*(lit*.318309886)*sunlit+cloudAmbient(position.xy,height)*skylit;
    vec2 uv=gl_FragCoord.xy*pixel.xy;
    float d=length(position);
    vec3 light=travel(scatter,through,uv,d,surface);
    float hit=d;
    cloudView(uv,position/d,light,hit);
    return vec4(light,min(65000.,hit*(dot(lens.forward.xyz,position)/d)));
}
#endif
