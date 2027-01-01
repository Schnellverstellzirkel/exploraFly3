#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "airfield_light.glsl"
#include "mesh_cloth.glsl"

layout(location=0) in vec3 worldPos;
layout(location=1) in vec3 worldRel;
layout(location=2) in vec3 worldNormal;
layout(location=3) in vec4 coords;
layout(location=4) flat in int part;
layout(location=0) out vec4 hdr;

void main(){
    float d=length(worldRel);
    vec3 n=normalize(worldNormal);
    vec3 v=-worldRel/max(.0001,d);
    float cover=meshCoverage(coords,n,v);
    float h=coords.z;
    // The projected sunlit fraction of round stock falls in backlight.
    float phase=max(0.,.5+.5*dot(v,sunlight.xyz));
    vec3 finish=h>2.65?vec3(.148,.157,.166):vec3(.062,.066,.071);
    vec3 wire=finish*(.60+1.12*phase*sqrt(phase));
    hdr=vec4(aerialPerspective(wire,-v,d),cover);
}
