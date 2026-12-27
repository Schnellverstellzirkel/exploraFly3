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

struct Irradiance { vec3 sky; vec3 solar; vec3 bounce; float clearSky; };
Irradiance illumination(vec3 p) {
    float z=grid.eye.z+p.z+dropAt(p.xy);
    float clearSky;
    vec3 sky=cloudAmbient(p.xy,z,clearSky);
    float lit=airLight(occlusion,gridPoint(grid,p.xy),z)*cloudLight(p.xy,z);
    vec3 beam=lit*direct.rgb;
    vec3 bounce=vec3(.062,.076,.034)*(sky+beam*(max(0.,sun.z)*invPi));
    return Irradiance(sky,beam,bounce,clearSky);
}
vec4 aerial(vec3 relative,vec3 light,float reciprocalDepth,vec2 screen) {
    float d=length(relative);
    float hit=d;
    vec2 uv=screen*pixel.xy;
    light=travel(scatter,through,uv,d,light);
    cloudView(uv,relative/max(.0001,d),light,hit);
    return vec4(light,min(65000.,hit/max(.0001,d*reciprocalDepth)));
}
