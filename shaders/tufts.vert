#version 460
#extension GL_GOOGLE_include_directive : require
#include "tufts.glsl"
layout(location=0) out vec3 shade;

void main(){
    Tiller plant=heads[gl_InstanceIndex];
    vec4 crown=unpackSnorm4x8(plant.payload.x);
    vec4 force=unpackSnorm4x8(plant.payload.y);
    vec4 lit=vec4(unpackHalf2x16(plant.payload.z),unpackHalf2x16(plant.payload.w));
    bool flowering=force.z<0.;
    force.z=abs(force.z);
    float natural=.0032+.0008*force.w;
    float pitch=max(0.,dot(plant.root.xyz,lens.forward.xyz))*limits.z;
    float width=min(.032,sqrt(natural*natural+2.25*pitch*pitch));
    if(gl_VertexIndex>=28){
        // Wedge of projected occlusion anchored on the bearing triangle.
        vec3 n=vec3(crown.zw,sqrt(max(.1,1.-dot(crown.zw,crown.zw))));
        float nl=max(.24,dot(n,sun.xyz));
        float h=plant.root.w;
        // Only the exposed height casts beyond the underlying canopy.
        float excess=max(.018,h-.073);
        vec2 ray=.55*excess*force.xy-.70*excess*(n.z/nl)*sun.xy;
        float len=length(ray);
        vec2 along=len>1.e-6?ray/len:vec2(1.,0.);
        vec2 across=vec2(-along.y,along.x);
        float b=.028*h+.80*sqrt(natural*width);
        float a=b+min(len,.33);
        vec2 point=gl_VertexIndex==30?along*a:
                   across*((gl_VertexIndex==28?-b:b)*force.z)-along*.003;
        gl_Position=project(lens,plant.root.xyz+vec3(point,-dot(n.xy,point)/n.z+.001));
        float strength=(.12+.66*lit.w)*sqrt(natural/width);
        shade=lit.rgb*(1.-strength*(gl_VertexIndex==30?.15:1.));
        return;
    }
    int leaf=gl_VertexIndex/7,corner=gl_VertexIndex%7;
    // Alternating leaf planes. The younger centre pair stands erect, the
    // older leaves arch outwards. A two-tangent curve keeps the root fixed.
    const vec2 emergence[4]=vec2[](vec2(.96,.28),vec2(-1.,0.),vec2(.52,-.85),vec2(-.33,.94));
    const float flare[4]=float[](.50,.91,1.32,1.73);
    const float ages[4]=float[](1.,.95,.84,.71);
    vec2 radial=mat2(crown.xy,vec2(-crown.y,crown.x))*emergence[leaf];
    float twist=fract(dot(crown.xy+force.w,vec2(6.34,4.157))+float(leaf)*1.48)-.5;
    radial=normalize(radial+.64*twist*vec2(-radial.y,radial.x));
    float age=ages[leaf]*(1.+twist*.18);
    float h=plant.root.w*age;
    bool stalk=flowering&&leaf==0;
    float u=float(corner>>1)*(1./3.);
    if(stalk){
        u=corner==6?1.:corner>=4?.79:corner>=2?.65:0.;
        h=min(.40,.092+1.51*plant.root.w);
        natural=corner>=4?.0058:.0018;
        width=min(.021,sqrt(natural*natural+.81*pitch*pitch));
    }
    vec3 first=normalize(vec3((.25*crown.zw)+(.025+.14*force.w)*radial,1.));
    vec3 last=normalize(vec3((.25*crown.zw)+radial*flare[leaf]+force.xy,
                             age*3.1-2.52+.47*force.w));
    if(stalk)last=normalize(vec3(.35*radial+force.xy,1.));
    vec3 tangent=mix(first,last,u);
    vec3 centre=plant.root.xyz+h*u*mix(first,last,.5*u);
    centre.z-=.004*(1.-u);
    vec3 side=vec3(vec2(-radial.y,radial.x)+twist*u*radial,0.);
    tangent=normalize(tangent);
    side=normalize(side-tangent*dot(side,tangent));
    float signEdge=corner==6?0.:(corner&1)==0?-1.:1.;
    vec3 point=centre+side*(.5*width*signEdge*force.z*(1.-.24*u));
    vec3 normal=normalize(cross(side,tangent));
    float nl=dot(normal,sun.xyz);
    float light=abs(nl);
    float transmission=dot(normal,point)*nl>0.?1.:0.;
    float beam=mix(1.,.53+light,lit.w);
    vec3 tint=mix(vec3(1.),vec3(.86,1.08,.76),transmission*lit.w);
    float canopy=.52+1.23*u;
    vec3 lamina=tint*(canopy*beam*(1.+.20*force.w));
    if(stalk)lamina=mix(lamina,vec3(1.57,1.24,1.03),smoothstep(.66,.8,u));
    shade=lit.rgb*mix(vec3(1.),lamina,sqrt(natural/width));
    gl_Position=project(lens,point);
}
