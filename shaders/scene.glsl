#include "view.glsl"
#include "grid.glsl"
layout(std140,binding=0) uniform SceneBlock {
    Lens lens;
    vec4 sun,direct,ambient;
    GridFrame grid;
    vec4 options;
    vec4 sweep;
    Lens mirrorLens;
    vec4 waterBands[4];
    vec4 waterPhase[4];
    vec4 wingCentre,lightX,lightY;
    vec4 weather;
    uvec4 regions;
    vec4 breeze; // m/s at 10m, cumulative displacement XY modulo 256m
    vec4 cloudBeam,cloudDiffuse;
    vec4 groveCentre,groveX,groveY;
};

const int FJORD=0, OLDEN=1, SKYE=2, DUNES=3, CANYON=4, TUNDRA=5;
int regionAt(vec2 cell) {
    uvec2 tile=uvec2(clamp(floor(cell*(1./4096.)),0.,3.));
    return int((regions[tile.y]>>(8u*tile.x))&255u);
}
