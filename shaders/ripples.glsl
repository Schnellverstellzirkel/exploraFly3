struct Ripples { vec2 slope; float unresolved; };

// Product rule for the gradient of sum w_i h_i in band coordinates.
// Omitting the derivative of the weights decouples normals from crests.
vec2 phaseSlope(WavePatch a,vec3 h) {
    vec3 b=a.b;
    vec3 r=h-a.w*dot(a.w,h);
    vec3 g=(3.*b*b+1.5*b.x*b.y*b.z)*r+1.5*b.yzx*b.zxy*dot(r,b);
    return vec2(g.y-g.x,(2.*g.z-g.x-g.y)*.57735026919)*(a.invNorm*a.scale);
}

Ripples ripples(vec2 p,float mpp,vec4 gain) {
    vec2 g=vec2(0.);
    float variance=0.;
    for(int i=0;i<4;i++) {
        vec4 band=waterBands[i]; // cos, sin, reciprocal period, mean-square slope
        float lod=log2(max(1.e-6,mpp*128.*band.z));
        float amp=gain[i];
        if(lod>=5.||amp==0.){variance+=band.w*amp*amp;continue;}
        mat2 orientation=mat2(band.xy,vec2(-band.y,band.x));
        WavePatch a=wavePatch(i,p);
        vec4 x=textureLod(sea,vec3(a.uv0,i),lod);
        vec4 y=textureLod(sea,vec3(a.uv1,i),lod);
        vec4 z=textureLod(sea,vec3(a.uv2,i),lod);
        vec2 s=x.yz*a.w.x+y.yz*a.w.y+z.yz*a.w.z+phaseSlope(a,vec3(x.x,y.x,z.x));
        vec3 residual=vec3(x.w-dot(x.yz,x.yz),y.w-dot(y.yz,y.yz),z.w-dot(z.yz,z.yz));
        float local=max(0.,dot(a.w*a.w,residual));
        float w=1.-smoothstep(3.,5.,lod);
        g+=orientation*s*(w*amp);
        variance+=amp*amp*(mix(band.w,local,w)+w*(1.-w)*dot(s,s));
    }
    return Ripples(g,variance);
}
