#version 460
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "ecology.glsl"
#include "basins.glsl"
#include "fetch.glsl"

layout(binding=1) uniform sampler2DArray sea;
void main(){
    ivec2 ij=ivec2(gl_InstanceIndex%32,gl_InstanceIndex/32)*16+ivec2(gl_VertexIndex%17,gl_VertexIndex/17);
    float theta=-6.28318530718*float(ij.x&511)/512.;
    float t=float(ij.y)/192.;
    float dist=320.*t*t;
    vec2 p=dist*vec2(cos(theta),sin(theta));
    vec2 cell=gridPoint(grid,p);
    vec4 gain=waveGain(cell,basinAt(cell),false);
    float spacing=max(.025,3.33*t);
    float h=0.;
    for(int i=0;i<3;i++) {
        float lod=log2(spacing*128.*waterBands[i].z);
        if(lod>=5.)continue;
        float w=1.-smoothstep(3.,5.,lod);
        h+=w*gain[i]*textureLod(sea,vec3(waveUv(i,p),i),lod).x;
    }
    float fade=(1.-smoothstep(175.,310.,dist))*(1.-smoothstep(54.,128.,grid.eye.z));
    gl_Position=project(lens,vec3(p,h*fade-grid.eye.z-dropAt(p)));
}
