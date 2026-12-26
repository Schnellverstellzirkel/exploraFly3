// Orthographic map in aircraft-centred light space. Evaluate each texel
// against the continuous receiver tangent, before bump mapping. A facet
// normal derived from screen derivatives would abruptly switch off the
// entire triangle at the terminator even where its smooth skin is lit.
float aircraftSun(sampler2D atlas,vec3 p,vec3 n) {
    float nl=dot(n,sun.xyz);
    float size=float(textureSize(atlas,0).x);
    float metre=1./(lightX.w*size);
    float slope=sqrt(max(0.,1.-nl*nl));
    vec3 q=lightSpace(p+n*(.25*slope*metre));

    // Snap the gather to the quartet centre so the hardware cannot
    // choose a neighbouring quartet by rounding a near-edge fraction.
    vec2 gridPos=q.xy*size-.5;
    vec2 f=fract(gridPos);
    vec4 depth=textureGather(atlas,(floor(gridPos)+1.)/size);
    vec4 dx=vec4(0.,1.,1.,0.)-f.x;
    vec4 dy=vec4(1.,1.,0.,0.)-f.y;
    vec2 rise=vec2(dot(n,lightX.xyz),dot(n,lightY.xyz))/lightX.w;
    vec4 distanceToPlane=(depth-q.z)*(size*nl)+dx*rise.x+dy*rise.y;
    const float bias=.16;
    vec4 mask=step(vec4(1e-8),depth)*smoothstep(vec4(bias),vec4(2.*bias),distanceToPlane);
    vec2 row=mix(mask.wx,mask.zy,f.x);
    return nl>0.?1.-mix(row.x,row.y,f.y):0.;
}
