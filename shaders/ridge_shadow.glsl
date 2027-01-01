layout(binding=38) uniform sampler2D ridgeDepth;

// In light space the depth of a receiver plane is affine. Compare
// against the plane at each texel, not four copies of the point depth.
// The 16-bit field stores larger values towards the sun.
float ledgeLight(vec3 p,vec3 n,float host,float pitch) {
    if(ridgeCentre[0].w<=0.||host<=.001||pitch>=1.8)return 1.;
    float incidence=dot(n,sun.xyz);
    if(incidence<=0.)return 1.;
    vec2 gradient=-vec2(dot(n,ridgeRight.xyz),dot(n,ridgeUp.xyz))/max(.16,incidence);
    float dim=float(textureSize(ridgeDepth,0).y);
    float remain=1.;
    float blocked=0.;
    for(int k=0;k<2;++k) {
        vec4 field=ridgeCentre[k];
        vec3 delta=(p+field.xyz)*field.w;
        vec3 uvw=vec3(dot(delta,ridgeRight.xyz),dot(delta,ridgeUp.xyz),dot(delta,sun.xyz));
        float r=max(max(abs(uvw.x),abs(uvw.y)),abs(uvw.z)*.62);
        if(r>=.98)continue;
        float coverage=(1.-smoothstep(.76,.98,r))*remain;
        vec2 st=(.5+.5*uvw.xy)*dim-.5;
        vec2 f=fract(st);
        vec2 texel=floor(st)+1.;
        vec2 sampleAt=(texel/dim+vec2(float(k),0.))*vec2(.5,1.);
        vec4 height=textureGather(ridgeDepth,sampleAt,0);
        // Express both terms in projected texels.
        vec4 taps=(height-(.5+.25*uvw.z))*(2.*dim);
        vec4 correction=gradient.yyxx*vec4(1.,1.,0.,0.)+gradient.xxxx*vec4(0.,1.,1.,0.);
        vec4 gap=taps+dot(f,gradient)-correction;
        vec4 weights=vec4((1.-f.x)*f.y,f.x*f.y,f.x*(1.-f.y),(1.-f.x)*(1.-f.y));
        float bias=(k==0?.58:1.04)/max(.29,incidence);
        blocked+=dot(weights,smoothstep(vec4(bias),vec4(bias*1.72),gap))*coverage;
        remain-=coverage;
        if(remain<.001)break;
    }
    return 1.-blocked*host*(1.-smoothstep(.48,1.8,pitch));
}
