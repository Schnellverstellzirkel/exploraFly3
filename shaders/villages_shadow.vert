#version 460
#extension GL_GOOGLE_include_directive : require
#include "villages.glsl"

struct Instance { vec4 origin; uvec4 info; };
layout(std430,binding=2) readonly buffer Instances { Instance houses[]; };
layout(location=0) flat out vec3 base;
layout(location=1) flat out uvec4 info;
layout(location=2) flat out vec2 slope;
layout(location=3) flat out vec2 bounds;
layout(location=4) flat out vec3 footing;
layout(location=5) flat out vec3 fadeReachZ;
void main(){
    Instance house=houses[gl_InstanceIndex];
    info=house.info;
    base=house.origin.xyz;
    vec4 m=villageMeasures(info.y);
    footing=villageFooting(house.origin.w).yzw;
    mat2 axes=villageAxes(info.x);
    slope=-transpose(axes)*sun.xy/max(sun.z,.025);
    float pixel=pixelScale.z*max(0.,dot(lens.forward.xyz,base));
    if((info.z&255u)==255u){
        if(pixel>3.55){
            gl_Position=vec4(0.,0.,0.,-1.);
            return;
        }
        base+=vec3(unpackSnorm2x16(info.w)*64.,house.origin.w);
        float extent=length(slope);
        vec2 sHat=extent>1e-4?slope/extent:vec2(1.,0.);
        vec2 tHat=vec2(-sHat.y,sHat.x);
        float reachLen=min((18.+m.z*.5)*extent,72.);
        float rS=abs(sHat.x)*m.x+abs(sHat.y)*m.y+.5*reachLen+1.6;
        float rT=abs(tHat.x)*m.x+abs(tHat.y)*m.y+1.6;
        vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
        vec2 xy=sHat*(.5*reachLen+corner.x*rS)+tHat*(corner.y*rT);
        float z=(gl_VertexIndex&4)==0?-18.:m.z*.5;
        bounds=vec2(18.,m.z*.5);
        fadeReachZ=vec3(1.-smoothstep(2.6,3.5,pixel),72.,2.);
        vec3 relative=base+vec3(axes*xy,z);
        relative.z-=dropAt(relative.xy);
        gl_Position=project(lens,relative);
        return;
    }
    // A tight sun-aligned convex proxy bounds potential receivers on local terrain.
    // Back faces are sufficient even for a camera inside the volume.
    if(pixel>2.05){
        gl_Position=vec4(0.,0.,0.,-1.);
        return;
    }
    float h=m.z+m.w;
    vec2 grade=transpose(axes)*unpackSnorm4x8(info.z).zw;
    if((info.z&255u)==PROP)grade=vec2(house.origin.w,0.);
    vec2 rise=abs(grade)*m.xy;
    float gradeMax=rise.x+rise.y;
    float upper=m.z+rise.x+max(m.w,rise.y);
    float along=max(.001,1.+dot(grade,slope));
    float margin=.22+min(3.,pixel);
    float extent=max(.001,length(slope));
    float maxReach=mix(72.,22.,smoothstep(.35,1.85,pixel));
    float pad=margin,shiftLength=0.;
    const float bands[6]=float[6](10.,16.,24.,36.,52.,74.);
    for(int k=0;k<6;++k){
        float band=float((info.w>>(k*5))&31u)*(1./3.5);
        pad=margin+band*band;
        shiftLength=(upper+pad)/along;
        if(shiftLength*extent<bands[k]-1. || bands[k]>=maxReach+2.)break;
    }
    float reachLen=sun.z<=.012?0.:min(shiftLength*extent,maxReach);
    vec2 sHat=length(slope)>1e-4?slope/extent:vec2(1.,0.);
    vec2 tHat=vec2(-sHat.y,sHat.x);
    float rS=abs(sHat.x)*m.x+abs(sHat.y)*m.y+.5*reachLen+2.7;
    float rT=abs(tHat.x)*m.x+abs(tHat.y)*m.y+2.7;
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    vec2 xy=sHat*(.5*reachLen+corner.x*rS)+tHat*(corner.y*rT);
    float gS=dot(grade,sHat),gT=dot(grade,tHat);
    float gCenter=gS*(.5*reachLen);
    float gSpan=abs(gS)*rS+abs(gT)*rT;
    float zTop=min(gCenter+gSpan+pad,h+.25);
    float zBot=max(gCenter-gSpan-pad,-(grid.eye.z+base.z)-.25);
    if(zTop<=zBot){
        gl_Position=vec4(0.,0.,0.,-1.);
        return;
    }
    bool useFlat=(zTop-zBot)<2.*pad;
    float z=useFlat?((gl_VertexIndex&4)==0?zBot:zTop)
                   :(dot(grade,xy)+((gl_VertexIndex&4)==0?-pad:pad));
    // Conservative front-most reversed-Z of the proxy box rejects occluded volumes
    // behind foreground terrain ridges before analytic hull evaluation.
    vec2 wS=axes*sHat,wT=axes*tHat;
    float zMid=useFlat?.5*(zTop+zBot):gCenter;
    float rZ=useFlat?.5*(zTop-zBot):(gSpan+pad);
    vec3 cRel=base+vec3(wS*(.5*reachLen),zMid);
    cRel.z-=dropAt(cRel.xy);
    float halfF=abs(dot(lens.forward.xy,wS))*rS+abs(dot(lens.forward.xy,wT))*rT
               +abs(lens.forward.z)*rZ+1.;
    float minAxial=dot(lens.forward.xyz,cRel)-halfF;
    float zFront=minAxial>lens.forward.w?(lens.forward.w/minAxial):2.;
    bounds=vec2(gradeMax+pad+abs(gCenter)*2.,h);
    fadeReachZ=vec3(1.-smoothstep(1.25,2.0,pixel),maxReach,zFront);
    vec3 relative=base+vec3(axes*xy,z);
    relative.z-=dropAt(relative.xy);
    gl_Position=project(lens,relative);
}
