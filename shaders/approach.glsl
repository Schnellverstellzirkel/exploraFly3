#include "view.glsl"

layout(binding=0,std140) uniform Sample {
    Lens lens;
    vec4 observer; // runway frame, seconds
    vec4 bodyX,bodyY,bodyZ; // camera position in cabin space in W
    vec4 sunlight;
};

vec3 pilot(){
    return vec3(bodyX.w,bodyY.w,bodyZ.w);
}

mat3 cabinAxes(){
    return mat3(bodyX.xyz,bodyY.xyz,bodyZ.xyz);
}

const float sceneScale=1./12.;
