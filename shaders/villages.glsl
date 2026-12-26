#include "scene.glsl"

layout(push_constant) uniform VillageFrame { vec4 pixelScale; };
const uint HOME=0u,BARN=1u,CABIN=2u,STORE=3u,BOAT=4u;
const uint STYLE_NORWAY=0u,STYLE_SKYE=1u,STYLE_ICELAND=2u;
const uint PROP=254u,DECK=255u;
const uint SIDE=0u,GABLE=1u,TILES=2u,SOFFIT=3u,FASCIA=4u,BRICK=5u,
           CAP=6u,GUTTER=7u,TIMBER=8u,FOOTING=9u,STRUCTURE=10u,BOARDS=11u;
vec4 villageMeasures(uint q){
    return unpackUnorm4x8(q)*vec4(31.875,31.875,15.9375,15.9375);
}
mat2 villageAxes(uint q){
    vec2 u=unpackSnorm2x16(q);
    return mat2(u,vec2(-u.y,u.x));
}
bool hasChimney(uint use,vec4 m){
    return use==HOME || (use==CABIN && min(m.x,m.y)>2.7 && m.z>2.);
}
bool hasLanding(uint use,vec4 m){
    return (use==HOME || use==CABIN) && m.x>=2.64 && m.z>=1.97;
}
bool hasPorch(uint use,vec4 m){
    return hasLanding(use,m) && m.z>2.57;
}
float trimScale(float d){
    return 1.-smoothstep(.095,.21,d);
}
const vec2 stackAnchor=vec2(46,15)/127.;

// x is the skirt depth, y the door sill, z the full stair descent,
// w half the height change across the terminal tread.
vec4 villageFooting(float code){
    uint q=floatBitsToUint(code);
    float skirt=float((q>>24)&31u)*.25;
    return vec4(skirt*skirt,float(bitfieldExtract(int(q),0,10))*(1./128.),
                float((q>>10)&255u)*(1./128.),float(bitfieldExtract(int(q),18,6))*(1./64.));
}
bool hasAwning(uint use,vec4 m,float sill){
    return hasPorch(use,m)&&m.z-sill>2.36;
}
