#version 460
#extension GL_GOOGLE_include_directive : require
#include "villages.glsl"
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 4
#include "cloudlight.glsl"
#include "cloudtransmission.glsl"
#include "mist.glsl"

layout(binding=1) uniform sampler2D groundZ;
layout(binding=3) uniform sampler2D occlusion;
layout(binding=5) uniform sampler3D scatter;
layout(binding=7) uniform sampler2D cloudLayer;
layout(location=0) flat in vec3 base;
layout(location=1) flat in uvec4 info;
layout(location=2) flat in vec2 slope;
layout(location=3) flat in vec2 bounds;
layout(location=4) flat in vec3 footing;
layout(location=5) flat in vec3 fadeReachZ;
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
    bool sea=false;
    if(deck){
        float invLen=inversesqrt(dot(ray,ray));
        float distance=seaHit(grid.eye.z,ray*invLen)*invLen;
        sea=distance<axial;
        axial=min(axial,distance);
    }
    vec3 relative=ray*axial;
    vec3 normal=cross(dFdy(relative),dFdx(relative));
    relative.z+=dropAt(relative.xy);
    vec3 p=relative-base;
    if(p.z < -bounds.x || p.z>bounds.y || (!deck && (depth==0. || depth<gl_FragCoord.z*.9999 || depth>fadeReachZ.z*1.0001 || grid.eye.z+relative.z<0.)))discard;
    p.xy=transpose(villageAxes(info.x))*p.xy;
    vec4 m=villageMeasures(info.y);
    float aa=.5*axial*pixelScale.z+.035;
    // A conservative segment bound rejects receivers behind an unrelated
    // shadow volume before doing the analytic hull and filter work.
    vec2 shift=slope*(.5*(bounds.y-p.z));
    vec2 ext=max(abs(p.xy)-m.xy,vec2(0.));
    float reach=length(ext);
    vec2 outside=abs(p.xy-shift)-abs(shift)-m.xy;
    float cushion=max(2.55,aa+.36);
    if(!deck && (max(outside.x,outside.y)>cushion || reach>fadeReachZ.y))discard;
    float sunRadius=.00465*reach;
    float width=aa+sunRadius;
    float blocker=deck?deckGap(p,m,slope):houseGap(p,m,slope);
    float porchAO=0.;
    if(!deck && (info.z&255u)!=PROP && hasLanding(info.z&15u,m)){
        float trim=trimScale(dot(lens.forward.xyz,base)*pixelScale.z);
        if(trim>.02 && abs(p.x)<4.+abs(slope.x)*(3.-p.z)){
            vec3 q=p+vec3(0.,m.y-.33+.69*trim,.075-footing.x);
            vec4 volume=vec4(1.26,.68*trim,.2,0.);
            blocker=min(blocker,deckGap(q,volume,slope));
            vec2 side=max(abs(q.xy)-volume.xy,vec2(0.));
            porchAO=.43*(1.-smoothstep(.0,.56,length(side)))*trim;
            // Project the stepped entrance as a sloping support. Shear
            // the local vertical axis to make the stair plane horizontal.
            vec3 stair=q+vec3(0.,1.392*trim,.5*footing.y);
            vec2 grade=vec2(footing.z/1.43,footing.y/(1.392*trim));
            stair.z-=dot(grade,stair.xy);
            float along=1.+dot(grade,slope);
            if(along>.03){
                float stairs=deckGap(stair,vec4(.71,.701*trim,.2,0.),slope/along);
                blocker=min(blocker,stairs);
            }
            vec2 edge=max(abs(stair.xy)-vec2(.71,.71*trim),vec2(0.));
            float support=.46*(1.-smoothstep(.0,.37,length(edge)))*trim;
            porchAO=max(porchAO,support*(1.-smoothstep(.04,.31,stair.z)));
            if(hasAwning(info.z&15u,m,footing.x)){
                vec4 canopy=vec4(1.43,.73*trim,.18,0.);
                blocker=min(blocker,deckGap(q-vec3(0.,0.,2.2),canopy,slope));
            }
        }
    }
    float shadow=1.-smoothstep(-width,width,blocker);
    shadow*=smoothstep(.012,.065,sun.z)*(1.-smoothstep(fadeReachZ.y*.85,fadeReachZ.y,reach));

    // Cosine-weighted hemisphere lost to an infinite vertical wall.
    // Limit the influence of a finite facade by its subtended angle.
    float gap=length(max(abs(p.xy)-m.xy+.29,vec2(0.)));
    float high=max(.1,m.z-p.z);
    float ao=.5*(1.-gap*inversesqrt(gap*gap+high*high))*(1.-smoothstep(.25,2.4,gap));
    ao=max(ao,porchAO);
    if(deck){
        float clearance=max(0.,-p.z);
        vec2 d=max(abs(p.xy)-m.xy,vec2(0.));
        ao=.68*m.y*inversesqrt(m.y*m.y+clearance*clearance)*
           (1.-smoothstep(.15,.83+clearance*.39,length(d)));
    }
    shadow*=fadeReachZ.x;
    ao*=fadeReachZ.x;
    if(shadow+ao<.002)discard;
    normal*=inversesqrt(max(dot(normal,normal),1e-18));
    float h=grid.eye.z+relative.z;
    float opacity=ao;
    float ndl=max(dot(normal,sun.xyz),0.);
    if(abs(shadow-ao)>=.002 && ndl>0.){
        vec2 cell=gridPoint(grid,relative.xy);
        float gLit=groundLight(occlusion,cell);
        if(gLit>0.){
            float cLit=cloudLight(relative.xy,h);
            if(cLit>0.){
                vec3 directTerm=direct.rgb*(ndl*.318309886*gLit*cLit);
                vec3 ambientTerm=cloudAmbient(relative.xy,h);
                const vec3 luma=vec3(.2126,.7152,.0722);
                float ratio=dot(luma,directTerm)/max(1e-7,dot(luma,directTerm+ambientTerm));
                opacity=mix(ao,shadow,ratio);
            }
        }
    }
    if(opacity<.002)discard;
    // Keep in-scattered radiance intact. Alpha blending leaves HDR axial depth alone.
    float steps=textureSize(scatter,0).z;
    float z=(.5+(steps-1.)*sqrt(sat(length(relative)/volumeRange)))/steps;
    vec3 air=textureLod(scatter,vec3(uv,z),0.).rgb;
    // The sky reflected in the water remains illuminated. Attenuate
    // the transmitted fraction that sees the sunlit bed below the deck.
    if(sea){
        float c=1.-max(0.,-normalize(ray).z);
        float transmitted=.98*(1.-c*c*c*c*c);
        opacity*=transmitted*.58;
    }
    if(pixelScale.w>0.)opacity*=cloudTransmission(cloudLayer,uv,length(relative),grid.eye.z,h);
    color=vec4(air,opacity);
}
