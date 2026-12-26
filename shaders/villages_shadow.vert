#version 460
#extension GL_GOOGLE_include_directive : require
#include "villages.glsl"

struct Instance { vec4 origin; uvec4 info; };
layout(std430,binding=2) readonly buffer Instances { Instance houses[]; };
layout(location=0) flat out vec3 base;
layout(location=1) flat out uvec4 info;
layout(location=2) flat out vec2 slope;
layout(location=3) flat out vec2 bounds;
void main(){
    Instance house=houses[gl_InstanceIndex];
    info=house.info;
    base=house.origin.xyz;
    vec4 m=villageMeasures(info.y);
    mat2 axes=villageAxes(info.x);
    slope=-transpose(axes)*sun.xy/max(sun.z,.025);
    if((info.z&255u)==255u){
        base+=vec3(unpackSnorm2x16(info.w)*64.,house.origin.w);
        vec2 shift=slope*(.5*min(18.+m.z*.5,72./max(.001,length(slope))));
        vec2 radius=m.xy+abs(shift)+vec2(1.6);
        vec2 xy=shift+radius*(vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.);
        float z=(gl_VertexIndex&4)==0?-18.:m.z*.5;
        bounds=vec2(18.,m.z*.5);
        vec3 relative=base+vec3(axes*xy,z);
        relative.z-=dropAt(relative.xy);
        gl_Position=project(lens,relative);
        return;
    }
    // A convex proxy bounds potential receivers on the actual local terrain.
    // Back faces are sufficient even for a camera inside the volume.
    float h=m.z+m.w;
    vec2 grade=transpose(axes)*unpackSnorm4x8(info.z).zw;
    float gradeMax=dot(abs(grade),m.xy);
    float along=max(.001,1.+dot(grade,slope));
    float pixel=pixelScale.z*max(0.,dot(lens.forward.xyz,base));
    float margin=.26+min(3.,pixel);
    float pad=margin+float((info.w>>16)&255u)*.125;
    float shiftLength=(h+gradeMax+pad)/along;
    float extent=max(.001,length(slope));
    if(shiftLength*extent>16.){
        pad=margin+float(info.w>>24)*.5;
        shiftLength=(h+gradeMax+pad)/along;
    }
    vec2 shift=slope*(.5*min(shiftLength,72./extent));
    vec2 radii=m.xy+abs(shift)+vec2(2.6);
    vec2 xy=shift+radii*(vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.);
    float z=dot(grade,xy)+((gl_VertexIndex&4)==0?-pad:pad);
    bounds=vec2(gradeMax+pad+abs(dot(grade,shift))*2.,h);
    vec3 relative=base+vec3(axes*xy,z);
    relative.z-=dropAt(relative.xy);
    gl_Position=project(lens,relative);
}
