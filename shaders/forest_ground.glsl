layout(binding=19) uniform sampler2D stemGround;
layout(binding=20) uniform sampler2D stemDetail;
#include "bearing.glsl"

// Base elevations are the measured 2.5 m triangles. At larger spacings
// follow the terrain morph, including its altitude floor. Evaluate one
// local collapse factor for all three corners of the terrain triangle.
vec3 alignStem(vec3 root,uint site,float d2) {
    float r=sqrt(max(support.y,dot(root.xy,root.xy)))*support.x;
    // The rolling 320 m erosion cache includes any missing survey relief.
    // Its outer 20 m are reserved for anchor movement and the gather.
    if((site&0x00100010u)==0u&&d2<90000.&&r<.25&&support.y<90000.){
        float weight=(1.-smoothstep(236.,300.,sqrt(d2)))*(1.-smoothstep(.1875,.25,r));
        root.z=mix(root.z,bearingPlane(stemDetail,grid,root.xy).x-grid.eye.z,weight);
    }
    if(r<=.1875)return root;
    vec2 cell=gridPoint(grid,root.xy);
    float h;
    if(r<=.75){
        // The intermediate 5 m surface retains ~.76 of the measured
        // detail above the 10 m triangle in both Norwegian surveys.
        vec4 z=textureGather(stemGround,(floor(cell)+1.)*grid.anchor.zw).wzxy;
        vec2 f=fract(cell);
        vec2 slope=f.x<f.y?z.wz-z.zx:z.yw-z.xy;
        h=z.x+dot(slope,f);
    }else{
        // Each pair of intervals collapses its odd node towards the
        // lower even one. Invert that split before choosing a diagonal.
        float s=exp2(ceil(log2(r)));
        float split=1.-smoothstep(.75,.9998,r/s);
        vec2 a=floor(cell*(.5/s))*(2.*s);
        vec2 halfStep=step(vec2(split*s),cell-a);
        vec2 lo=a+halfStep*(split*s);
        vec2 span=mix(vec2(split*s),vec2((2.-split)*s),halfStep);
        vec2 f=(cell-lo)/span;
        vec2 mid=lo+(f.x<f.y?vec2(0.,span.y):vec2(span.x,0.));
        float z0=textureLod(stemGround,gridUv(grid,lo),0.).r;
        float z1=textureLod(stemGround,gridUv(grid,mid),0.).r;
        float z2=textureLod(stemGround,gridUv(grid,lo+span),0.).r;
        h=z0+(z1-z0)*max(f.x,f.y)+(z2-z1)*min(f.x,f.y);
    }
    float delta=h*(65535./16.)-128.-grid.eye.z-root.z;
    float a=smoothstep(.1875,.25,r), b=smoothstep(.375,.5,r);
    float correction=float(int(site&16u)-int((site>>16)&16u))*(.625/16.);
    // At halfway through the second collapse the displaced 5 m
    // vertices lie on the 2.5 m grid again. Keep half the fine detail.
    float blend=.25*a+.75*b-.5*b*(1.-b);
    root.z+=clamp(blend*delta+a*(1.-b)*(1.-b)*correction,-support.z,support.z);
    return root;
}
