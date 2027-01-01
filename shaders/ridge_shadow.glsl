layout(binding=38) uniform sampler2D ridgeDepth;

// In light space the depth of a receiver plane is affine. Compare
// against the plane at each texel, not four copies of the point depth.
// The 16-bit field stores larger values towards the sun.
float ledgeLight(vec3 p,vec3 n,float host,float pitch) {
    if(ridgeCentre[0].w<=0.||host<=.001||pitch>=1.8)return 1.;
    float incidence=dot(n,sun.xyz);
    if(incidence<=0.)return 1.;
    vec2 gradient=-vec2(dot(n,ridgeRight.xyz),dot(n,ridgeUp.xyz))/max(.16,incidence);
    vec2 dims=vec2(textureSize(ridgeDepth,0));
    float size=.25*dims.y;
    float inner=size-2.;
    vec3 shaft=vec3(dot(p,ridgeRight.xyz),dot(p,ridgeUp.xyz),dot(p,sun.xyz));
    vec2 distance2=dot(p,p)*vec2(ridgeRight.w*ridgeCentre[0].w*ridgeCentre[0].w,
                                  ridgeUp.w*ridgeCentre[1].w*ridgeCentre[1].w);
    if(distance2.y>=1.)return 1.;
    float remain=1.;
    float blocked=0.;
    for(int k=0;k<2;++k) {
        vec4 field=ridgeCentre[k];
        vec3 delta=shaft*field.w+field.xyz;
        float r=max(abs(delta.x),abs(delta.y));
        if(r>=1.5||distance2[k]>=1.)continue;
        vec4 origin=ridgeOffset[k];
        vec2 uv=delta.xy+origin.xy;
        // The window follows the aim continuously. The ring of virtual
        // tiles slides only at its edge, where the finer footprint has
        // already faded out.
        ivec2 tile=clamp(ivec2(uv),ivec2(0),ivec2(3));
        int code=int(bitfieldExtract(ridgeSlabs[k][tile.y],8*tile.x,8));
        if(code==0)continue;
        float z=delta.z-float(code-128);
        if(abs(z)>=4.75) continue;
        float support=1.-smoothstep(k==0?.24:.18+.315*smoothstep(.35,1.,ridgeUp.w/ridgeRight.w),1.,distance2[k]);
        float coverage=min(support,1.-smoothstep(1.22,1.5,r))*(1.-smoothstep(3.75,4.75,abs(z)))*remain;
        vec2 slot=vec2((tile+ivec2(origin.zw))&3)+vec2(4*k,0);
        vec2 st=fract(uv)*inner+.5;
        vec2 f=fract(st);
        vec2 texel=slot*size+floor(st)+1.;
        vec4 height=textureGather(ridgeDepth,texel/dims,0);
        // Express both terms in projected texels.
        vec4 taps=(height-(.5+.1*z))*(10.*inner);
        vec4 correction=gradient.yyxx*vec4(1.,1.,0.,0.)+gradient.xxxx*vec4(0.,1.,1.,0.);
        vec4 gap=taps+dot(f,gradient)-correction;
        vec4 weights=vec4((1.-f.x)*f.y,f.x*f.y,f.x*(1.-f.y),(1.-f.x)*(1.-f.y));
        float bias=(k==0?.56:.70)/max(.29,incidence);
        blocked+=dot(weights,smoothstep(vec4(bias),vec4(bias*1.72),gap))*coverage;
        remain-=coverage;
        if(remain<.001)break;
    }
    return 1.-blocked*host*(1.-smoothstep(.48,1.8,pitch));
}
