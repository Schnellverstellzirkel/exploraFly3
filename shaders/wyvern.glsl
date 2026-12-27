#include "scene.glsl"
layout(push_constant) uniform Aircraft {
    vec4 origin,right,forward,up;
    vec4 controls,rotors,instruments,engine;
} craft;

mat3 bodyAxes(){return mat3(craft.right.xyz,craft.forward.xyz,craft.up.xyz);}
const int BODY=0,HOOD=1,WING=2,TAIL=3,FIN=4,FINLET=5,SPINNER=6,PROP=7,EXHAUST=8,
    TYRE=9,STEEL=10,DARK=11,PAINT=12,RAIL=13,BEACON=14,WINDSCREEN=15,GLASS=16,
    SEAT=17,CLOTHING=18,COMPLEXION=19,HAIR=20,PANEL=21,DIAL=22,INSTRUMENT=23,ROCKER=24,LIGHT=25,
    TEXTURE_PLATE=26,LEATHER=27,PLACARD=28,SCREWS=29,REFLECTOR=30,SEAT_FRAME=31,CORNEA=32,FRAME_RESIN=34;
