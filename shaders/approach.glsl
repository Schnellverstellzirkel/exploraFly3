#include "view.glsl"

layout(binding=0,std140) uniform Sample {
    Lens lens;
    vec4 observer; // runway frame, seconds
    vec4 bodyX,bodyY,bodyZ; // camera position in cabin space in W
    vec4 sunlight; // w = optical path passes through the cabin
    vec4 rotor; // centre angle, rad per focal length X/Y, exposure sweep (rad)
    vec4 solarPlane;
    vec4 pageU,pageV,tile;
    vec4 nearBounds,coverBounds;
};

vec3 pilot(){
    return vec3(bodyX.w,bodyY.w,bodyZ.w);
}

mat3 cabinAxes(){
    return mat3(bodyX.xyz,bodyY.xyz,bodyZ.xyz);
}

const float sceneScale=1./12.;
const float skinCoverage=2.;
