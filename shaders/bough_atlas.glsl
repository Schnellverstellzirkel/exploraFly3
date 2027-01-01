#ifndef FLY_BOUGH_ATLAS
#define FLY_BOUGH_ATLAS
#include "bough_atlas_axes.glsl"
#ifdef BOUGH_ATLAS_VERTEX
#define BOUGH_IO out
#else
#define BOUGH_IO in
#endif
layout(location=0) BOUGH_IO vec4 boughCrown;      // xyz = crown-space q, w = per-corner lit
layout(location=1) flat BOUGH_IO vec4 boughEye;   // xyz = eye in crown space, w = nearFactor
// x = c0|(c1<<6)|(c2<<12)|(species<<18)|(multi<<20)|(layer<<21)
// y = unorm4x8(w0,w1,close,unused), z = snorm2x16(axis), w = half2x16(radius,height)
// forest.vert also carries relative height in x[25:31] and cover in y[24:31].
layout(location=2) flat BOUGH_IO uvec4 boughPack;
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
                  vec2 corner,vec3 eyeVector,float radiusPixels,float pixelHeight) {
    float angle=float((seed>>16)&2047u)*(boughTau/2048.);
    vec2 axis=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    vec3 scale=vec3(radius,radius,height*.5);
    vec3 e=vec3(eyeVector.xy*yaw,eyeVector.z)/scale;
    float invDist=inversesqrt(max(dot(e,e),1e-8));
    vec3 viewDir=e*invDist;

    mat3 camFrame=boughFrame(viewDir);
    // Keep octahedral multi-view transition angularly consistent above 1080p
    // so 1440p/4K do not waste 3-view bandwidth on distant sub-angular trees.
    float resScale=pixelHeight>0.?max(1.,(1./1080.)/pixelHeight):1.;
    uint multi=radiusPixels>=3.2*resScale?1u:0u;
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
    // Narrow the angular support to avoid averaging separate needles
    // into an opaque strip. The weights still meet at every shared edge.
    if(multi!=0u){
        float norm=1./(w0*w0+w1*w1+w2*w2);
        w0=w0*w0*norm;
        w1=w1*w1*norm;
        w2=w2*w2*norm;
    }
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

    boughEye=vec4(e,nearFactor);
    boughPack=uvec4(c0|(c1<<6)|(c2<<12)|(species<<18)|(multi<<20)|(layer<<21),
                    packUnorm4x8(vec4(w0,w1,close,1.)),
                    packSnorm2x16(axis),
                    packHalf2x16(vec2(radius,height)));
    boughCrown=vec4(q,1.);
    return base+vec3(yaw*q.xy,q.z+1.)*scale;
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

    boughEye=vec4(e,1.);
    boughPack=uvec4(c0|(species<<18)|(layer<<21),
                    packUnorm4x8(vec4(1.,0.,close,1.)),
                    packSnorm2x16(axis),
                    packHalf2x16(vec2(radius,height)));
    boughCrown=vec4(q,1.);
    return base+vec3(yaw*q.xy,q.z+1.)*scale;
}
#else
#include "botanics.glsl"
#include "branches.glsl"
struct BoughHit {
    vec4 surface,detail;
    float factor,z;
};
// One metre on a slender tree spans about 2.5 times as many horizontal
// texels as vertical. Correct that axis as parallax resolves, and use a
// broader footprint for smaller crowns to limit shimmer and bandwidth.
vec2 boughGradientScale(float close){
    return vec2(mix(.64,.40,close),1.);
}

// All parallax-corrected views see the same point on the camera-facing
// plane. Estimate its footprint once in that plane, in active texels.
// Keep continuous trilinear transitions around the half-level boundary.
float boughLevel(vec3 dqx,vec3 dqy,vec3 eye,float close){
    mat3 frame=boughFrame(normalize(eye));
    vec2 span=vec2(28.,36.)/boughSpan*boughGradientScale(close);
    vec2 tx=(dqx*frame).xy*span;
    vec2 ty=(dqy*frame).xy*span;
    float level=.5*log2(max(1.,max(dot(tx,tx),dot(ty,ty))));
    return floor(level)+smoothstep(.28,.72,fract(level));
}

// Exact precomputed 8x8 octahedral cell basis table (1 KB constant-cache LUT):
// xyz = boughCellDir(cell), w = 1 / length(dir.xy). Zero poles on even 8x8 grid,
// eliminating 2 serialized inversesqrt() SFU ops per octahedral view per fragment.
const vec4 boughCellLut[64]=vec4[64](
    vec4(-0.9347836,+0.0000000,-0.3552178,1.0697663), vec4(-0.9037580,+0.1506263,-0.4006660,1.0914359),
    vec4(-0.8324597,+0.3329839,-0.4428686,1.1153413), vec4(-0.7062730,+0.5297047,-0.4696715,1.1327065),
    vec4(-0.5297047,+0.7062730,-0.4696715,1.1327065), vec4(-0.3329839,+0.8324597,-0.4428686,1.1153413),
    vec4(-0.1506263,+0.9037580,-0.4006660,1.0914359), vec4(+0.0000000,+0.9347836,-0.3552178,1.0697663),
    vec4(-0.9037580,-0.1506263,-0.4006660,1.0914359), vec4(-0.9998001,+0.0000000,+0.0199960,1.0002000),
    vec4(-0.9698573,+0.2424643,+0.0242464,1.0002941), vec4(-0.8317305,+0.5544870,+0.0277243,1.0003845),
    vec4(-0.5544870,+0.8317305,+0.0277243,1.0003845), vec4(-0.2424643,+0.9698573,+0.0242464,1.0002941),
    vec4(-0.0000000,+0.9998001,+0.0199960,1.0002000), vec4(+0.1506263,+0.9037580,-0.4006660,1.0914359),
    vec4(-0.8324597,-0.3329839,-0.4428686,1.1153413), vec4(-0.9698573,-0.2424643,+0.0242464,1.0002941),
    vec4(-0.7237936,+0.0000000,+0.6900166,1.3816094), vec4(-0.5509077,+0.2754539,+0.7877981,1.6235517),
    vec4(-0.2754539,+0.5509077,+0.7877981,1.6235517), vec4(-0.0000000,+0.7237936,+0.6900166,1.3816094),
    vec4(+0.2424643,+0.9698573,+0.0242464,1.0002941), vec4(+0.3329839,+0.8324597,-0.4428686,1.1153413),
    vec4(-0.7062730,-0.5297047,-0.4696715,1.1327065), vec4(-0.8317305,-0.5544870,+0.0277243,1.0003845),
    vec4(-0.5509077,-0.2754539,+0.7877981,1.6235517), vec4(-0.1751843,+0.0000000,+0.9845357,5.7082747),
    vec4(-0.0000000,+0.1751843,+0.9845357,5.7082747), vec4(+0.2754539,+0.5509077,+0.7877981,1.6235517),
    vec4(+0.5544870,+0.8317305,+0.0277243,1.0003845), vec4(+0.5297047,+0.7062730,-0.4696715,1.1327065),
    vec4(-0.5297047,-0.7062730,-0.4696715,1.1327065), vec4(-0.5544870,-0.8317305,+0.0277243,1.0003845),
    vec4(-0.2754539,-0.5509077,+0.7877981,1.6235517), vec4(-0.0000000,-0.1751843,+0.9845357,5.7082747),
    vec4(+0.1751843,+0.0000000,+0.9845357,5.7082747), vec4(+0.5509077,+0.2754539,+0.7877981,1.6235517),
    vec4(+0.8317305,+0.5544870,+0.0277243,1.0003845), vec4(+0.7062730,+0.5297047,-0.4696715,1.1327065),
    vec4(-0.3329839,-0.8324597,-0.4428686,1.1153413), vec4(-0.2424643,-0.9698573,+0.0242464,1.0002941),
    vec4(-0.0000000,-0.7237936,+0.6900166,1.3816094), vec4(+0.2754539,-0.5509077,+0.7877981,1.6235517),
    vec4(+0.5509077,-0.2754539,+0.7877981,1.6235517), vec4(+0.7237936,+0.0000000,+0.6900166,1.3816094),
    vec4(+0.9698573,+0.2424643,+0.0242464,1.0002941), vec4(+0.8324597,+0.3329839,-0.4428686,1.1153413),
    vec4(-0.1506263,-0.9037580,-0.4006660,1.0914359), vec4(-0.0000000,-0.9998001,+0.0199960,1.0002000),
    vec4(+0.2424643,-0.9698573,+0.0242464,1.0002941), vec4(+0.5544870,-0.8317305,+0.0277243,1.0003845),
    vec4(+0.8317305,-0.5544870,+0.0277243,1.0003845), vec4(+0.9698573,-0.2424643,+0.0242464,1.0002941),
    vec4(+0.9998001,+0.0000000,+0.0199960,1.0002000), vec4(+0.9037580,+0.1506263,-0.4006660,1.0914359),
    vec4(+0.0000000,-0.9347836,-0.3552178,1.0697663), vec4(+0.1506263,-0.9037580,-0.4006660,1.0914359),
    vec4(+0.3329839,-0.8324597,-0.4428686,1.1153413), vec4(+0.5297047,-0.7062730,-0.4696715,1.1327065),
    vec4(+0.7062730,-0.5297047,-0.4696715,1.1327065), vec4(+0.8324597,-0.3329839,-0.4428686,1.1153413),
    vec4(+0.9037580,-0.1506263,-0.4006660,1.0914359), vec4(+0.9347836,+0.0000000,-0.3552178,1.0697663)
);

void boughCellBasis(uint cellCode,out vec2 rxy,out vec3 up,out vec3 dir) {
    vec4 lut=boughCellLut[cellCode];
    dir=lut.xyz;
    rxy=vec2(-dir.y,dir.x)*lut.w;
    up=vec3(-dir.z*rxy.y,dir.z*rxy.x,dir.x*rxy.y-dir.y*rxy.x);
}

BoughHit boughSampleView(sampler2DArray surfaceTex,sampler2DArray detailTex,
                         uint cellCode,float layer,float close,
                         vec3 q,vec3 e,vec3 dqx,vec3 dqy,bool projected,float level,bool leading) {
    vec2 rxy;
    vec3 up,dir;
    boughCellBasis(cellCode,rxy,up,dir);
    vec3 qL=vec3(dot(q.xy,rxy),dot(q,up),dot(q,dir));
    vec3 eL=vec3(dot(e.xy,rxy),dot(e,up),dot(e,dir));
    vec3 ray=qL-eL;
    float invRayZ=1./min(ray.z,-1e-4);
    vec2 slope=ray.xy*invRayZ;
    vec2 xy0=qL.xy-qL.z*slope;

    vec2 uvScale=boughScale*boughGridInv;
    vec2 tileCenter=(vec2(cellCode&7u,(cellCode>>3)&7u)+.5)*boughGridInv;
    vec2 dx=vec2(dot(dqx.xy,rxy),dot(dqx,up))*uvScale*boughGradientScale(close);
    vec2 dy=vec2(dot(dqy.xy,rxy),dot(dqy,up))*uvScale*boughGradientScale(close);

    vec4 fine=vec4(.5,.5,0.,.5);
    if(close>0.) {
        vec2 uv0=tileCenter+clamp(xy0,-boughSpan,boughSpan)*uvScale;
        // The depth and bark texture has half the linear resolution.
        fine=projected?textureLod(detailTex,vec3(uv0,layer),level-1.)
                      :textureGrad(detailTex,vec3(uv0,layer),dx,dy);
    }
    float depth=(fine.y-.5)*boughDepthSpan;
    vec2 local=xy0+slope*(depth*close);
    vec4 s=vec4(.5,.5,.5,0.);
    if(all(lessThanEqual(abs(local),boughSpan))) {
        vec2 uv=tileCenter+local*uvScale;
#ifdef CROWN_COVERAGE
        if(projected&&leading){
            // The common mip follows the coarser vertical scale. Integrate
            // the dominant view at the centres of two lateral half-pixels.
            // Keep both probes inside this octahedral cell's padded chart.
            float quarter=.25*length(vec2(dot(dqx.xy,rxy),dot(dqy.xy,rxy)));
            vec3 stepX=vec3(min(quarter,boughSpan.x-abs(local.x))*uvScale.x,0.,0.);
            vec4 l=textureLod(surfaceTex,vec3(uv,layer)-stepX,level);
            vec4 r=textureLod(surfaceTex,vec3(uv,layer)+stepX,level);
            s=vec4((l.rgb*l.a+r.rgb*r.a)/max(1e-4,l.a+r.a),.5*(l.a+r.a));
        }else
#endif
        {
            s=projected?textureLod(surfaceTex,vec3(uv,layer),level)
                       :textureGrad(surfaceTex,vec3(uv,layer),dx,dy);
        }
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
                                vec3 refPoint,vec4 refDetail,vec2 lodScale) {
    vec2 rxy;
    vec3 up,dir;
    boughCellBasis(cellCode,rxy,up,dir);
    vec3 qL=vec3(dot(q.xy,rxy),dot(q,up),dot(q,dir));
    vec3 eL=vec3(dot(e.xy,rxy),dot(e,up),dot(e,dir));
    vec3 ray=qL-eL;
    float invRayZ=1./min(ray.z,-1e-4);
    vec2 slope=ray.xy*invRayZ;
    vec2 xy0=qL.xy-qL.z*slope;

    float depth=clamp(dot(refPoint,dir),-.5*boughDepthSpan,.5*boughDepthSpan);
    vec2 local=xy0+slope*(depth*close);
    vec4 s=vec4(.5,.5,.5,0.);
    if(all(lessThanEqual(abs(local),boughSpan))) {
        vec2 uvScale=boughScale*boughGridInv;
        vec2 tileCenter=(vec2(cellCode&7u,(cellCode>>3)&7u)+.5)*boughGridInv;
        vec2 dx=vec2(dot(dqx.xy,rxy),dot(dqx,up))*uvScale*lodScale;
        vec2 dy=vec2(dot(dqy.xy,rxy),dot(dqy,up))*uvScale*lodScale;
        s=textureGrad(surfaceTex,vec3(tileCenter+local*uvScale,layer),dx,dy);
    }
    float d=mix(.35,depth,close);
    float factor=clamp((d-eL.z)*invRayZ,.05,1.5);
    float z=q.z*factor+e.z*(1.-factor);
    return BoughHit(s,refDetail,factor,z);
}

float boughCoverage(float alpha,float pivot,float width){
#ifdef CROWN_COVERAGE
    // Very faint samples must not win depth. For a uniform ramp across
    // the edge, lengthen the upper half to preserve the hard cut's area.
    const float minimum=.16;
    const float ratio=(1.+minimum)/(1.-minimum);
    return mix(minimum,1.,smoothstep(-width,width*ratio,alpha-pivot));
#else
    return alpha;
#endif
}

BoughHit boughRead(sampler2DArray surfaceTex,sampler2DArray detailTex,float viewNoise,
                   bool projected) {
    vec3 q=boughCrown.xyz;
    vec3 e=boughEye.xyz;
    // Uniform derivatives on continuous billboard before any per-fragment view selection.
    vec3 dqx=dFdx(q),dqy=dFdy(q);
    vec4 wcf=unpackUnorm4x8(boughPack.y);
    float close=wcf.z;
    uint pack=boughPack.x;
    float layer=float((pack>>21)&15u);
    uint c0=pack&63u;
    uint c1=(pack>>6)&63u;
    uint c2=(pack>>12)&63u;
    float w0=wcf.x;
    float w1=wcf.y;
    float w2=max(0.,1.-w0-w1);
#ifdef CROWN_COVERAGE
    float width=meshLod.x*mix(.11,.135,close);
#else
    const float width=0.;
#endif

    // Tiny far trees: 1 single texture tap choosing 1 of the 3 octahedral corners
    // stochastically by (w0,w1,w2) so TAA integrates smoothly at zero cost.
    if((pack&(1u<<20))==0u) {
        uint chosen=viewNoise<w0?c0:(viewNoise<w0+w1?c1:c2);
        BoughHit h=boughSampleSurfaceOnly(surfaceTex,chosen,layer,0.,q,e,dqx,dqy,
                                          vec3(0.),vec4(.5,.5,0.,.5),vec2(1.));
        if(h.surface.a<branchCut-width)discard;
        h.surface.a=boughCoverage(h.surface.a,branchCut,width);
        return h;
    }

    // Near/mid trees: exact 3-view octahedral ray-plane parallax blending with
    // sorted-weight exact early rejection (w0 >= w1 >= w2) and occupancy-weighted
    // attribute reconstruction to prevent empty-texel bleeding.
    // The third view samples a reprojected hit, so it retains the
    // single-view gradient in its own basis.
    float level=projected?boughLevel(dqx,dqy,e,close):0.;
    BoughHit h0=boughSampleView(surfaceTex,detailTex,c0,layer,close,q,e,dqx,dqy,
                                projected,level,true);
    float wSum=w0;
    float occ0=w0*h0.surface.a;
    // The alpha histogram at bake time preserves a single view. Mixing
    // silhouettes reduces projected area most for equal weights.
    float pivot=branchCut-.12*(1.-w0);
    float cutoff=pivot-width;
    // Skip negligible corner weights (<3.5% / <4.5%, <1 LSB after tonemapping).
    float rem1=(w1>.035?w1:0.)+(w2>.045?w2:0.);
    if(occ0+rem1<cutoff*(wSum+rem1))discard;

    float alphaSum=occ0;
    float occSum=occ0;
    vec3 surfRgb=h0.surface.rgb*occ0;
    vec4 detailSum=h0.detail*occ0;
    float factorSum=h0.factor*occ0;
    float zSum=h0.z*occ0;

    if(w1>.035) {
        BoughHit h1=boughSampleView(surfaceTex,detailTex,c1,layer,close,q,e,dqx,dqy,
                                    projected,level,false);
        wSum+=w1;
        float occ=w1*h1.surface.a;
        alphaSum+=occ;
        float rem2=w2>.045?w2:0.;
        if(alphaSum+rem2<cutoff*(wSum+rem2))discard;
        occSum+=occ;
        surfRgb+=h1.surface.rgb*occ;
        detailSum+=h1.detail*occ;
        factorSum+=h1.factor*occ;
        zSum+=h1.z*occ;
    }
    if(w2>.045) {
        float avgFactor=occSum>1e-5?factorSum/occSum:1.;
        vec3 refPoint=e+avgFactor*(q-e);
        vec4 refDetail=occSum>1e-5?detailSum/occSum:h0.detail;
        BoughHit h2=boughSampleSurfaceOnly(surfaceTex,c2,layer,close,q,e,dqx,dqy,
                                           refPoint,refDetail,boughGradientScale(close));
        wSum+=w2;
        float occ=w2*h2.surface.a;
        alphaSum+=occ;
        occSum+=occ;
        surfRgb+=h2.surface.rgb*occ;
        detailSum+=h2.detail*occ;
        factorSum+=h2.factor*occ;
        zSum+=h2.z*occ;
    }
    if(alphaSum<cutoff*wSum||occSum<=1e-5)discard;
    float invOcc=1./occSum;
    float mask=boughCoverage(alphaSum/max(wSum,1e-4),pivot,width);
    return BoughHit(vec4(surfRgb*invOcc,mask),
                    detailSum*invOcc,factorSum*invOcc,zSum*invOcc);
}

BoughHit boughRead(sampler2DArray surfaceTex,sampler2DArray detailTex,float viewNoise) {
    return boughRead(surfaceTex,detailTex,viewNoise,false);
}

BoughHit boughReadShadow(sampler2DArray surfaceTex,sampler2DArray detailTex) {
    vec3 q=boughCrown.xyz;
    vec3 e=boughEye.xyz;
    vec3 dqx=dFdx(q),dqy=dFdy(q);
    uint pack=boughPack.x;
    BoughHit h=boughSampleView(surfaceTex,detailTex,pack&63u,
                               float((pack>>21)&15u),unpackUnorm4x8(boughPack.y).z,
                               q,e,dqx,dqy,false,0.,false);
    if(h.surface.a<branchCut)discard;
    return h;
}
#endif
#endif
