vec4 shadowEnvelope(sampler2D atlas,vec2 cell) {
    vec2 p=sweep.x>0.?cell.yx:cell;
    p.y-=sweep.z*((p.x-sweep.w)*sweep.y);
    vec2 uv=gridUv(grid,sweep.x>0.?p.yx:p);
    return textureLod(atlas,uv,0.);
}
float groundLight(sampler2D atlas,vec2 cell) {
    vec2 edge=shadowEnvelope(atlas,cell).zw;
    return smoothstep(edge.x-1.6,edge.y+1.6,1.);
}
// Adapt the earlier point-sample receiver to the current land shader API.
float receiverLight(sampler2D atlas,vec2 cell,vec3 macro,vec3 V,float pixel) {
    return groundLight(atlas,cell);
}
float airLight(sampler2D atlas,vec2 cell,float z) {
    vec2 p=gridUv(grid,cell);
    if(any(lessThan(p,vec2(0))) || any(greaterThanEqual(p,vec2(1))))return 1.;
    vec2 edge=shadowEnvelope(atlas,cell).xy;
    return smoothstep(edge.x-1.6,edge.y+1.6,z+.7);
}
