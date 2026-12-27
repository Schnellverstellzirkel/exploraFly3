#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"
#include "air.glsl"
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 4
#include "cloudlight.glsl"
#include "mist.glsl"
layout(binding=3) uniform sampler2D occlusion;
layout(binding=5) uniform sampler3D scatter;
layout(binding=6) uniform sampler3D through;

#define BOUGH_ATLAS_VERTEX
#include "bough_atlas.glsl"

// Ultra-compact 4-location (16-scalar: 4 smooth + 12 flat) packed vertex outputs —
// 27% smaller than baseline's 7-location / 22-scalar TRAM footprint while carrying full
// vertex-evaluated terrain/cloud shadow, cloud ambient, and aerial froxel lighting!
layout(location=3) flat out uvec4 treeEnv; // x = unorm4x8(tr,fadeIn), y = half2x16(ambTr.rg), z = half2x16(ambTr.b,scatter.r), w = half2x16(scatter.gb)

void main(){
    uvec2 group=groups[gl_InstanceIndex];
    uint i=uint(gl_VertexIndex)>>2;
    if(i>=(group.y>>22)){
        gl_Position=vec4(0.,0.,-1.,1.);
        return;
    }
    Stem t=rootAt(group.x+i,group.y);
    float limit=forestLimit(t.seed);
    float fadeStart=forestFadeStart(limit);
    // Stagger each tree's far horizon fade organically across [0.62*range, range]
    // so distant mountainsides dissolve tree-by-tree with zero marching pop-in wall.
    float farEnd=pixel.w*mix(.76,1.,forestFarJitter(t.seed));
    float farStart=farEnd-pixel.w*.14;
    float d2=dot(t.base,t.base);
    if(d2<fadeStart*fadeStart||d2>=farEnd*farEnd){
        gl_Position=vec4(0.,0.,-1.,1.);
        return;
    }
    vec3 p=t.base;
    p.z-=dropAt(p.xy);
    vec3 mid=p+vec3(0.,0.,.5*t.height);
    // Conservative per-tree view-frustum reject before octahedral & environment setup.
    float pad=max(t.extent,.5*t.height)*1.92;
    vec4 midClip=project(lens,mid);
    if(midClip.w+pad<lens.forward.w){
        gl_Position=vec4(0.,0.,-1.,1.);
        return;
    }
    float padX=pad*(1./lens.right.w+1.05);
    float padY=pad*(1./lens.up.w+1.05);
    if(abs(midClip.x)>midClip.w+padX||abs(midClip.y)>midClip.w+padY){
        gl_Position=vec4(0.,0.,-1.,1.);
        return;
    }
    float d=sqrt(d2);
    float fadeIn=d<limit?forestFadeFactor(d,limit):1.;
    float fadeOut=d>farStart?(1.-smoothstep(farStart,farEnd,d)):1.;
    vec3 toEye=-mid;
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    float radiusPixels=t.extent/max(d,1e-3)/pixel.z;
    vec3 relative=boughProject(p,t.extent,t.height,t.kind,t.seed,corner,toEye,radiusPixels,pixel.y);
    gl_Position=project(lens,relative);
    gl_Position.z/=boughEye.w;

    // Evaluate low-frequency environment lighting (10 m terrain shadow, 43 m cloud shadow,
    // 85-1365 m cloud ambient, 96x54x48 aerial froxels) in the vertex shader instead of per fragment.
    // Clamp corner height to the actual tree vertical span [root, top] so bottom billboard padding
    // never probes terrain shadow underground beneath the root.
    float rootH=grid.eye.z+p.z+dropAt(p.xy);
    float cornerH=clamp(grid.eye.z+relative.z+dropAt(relative.xy),rootH+.1*t.height,rootH+t.height);
    vec2 cell=gridPoint(grid,relative.xy);
    boughCrown.w=airLight(occlusion,cell,cornerH)*cloudLight(relative.xy,cornerH);

    float midH=rootH+.5*t.height;
    vec2 midUv=clamp((midClip.xy/max(midClip.w,1e-3))*.5+.5,0.,1.);
    float fogDepth=textureSize(scatter,0).z;
    float fogZ=(.5+(fogDepth-1.)*sqrt(clamp(d/volumeRange,0.,1.)))/fogDepth;
    vec3 fogPtr=vec3(midUv,fogZ);
    vec3 tr=textureLod(through,fogPtr,0.).rgb;
    vec3 inscatter=textureLod(scatter,fogPtr,0.).rgb;
    vec3 ambTr=cloudAmbient(mid.xy,midH)*tr;
    // Pack fadeOut into byte 3 of boughPack.y (already 255 for non-fading trees).
    boughPack.y=(boughPack.y&0x00ffffffu)|(uint(clamp(fadeOut,0.,1.)*255.+.5)<<24);
    treeEnv=uvec4(packUnorm4x8(vec4(tr,fadeIn)),
                  packHalf2x16(ambTr.rg),
                  packHalf2x16(vec2(ambTr.b,inscatter.r)),
                  packHalf2x16(inscatter.gb));
}
