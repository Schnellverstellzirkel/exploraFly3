#ifndef FLY_BOUGH_ATLAS
#define FLY_BOUGH_ATLAS
#include "bough_atlas_axes.glsl"
#ifdef BOUGH_ATLAS_VERTEX
#define BOUGH_IO out
#else
#define BOUGH_IO in
#endif
layout(location=0) BOUGH_IO vec3 boughPosition;
layout(location=1) BOUGH_IO vec3 boughPlane;
layout(location=2) flat BOUGH_IO vec4 boughView;
layout(location=3) flat BOUGH_IO vec4 boughTree;
layout(location=4) flat BOUGH_IO vec4 boughTile;
#undef BOUGH_IO

// The depth texture is normalized. Its largest possible displacement
// is half the encoded span. Start the depth test at the closest possible
// hit, then move it only away from the eye (reversed Z).
float boughNearFactor(float detail,float reciprocal) {
    return 1.-mix(.35,.5*boughDepthSpan,detail)*reciprocal;
}

#ifdef BOUGH_ATLAS_VERTEX
uint boughViewId(vec3 v){
    if(v.z>.965925826)return 30u;
    if(v.z<-.866025404)return 31u;
    float turn=atan(v.y,v.x)/boughTau;
    float n=12.;
    uint offset=0u;
    if(v.z>.707106781) {n=6.;offset=24u;}
    else if(v.z>.258819045){n=8.;offset=12u;}
    else if(v.z<-.258819045){n=4.;offset=20u;}
    float i=floor(fract(turn)*n+.5);
    return offset+uint(i<n?i:0.);
}

// base and returned position are relative to the camera. eyeVector points
// from mid-stem to the eye. radiusPixels is the projected nominal radius.
vec3 boughProject(vec3 base,float radius,float height,uint species,uint seed,
                  vec2 corner,vec3 eyeVector,float radiusPixels) {
    float angle=float((seed>>16)&2047u)*(boughTau/2048.);
    vec2 axis=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    vec3 scale=vec3(radius,radius,height*.5);
    vec3 e=vec3(eyeVector.xy*yaw,eyeVector.z)/scale;
    uint id=boughViewId(normalize(e));
    mat3 frame=boughAxes(id);
    vec3 eye=e*frame;
    vec2 xy=corner*boughSpan;
    vec3 q=frame*vec3(xy,0.);
    uint tile=species*128u+((seed>>12)&3u)*32u+id;
    boughTile=vec4((vec2(tile&15u,tile>>4)+.5)*boughGrid,float(species),
                   smoothstep(5.,11.,radiusPixels));
    boughView=vec4(eye.xy,e.z,1.)/eye.z;
    boughTree=vec4(axis,radius,height);
    boughPlane=vec3(xy,q.z);
    boughPosition=base+vec3(yaw*q.xy,q.z+1.)*scale;
    return boughPosition;
}
#else
#include "botanics.glsl"
#include "branches.glsl"
struct BoughHit {
    vec4 surface,detail;
    float factor,z;
};

BoughHit boughRead(sampler2D surface,sampler2D detail){
    vec2 scale=boughScale*boughGrid;
    vec2 uv=boughPlane.xy*scale;
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    float close=boughTile.w;
    vec4 fine=vec4(.5,.5,0.,.5);
    if(close>0.)fine=textureGrad(detail,boughTile.xy+uv,dx,dy);
    float depth=(fine.y-.5)*boughDepthSpan;
    vec2 parallax=(boughView.xy-boughPlane.xy*boughView.w)*(depth*close);
    vec2 local=boughPlane.xy+parallax;
    vec4 s=textureGrad(surface,boughTile.xy+clamp(local,-boughSpan,boughSpan)*scale,dx,dy);
    if(s.a<branchCut||any(greaterThan(abs(local),boughSpan)))discard;
    float d=mix(.35,depth,close);
    float factor=1.-d*boughView.w;
    return BoughHit(s,fine,factor,boughPlane.z*factor+d*boughView.z);
}

Botanical boughShade(BoughHit hit,vec3 worldV,vec3 worldL) {
    mat2 yaw=mat2(boughTree.xy,vec2(-boughTree.y,boughTree.x));
    vec3 V=vec3(worldV.xy*yaw,worldV.z);
    vec3 L=vec3(worldL.xy*yaw,worldL.z);
    uint kind=uint(boughTile.z);
    vec2 gradient=2.*hit.surface.xy-1.;
    float sky=hit.surface.z;
    if(boughTile.w<.5)
        return botanicsAtlas(vec3(0.,0.,hit.z),V,L,kind,gradient,sky);
    vec3 g=vec3(gradient,2.*hit.detail.x-1.);
    float slope=max(1e-4,length(g));
    vec3 n=g/slope;
    vec3 S=branchRay(L,kind,boughTree.z,boughTree.w);
    S.z=S.z*S.z*S.z-.25;
    float beam=clamp(sky+dot(g,S),0.,1.);
    Botanical b;
    if(hit.detail.z>.36) {
        vec3 bark=branchBark(int(kind),.5+.5*hit.z,hit.detail.z>.72?-.8:-.4);
        b=Botanical(bark*sky*max(0.,dot(n,L)),bark*sky*(.54+.43*n.z));
    }else{
        b=botanicsBranch(n,V,L,kind,sky,beam,slope);
    }
    return Botanical(b.beam*(2.*hit.detail.a),b.sky*(2.*hit.detail.a));
}
#endif
#endif
