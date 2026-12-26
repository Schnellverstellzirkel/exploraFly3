#version 460
#extension GL_GOOGLE_include_directive : require
#include "villages.glsl"
layout(std430,binding=1) readonly buffer Mesh { uvec4 corners[]; };
struct Instance { vec4 origin; uvec4 info; };
layout(std430,binding=2) readonly buffer Instances { Instance houses[]; };
layout(location=0) out vec4 localPos;
layout(location=1) out vec3 relative;
layout(location=2) flat out uvec4 info;
layout(location=3) flat out uint rule;
void main(){
    Instance house=houses[gl_InstanceIndex];
    info=house.info;
    uvec4 data=corners[gl_VertexIndex];
    rule=data.x;
    if((rule&15u)==STRUCTURE){
        vec3 p=vec3(unpackSnorm2x16(data.y)*64.,uintBitsToFloat(data.w));
        bool instanced=(house.info.z&255u)==PROP;
        vec3 worldP=p;
        if(instanced){
            worldP.z+=p.x*house.origin.w;
            worldP.xy=villageAxes(house.info.x)*worldP.xy;
        }
        info=uvec4(instanced?house.info.x:0x7fffu,data.z,instanced?PROP:0u,0u);
        localPos=vec4(p,unpackUnorm4x8(data.z).w);
        relative=house.origin.xyz+worldP;
        gl_ClipDistance[0]=grid.eye.z+relative.z;
        relative.z-=dropAt(relative.xy);
        gl_Position=project(lens,relative);
        return;
    }
    vec4 m=villageMeasures(info.y);
    uint part=(rule>>8)&15u;
    uint use=info.z&15u;
    vec4 seat=villageFooting(house.origin.w);
    uint treads=1u+(floatBitsToUint(house.origin.w)>>29);
    float crossSlope=0.;
    if((part==1u && !hasChimney(use,m)) || (part==2u && !hasAwning(use,m,seat.y)) ||
        (part>=3u && (!hasLanding(use,m)||part>treads+3u))){
        gl_Position=vec4(0.,0.,0.,-1.);
        gl_ClipDistance[0]=-1.;
        return;
    }
    vec4 w=unpackSnorm4x8(data.y);
    vec3 delta=vec3(unpackSnorm2x16(data.z)*8.,uintBitsToFloat(data.w));
    if((rule&4096u)!=0u){
        // Retract fine trim below its sampling limit before dropping the draw.
        float d=dot(lens.forward.xyz,house.origin.xyz)*pixelScale.z;
        float scale=trimScale(d);
        if(part==2u && delta.z>2.1)delta.z-=.18*(.32-delta.y);
        if(part>=4u){
            float number=float(part-3u),count=float(treads);
            float ratio=number/count;
            delta.y=-1.05-1.392*(number-step(-.5,delta.y))/count;
            if(w.z>=0.)delta.z=seat.y+ratio*(sign(delta.x)*seat.w-seat.z);
            crossSlope=ratio*seat.w/.715;
        }else if(part>=2u && w.z>=0.)delta.z+=seat.y-.175;
        if(part>=2u)delta.y=mix(.36,delta.y,scale);
        if(part==1u)delta.z-=(1.-scale)*.3;
    }
    vec2 xy=w.xy*m.xy+delta.xy;
    float z=(w.z<0.?-seat.x:dot(m.zw,w.zw))+delta.z;
    // The wall end follows the roof, with the top edge inside the deck.
    if((rule&15u)<=GABLE && w.z>0.)z=m.z+m.w*(1.-abs(xy.y)/m.y)-.07;
    localPos=vec4(xy,z,part>=4u?crossSlope:seat.y);
    relative=house.origin.xyz+vec3(villageAxes(info.x)*xy,z);
    relative.z-=dropAt(relative.xy);
    gl_ClipDistance[0]=grid.eye.z+house.origin.z+z;
    gl_Position=project(lens,relative);
}
