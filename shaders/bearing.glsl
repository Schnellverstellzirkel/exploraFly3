#ifndef EXPLORA_FOREST_GROUND
#define EXPLORA_FOREST_GROUND
// Heights are sampled on the outer erosion ring. Within 175 m even the
// lowest density (96) keeps the 2.5 m triangles fully expanded. Subtract
// the anchor before multiplying to retain sub-millimetre XY on every island.
// Return absolute metres and both derivatives on the SW to NE triangulation.
vec3 bearingPlane(sampler2D ground,GridFrame g,vec2 xy) {
    vec2 local=(xy+g.eye.xy)*.4;
    ivec2 mask=textureSize(ground,0)-1;
    ivec2 base=(4*ivec2(g.anchor.xy)+ivec2(floor(local)))&mask;
    vec4 z=textureGather(ground,vec2(base+1)/vec2(mask+1)).wzxy;
    vec2 p=fract(local);
    vec2 slope=p.x<p.y?z.wz-z.zx:z.yw-z.xy;
    return vec3(z.x+dot(slope,p),.4*slope);
}
#endif
