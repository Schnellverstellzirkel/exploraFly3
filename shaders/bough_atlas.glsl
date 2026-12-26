#ifndef FLY_BOUGH_ATLAS
#define FLY_BOUGH_ATLAS
#include "bough_atlas_axes.glsl"
#ifdef BOUGH_ATLAS_VERTEX
#define BOUGH_IO out
#else
#define BOUGH_IO in
#endif
layout(location=0) BOUGH_IO vec3 boughPosition;
layout(location=1) BOUGH_IO vec3 boughCrown;
layout(location=2) flat BOUGH_IO vec4 boughEye;   // xyz = eye in crown space, w = 1/|e|
layout(location=3) flat BOUGH_IO vec4 boughTree;  // xy = yaw axis, z = radius, w = height
layout(location=4) flat BOUGH_IO vec4 boughBlend; // x = w0, y = w1, z = close, w = layer
layout(location=5) flat BOUGH_IO uvec2 boughPack; // x = c0|(c1<<6)|(c2<<12)|(species<<18)|(multi<<20), y = nearFactor bits
#undef BOUGH_IO

// Conservative depth factor so gl_FragDepth <= gl_FragCoord.z (depth_less) always holds
// even across slightly tilted octahedral view planes.
float boughNearFactor(float close,float invDist) {
    return max(.05,1.-mix(.75,.62*boughDepthSpan,close)*invDist);
}

#ifdef BOUGH_ATLAS_VERTEX
// Continuous camera-facing billboard with 3-vertex biased hemispherical octahedral
// barycentric interpolation (Ryan Brucks / Epic 2018). Zero quad-plane or angle snapping.
vec3 boughProject(vec3 base,float radius,float height,uint species,uint seed,
                  vec2 corner,vec3 eyeVector,float radiusPixels) {
    float angle=float((seed>>16)&2047u)*(boughTau/2048.);
    vec2 axis=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    vec3 scale=vec3(radius,radius,height*.5);
    vec3 e=vec3(eyeVector.xy*yaw,eyeVector.z)/scale;
    float invDist=inversesqrt(max(dot(e,e),1e-8));
    vec3 viewDir=e*invDist;

    mat3 camFrame=boughFrame(viewDir);
    uint multi=radiusPixels>=3.2?1u:0u;
    vec2 xy=corner*(boughSpan*(multi!=0u?1.02:1.));
    vec3 q=camFrame*vec3(xy,0.);

    vec2 oct=boughDirToOct(viewDir);
    vec2 g=clamp(oct*.5+.5,0.,1.)*7.;
    ivec2 b=min(ivec2(floor(g)),ivec2(6));
    vec2 f=g-vec2(b);
    ivec2 i0,i1,i2;
    float w0,w1;
    // Align cell diagonal with exact octahedral facet creases for C0 continuity.
    if((b.x<4)==(b.y<4)) {
        if(f.x>=f.y) {
            i0=b; i1=b+ivec2(1,0); i2=b+ivec2(1,1);
            w0=1.-f.x; w1=f.x-f.y;
        } else {
            i0=b; i1=b+ivec2(0,1); i2=b+ivec2(1,1);
            w0=1.-f.y; w1=f.y-f.x;
        }
    } else {
        if(f.x+f.y<=1.) {
            i0=b; i1=b+ivec2(1,0); i2=b+ivec2(0,1);
            w0=1.-f.x-f.y; w1=f.x;
        } else {
            i0=b+ivec2(1,1); i1=b+ivec2(0,1); i2=b+ivec2(1,0);
            w0=f.x+f.y-1.; w1=1.-f.x;
        }
    }
    float w2=max(0.,1.-w0-w1);
    uint c0=uint(i0.x)|(uint(i0.y)<<3);
    uint c1=uint(i1.x)|(uint(i1.y)<<3);
    uint c2=uint(i2.x)|(uint(i2.y)<<3);
    // Sort corners descending by barycentric weight (w0 >= w1 >= w2) so the
    // fragment shader can perform mathematically exact early alpha rejection
    // on empty quad margins after 1 or 2 views instead of sampling all 3.
    if(w0<w1){float tw=w0;w0=w1;w1=tw;uint tc=c0;c0=c1;c1=tc;}
    if(w1<w2){float tw=w1;w1=w2;w2=tw;uint tc=c1;c1=c2;c2=tc;}
    if(w0<w1){float tw=w0;w0=w1;w1=tw;uint tc=c0;c0=c1;c1=tc;}

    float close=smoothstep(4.5,13.,radiusPixels);
    float nearFactor=boughNearFactor(close,invDist);
    uint layer=species*4u+((seed>>12)&3u);

    boughEye=vec4(e,invDist);
    boughTree=vec4(axis,radius,height);
    boughBlend=vec4(w0,w1,close,float(layer));
    boughPack=uvec2(c0|(c1<<6)|(c2<<12)|(species<<18)|(multi<<20),floatBitsToUint(nearFactor));
    boughCrown=q;
    boughPosition=base+vec3(yaw*q.xy,q.z+1.)*scale;
    return boughPosition;
}

// Single nearest octahedral view for static directional shadow maps (zero overhead).
vec3 boughProjectShadow(vec3 base,float radius,float height,uint species,uint seed,
                        vec2 corner,vec3 sunVector,float radiusPixels) {
    float angle=float((seed>>16)&2047u)*(boughTau/2048.);
    vec2 axis=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    vec3 scale=vec3(radius,radius,height*.5);
    vec3 e=vec3(sunVector.xy*yaw,sunVector.z)/scale;
    float invDist=inversesqrt(max(dot(e,e),1e-8));
    vec3 viewDir=e*invDist;

    vec2 oct=boughDirToOct(viewDir);
    ivec2 cell=clamp(ivec2(floor(clamp(oct*.5+.5,0.,1.)*7.+.5)),ivec2(0),ivec2(7));
    mat3 frame=boughCellAxes(cell);
    vec2 xy=corner*boughSpan;
    vec3 q=frame*vec3(xy,0.);
    uint c0=uint(cell.x)|(uint(cell.y)<<3);
    float close=smoothstep(3.,11.,radiusPixels);
    uint layer=species*4u+((seed>>12)&3u);

    boughEye=vec4(e,invDist);
    boughTree=vec4(axis,radius,height);
    boughBlend=vec4(1.,0.,close,float(layer));
    boughPack=uvec2(c0|(species<<18),floatBitsToUint(1.));
    boughCrown=q;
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

BoughHit boughSampleView(sampler2DArray surfaceTex,sampler2DArray detailTex,
                         uint cellCode,float layer,float close,
                         vec3 q,vec3 e,vec3 dqx,vec3 dqy) {
    ivec2 cell=ivec2(cellCode&7u,(cellCode>>3)&7u);
    mat3 frame=boughCellAxes(cell);
    vec3 qL=q*frame;
    vec3 eL=e*frame;
    vec3 ray=qL-eL;
    float invRayZ=1./min(ray.z,-1e-4);
    vec2 slope=ray.xy*invRayZ;
    vec2 xy0=qL.xy-qL.z*slope;

    vec2 uvScale=boughScale*boughGridInv;
    vec2 tileCenter=(vec2(cell)+.5)*boughGridInv;
    vec2 dx=vec2(dot(dqx,frame[0]),dot(dqx,frame[1]))*uvScale;
    vec2 dy=vec2(dot(dqy,frame[0]),dot(dqy,frame[1]))*uvScale;

    vec4 fine=vec4(.5,.5,0.,.5);
    if(close>0.) {
        vec2 uv0=tileCenter+clamp(xy0,-boughSpan,boughSpan)*uvScale;
        fine=textureGrad(detailTex,vec3(uv0,layer),dx,dy);
    }
    float depth=(fine.y-.5)*boughDepthSpan;
    vec2 local=xy0+slope*(depth*close);
    vec4 s=vec4(.5,.5,.5,0.);
    if(all(lessThanEqual(abs(local),boughSpan))) {
        vec2 uv=tileCenter+local*uvScale;
        s=textureGrad(surfaceTex,vec3(uv,layer),dx,dy);
    }
    float d=mix(.35,depth,close);
    float factor=clamp((d-eL.z)*invRayZ,.05,1.5);
    float z=q.z*factor+e.z*(1.-factor);
    return BoughHit(s,fine,factor,z);
}

// Sample only surfaceTex for the lowest-weight 3rd octahedral corner (w2 <= 1/3),
// projecting the 3D hit point already reconstructed by the dominant views (c0, c1)
// onto view c2's axis for exact parallax at 1/2 the texture bandwidth.
BoughHit boughSampleSurfaceOnly(sampler2DArray surfaceTex,uint cellCode,float layer,
                                float close,vec3 q,vec3 e,vec3 dqx,vec3 dqy,
                                vec3 refPoint,vec4 refDetail) {
    ivec2 cell=ivec2(cellCode&7u,(cellCode>>3)&7u);
    mat3 frame=boughCellAxes(cell);
    vec3 qL=q*frame;
    vec3 eL=e*frame;
    vec3 ray=qL-eL;
    float invRayZ=1./min(ray.z,-1e-4);
    vec2 slope=ray.xy*invRayZ;
    vec2 xy0=qL.xy-qL.z*slope;

    vec2 uvScale=boughScale*boughGridInv;
    vec2 tileCenter=(vec2(cell)+.5)*boughGridInv;
    vec2 dx=vec2(dot(dqx,frame[0]),dot(dqx,frame[1]))*uvScale;
    vec2 dy=vec2(dot(dqy,frame[0]),dot(dqy,frame[1]))*uvScale;

    float depth=clamp(dot(refPoint,frame[2]),-.5*boughDepthSpan,.5*boughDepthSpan);
    vec2 local=xy0+slope*(depth*close);
    vec4 s=vec4(.5,.5,.5,0.);
    if(all(lessThanEqual(abs(local),boughSpan))) {
        vec2 uv=tileCenter+local*uvScale;
        s=textureGrad(surfaceTex,vec3(uv,layer),dx,dy);
    }
    float d=mix(.35,depth,close);
    float factor=clamp((d-eL.z)*invRayZ,.05,1.5);
    float z=q.z*factor+e.z*(1.-factor);
    return BoughHit(s,refDetail,factor,z);
}

BoughHit boughRead(sampler2DArray surfaceTex,sampler2DArray detailTex,float viewNoise) {
    vec3 q=boughCrown;
    vec3 e=boughEye.xyz;
    // Uniform derivatives on continuous billboard before any per-fragment view selection.
    vec3 dqx=dFdx(q),dqy=dFdy(q);
    float close=boughBlend.z;
    float layer=boughBlend.w;
    uint pack=boughPack.x;
    uint c0=pack&63u;
    uint c1=(pack>>6)&63u;
    uint c2=(pack>>12)&63u;
    float w0=boughBlend.x;
    float w1=boughBlend.y;
    float w2=max(0.,1.-w0-w1);

    // Tiny far trees (radiusPixels < 2.8): 1 single texture tap choosing 1 of the 3
    // octahedral corners stochastically by (w0,w1,w2) so TAA integrates smoothly at zero cost.
    if((pack&(1u<<20))==0u) {
        uint chosen=viewNoise<w0?c0:(viewNoise<w0+w1?c1:c2);
        BoughHit h=boughSampleView(surfaceTex,detailTex,chosen,layer,0.,q,e,dqx,dqy);
        if(h.surface.a<branchCut)discard;
        return h;
    }

    // Near/mid trees: exact 3-view octahedral ray-plane parallax blending with
    // sorted-weight exact early rejection (w0 >= w1 >= w2) and occupancy-weighted
    // attribute reconstruction to prevent empty-texel bleeding.
    BoughHit h0=boughSampleView(surfaceTex,detailTex,c0,layer,close,q,e,dqx,dqy);
    float wSum=w0;
    float occ0=w0*h0.surface.a;
    // Even if remaining views had alpha == 1.0, could weighted alpha reach branchCut?
    float rem1=(w1>.02?w1:0.)+(w2>.02?w2:0.);
    if(occ0+rem1<branchCut*(wSum+rem1))discard;

    float alphaSum=occ0;
    float occSum=occ0;
    vec3 surfRgb=h0.surface.rgb*occ0;
    vec4 detailSum=h0.detail*occ0;
    float factorSum=h0.factor*occ0;
    float zSum=h0.z*occ0;

    if(w1>.02) {
        BoughHit h1=boughSampleView(surfaceTex,detailTex,c1,layer,close,q,e,dqx,dqy);
        wSum+=w1;
        float occ=w1*h1.surface.a;
        alphaSum+=occ;
        float rem2=w2>.02?w2:0.;
        if(alphaSum+rem2<branchCut*(wSum+rem2))discard;
        occSum+=occ;
        surfRgb+=h1.surface.rgb*occ;
        detailSum+=h1.detail*occ;
        factorSum+=h1.factor*occ;
        zSum+=h1.z*occ;
    }
    if(w2>.02) {
        float avgFactor=occSum>1e-5?factorSum/occSum:1.;
        vec3 refPoint=e+avgFactor*(q-e);
        vec4 refDetail=occSum>1e-5?detailSum/occSum:h0.detail;
        BoughHit h2=boughSampleSurfaceOnly(surfaceTex,c2,layer,close,q,e,dqx,dqy,
                                           refPoint,refDetail);
        wSum+=w2;
        float occ=w2*h2.surface.a;
        alphaSum+=occ;
        occSum+=occ;
        surfRgb+=h2.surface.rgb*occ;
        detailSum+=h2.detail*occ;
        factorSum+=h2.factor*occ;
        zSum+=h2.z*occ;
    }
    if(alphaSum<branchCut*wSum||occSum<=1e-5)discard;
    float invOcc=1./occSum;
    return BoughHit(vec4(surfRgb*invOcc,alphaSum/max(wSum,1e-4)),
                    detailSum*invOcc,factorSum*invOcc,zSum*invOcc);
}

BoughHit boughReadShadow(sampler2DArray surfaceTex,sampler2DArray detailTex) {
    vec3 q=boughCrown;
    vec3 e=boughEye.xyz;
    vec3 dqx=dFdx(q),dqy=dFdy(q);
    BoughHit h=boughSampleView(surfaceTex,detailTex,boughPack.x&63u,
                               boughBlend.w,boughBlend.z,q,e,dqx,dqy);
    if(h.surface.a<branchCut)discard;
    return h;
}
#endif
#endif
