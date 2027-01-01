#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"
#include "forest_ground.glsl"
#include "air.glsl"
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 4
#include "cloudlight.glsl"
#include "crown_sky.glsl"
#include "mist.glsl"
#include "survey.glsl"
layout(binding=3) uniform sampler2D occlusion;
layout(binding=5) uniform sampler3D scatter;
layout(binding=6) uniform sampler3D through;
layout(binding=18) uniform sampler2D depthTiles;

#define BOUGH_ATLAS_VERTEX
#include "bough_atlas.glsl"

layout(location=3) flat out uvec4 treeEnv;

bool hiddenCrown(vec3 mid,vec4 clip,float radius,float halfHeight) {
    // The oriented quad lies within a unit sphere stretched by the two
    // crown radii and half-height, then scaled by its padded corner length.
    // Include the 1.02 multi-view expansion and a little roundoff margin.
    vec3 axis=vec3(lens.right.z,lens.up.z,lens.forward.z);
    vec3 extent2=mix(vec3(radius*radius),vec3(halfHeight*halfHeight),axis*axis);
    vec3 spread=(1.025*length(boughSpan))*sqrt(max(vec3(.0001),extent2));
    // Any visible NDC point n has |n| <= 1 on each axis. Bound
    // |delta_clip_xy - n * delta_w|, including lens shift and jitter.
    vec2 lateral=spread.xy/vec2(lens.right.w,lens.up.w)+(1.+abs(lens.offset.xy))*spread.z;
    vec2 toTile=1./(32.*clip.w*pixel.xy);
    vec2 centre=(clip.xy+clip.w)*toTile;
    vec2 margin=lateral*toTile+.01;
    vec2 lo=floor(centre-margin),hi=floor(centre+margin);
    vec2 span=hi-lo;
    // Gather all touched 16x16 tiles. For larger trees leave occlusion
    // to the rasterizer. Extra neighbours can only weaken the test.
    if(any(greaterThan(span,vec2(3.))))return false;
    vec4 z=textureGather(depthTiles,(lo+1.)*meshLod.yz);
    if(span.x>1.)z=min(z,textureGather(depthTiles,vec2(hi.x,lo.y+1.)*meshLod.yz));
    if(span.y>1.) {
        z=min(z,textureGather(depthTiles,vec2(lo.x+1.,hi.y)*meshLod.yz));
        if(span.x>1.)z=min(z,textureGather(depthTiles,hi*meshLod.yz));
    }
    float back=min(min(z.x,z.y),min(z.z,z.w));
    // The billboard pulls depth forward for parallax. Use its most
    // aggressive pull at any LOD. The fragment may only move farther.
    vec3 e=mid/vec3(radius,radius,halfHeight);
    float nearFactor=boughNearFactor(1.,1.004*inversesqrt(dot(e,e)));
    return back*(clip.w-spread.z-.10)*nearFactor>lens.forward.w;
}

void main(){
    uvec2 group=groups[gl_InstanceIndex];
    uint i=uint(gl_VertexIndex)>>2;
    if(i>=(group.y>>22)){
        gl_Position=vec4(0.,0.,-1.,1.);
        return;
    }
    // Back-to-front batches can have fewer than 32 stems in the last row.
    if((group.x&0x80000000u)!=0u)i=(group.y>>22)-1u-i;
    Stem t=rootAt((group.x&0x7fffffffu)+i,group.y);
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
    vec3 p=alignStem(t.base,t.site,d2);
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
    if(meshLod.y>0. && midClip.w>pad+.1 && hiddenCrown(mid,midClip,t.extent,.5*t.height)){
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
    vec2 rootCell=gridPoint(grid,p.xy);
    int region=regionAt(rootCell);
    vec4 survey=region<=OLDEN?landSurvey(rootCell,region):vec4(0.);
    // Relative to the local mean layer inferred from height and cover.
    float reach=(3.81265+4.92429*sqrt(survey.b))*(1.-.44534*smoothstep(280.,920.,rootH));
    float relativeHeight=min(t.height/reach,127./64.);
    float density=pow(survey.b,.840585);
    vec3 gain=stemGain(t.site,t.seed,t.kind);
    float cornerH=clamp(grid.eye.z+relative.z+dropAt(relative.xy),rootH+.1*t.height,rootH+t.height);
    vec2 cell=gridPoint(grid,relative.xy);
    boughCrown.w=airLight(occlusion,cell,cornerH)*cloudLight(relative.xy,cornerH);

    float midH=rootH+.5*t.height;
    vec2 midUv=clamp((midClip.xy/max(midClip.w,1e-3))*.5+.5,0.,1.);
    float fogDepth=textureSize(scatter,0).z;
    float fogZ=(.5+(fogDepth-1.)*sqrt(clamp(d/volumeRange,0.,1.)))/fogDepth;
    vec3 fogPtr=vec3(midUv,fogZ);
    vec3 tr=textureLod(through,fogPtr,0.).rgb*gain;
    vec3 inscatter=textureLod(scatter,fogPtr,0.).rgb;
    vec3 ambTr=crownSky(mid.xy,midH,normalize(toEye),survey.b)*tr;
    // Retain the shared mesh/atlas decision through the near transition.
    // The high bit of the stand byte marks the outer fade once no mesh
    // remains. The top seven bits of x hold H/Hstand.
    boughPack.x|=uint(64.*relativeHeight+.5)<<25;
    boughPack.y=(boughPack.y&0x00ffffffu)|(uint(127.*density+.5)<<24)
               |(fadeIn>=1.?0x80000000u:0u);
    treeEnv=uvec4(packUnorm4x8(vec4(stemScale*tr,min(fadeIn,fadeOut))),
                  packHalf2x16(ambTr.rg),
                  packHalf2x16(vec2(ambTr.b,inscatter.r)),
                  packHalf2x16(inscatter.gb));
}
