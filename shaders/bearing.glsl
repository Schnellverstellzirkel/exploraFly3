#ifndef EXPLORA_FOREST_GROUND
#define EXPLORA_FOREST_GROUND
// The outer ring stores one elevation per uncollapsed ground vertex.
// Gather once per cell for all grass and understorey candidates.
vec4 bearingCell(sampler2D ground,ivec2 cell) {
    ivec2 size=textureSize(ground,0);
    ivec2 at=cell&(size-1);
    return textureGather(ground,vec2(at+1)/vec2(size)).wzxy;
}
// Heights are sampled on the outer erosion ring. Within 175 m even the
// lowest density (96) keeps the 2.5 m triangles fully expanded. Subtract
// the anchor before multiplying to retain sub-millimetre XY on every island.
// Return absolute metres and both derivatives on the SW to NE triangulation.
vec3 bearingPlane(sampler2D ground,GridFrame g,vec2 xy) {
    vec2 local=(xy+g.eye.xy)*.4;
    vec4 z=bearingCell(ground,4*ivec2(g.anchor.xy)+ivec2(floor(local)));
    vec2 p=fract(local);
    vec2 slope=p.x<p.y?z.wz-z.zx:z.yw-z.xy;
    return vec3(z.x+dot(slope,p),.4*slope);
}
#endif
