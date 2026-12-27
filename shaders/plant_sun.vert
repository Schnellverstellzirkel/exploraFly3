#version 460
#extension GL_GOOGLE_include_directive : require
#include "understorey.glsl"
#include "plant_geometry.glsl"
#define SUN_MAP_CAST
#include "plant_sun.glsl"
void main(){
    uvec4 item;
    vec4 lighting;
    mat3 pose;
    gl_Position=vec4(localBeam(plantPoint(item,lighting,pose)),1.);
}
