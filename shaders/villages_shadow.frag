#version 460
#extension GL_GOOGLE_include_directive : require
#include "villages.glsl"
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 4
#include "cloudlight.glsl"
#include "mist.glsl"

layout(binding=1) uniform sampler2D groundZ;
layout(binding=3) uniform sampler2D occlusion;
layout(binding=5) uniform sampler3D scatter;
layout(binding=7) uniform sampler2D cloudLayer;
layout(location=0) flat in vec3 base;
layout(location=1) flat in uvec4 info;
layout(location=2) flat in vec2 slope;
layout(location=3) flat in vec2 bounds;
layout(location=0) out vec4 color;
float sat(float v){return clamp(v,0.,1.);}

#include "villages_sun.glsl"

void main(){
    vec2 uv=gl_FragCoord.xy*pixelScale.xy;
    vec2 ndc=uv*2.-1.+lens.offset.xy;
    vec3 ray=lens.forward.xyz+lens.right.xyz*(ndc.x*lens.right.w)
                               -lens.up.xyz*(ndc.y*lens.up.w);
    float depth=texelFetch(groundZ,ivec2(gl_FragCoord.xy),0).r;
    float axial=lens.forward.w/max(1e-8,depth);
    bool deck=(info.z&255u)==255u;
    if(deck){
        float invLen=inversesqrt(dot(ray,ray));
        axial=min(axial,seaHit(grid.eye.z,ray*invLen)*invLen);
    }
    vec3 relative=ray*axial;
    vec3 normal=cross(dFdy(relative),dFdx(relative));
    relative.z+=dropAt(relative.xy);
    vec3 p=relative-base;
    if(p.z < -bounds.x || p.z>bounds.y || (!deck && (depth==0. || grid.eye.z+relative.z<0.)))discard;
    p.xy=transpose(villageAxes(info.x))*p.xy;
    vec4 m=villageMeasures(info.y);
    float reach=length(max(abs(p.xy)-m.xy,vec2(0.)));
    float aa=.5*axial*pixelScale.z+.035;
    float sunRadius=.00465*reach;
    float width=aa+sunRadius;
    float blocker=deck?deckGap(p,m,slope):houseGap(p,m,slope);
    float shadow=1.-smoothstep(-width,width,blocker);
    shadow*=smoothstep(.012,.065,sun.z)*(1.-smoothstep(61.,72.,reach));

    // Cosine-weighted hemisphere lost to an infinite vertical wall.
    // Limit the influence of a finite facade by its subtended angle.
    float gap=length(max(abs(p.xy)-m.xy+.29,vec2(0.)));
    float high=max(.1,m.z-p.z);
    float ao=.5*(1.-gap*inversesqrt(gap*gap+high*high))*(1.-smoothstep(.25,2.4,gap));
    if(deck){
        float clearance=max(0.,-p.z);
        vec2 d=max(abs(p.xy)-m.xy,vec2(0.));
        ao=.68*m.y*inversesqrt(m.y*m.y+clearance*clearance)*
           (1.-smoothstep(.15,.83+clearance*.39,length(d)));
    }
    if(shadow+ao<.002)discard;
    normal*=inversesqrt(max(dot(normal,normal),1e-18));
    float h=grid.eye.z+relative.z;
    vec2 cell=gridPoint(grid,relative.xy);
    vec3 directTerm=direct.rgb*(max(dot(normal,sun.xyz),0.)*.318309886*
        groundLight(occlusion,cell)*cloudLight(relative.xy,h));
    vec3 ambientTerm=cloudAmbient(relative.xy,h);
    const vec3 luma=vec3(.2126,.7152,.0722);
    float ratio=dot(luma,directTerm)/max(1e-7,dot(luma,directTerm+ambientTerm));
    // Keep in-scattered radiance intact. Alpha blending leaves HDR axial depth alone.
    float steps=textureSize(scatter,0).z;
    float z=(.5+(steps-1.)*sqrt(sat(length(relative)/volumeRange)))/steps;
    vec3 air=textureLod(scatter,vec3(uv,z),0.).rgb;
    float opacity=mix(ao,shadow,ratio);
    if(pixelScale.w>0. && weather.w>0. && max(grid.eye.z,h)>weather.z){
        vec4 cloud=textureLod(cloudLayer,uv,0.);
        if(cloud.z*length(relative)>cloud.w)opacity*=1.-cloud.z;
    }
    color=vec4(air,opacity);
}
