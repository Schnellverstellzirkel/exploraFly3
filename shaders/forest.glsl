#include "scene.glsl"
#include "pages.glsl"
layout(push_constant) uniform ForestBlock {PageEye eyeIndex;vec4 pixel;};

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
