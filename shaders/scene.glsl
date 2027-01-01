#define FLY_SCENE 1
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
    vec4 standBeam;
    vec4 tiltHorizon,tiltFirst,tiltSlope,tiltSecond;
    vec4 tiltRadial,tiltBend,tiltQuad;
    vec4 pilotHead,pilotHeadShift,pilotChest,pilotTrunkShift,pilotEyes;
    vec4 forestBed,bedX,bedY;
    uvec4 jointPages[4];
    vec4 ridgeRight,ridgeUp,ridgeCentre[2],ridgeOffset[2];
    uvec4 ridgeSlabs[2];
};

// E_sky/pi. Reflect the sun's vertical plane across itself to eliminate all
// sine terms. Horizontal receivers retain the exact radiometric scale.
vec3 incidentSky(vec3 n,vec3 horizontal,float clearSky) {
    float x=dot(n.xy,vec2(tiltHorizon.w,tiltFirst.w));
    float z2=n.z*n.z,side=max(0.,1.-z2);
    vec3 correction=(tiltHorizon.rgb+tiltRadial.rgb*z2)*side
                   +(tiltFirst.rgb+(tiltSlope.rgb+tiltBend.rgb*z2)*n.z)*x
                   +(tiltSecond.rgb+tiltQuad.rgb*z2)*(2.*x*x-side);
    return max(vec3(0.),(.5+.5*n.z)*horizontal+clearSky*correction);
}

// Aircraft visibility already includes the projected area of the sky.
// Recover the mean across the visible hemisphere before applying that weight.
vec3 meanSky(vec3 n,vec3 horizontal,float clearSky) {
    return incidentSky(n,horizontal,clearSky)/max(.001,.5+.5*n.z);
}

const int FJORD=0, OLDEN=1, SKYE=2, DUNES=3, CANYON=4, TUNDRA=5;
int regionAt(vec2 cell) {
    uvec2 tile=uvec2(clamp(floor(cell*(1./4096.)),0.,3.));
    return int((regions[tile.y]>>(8u*tile.x))&255u);
}
