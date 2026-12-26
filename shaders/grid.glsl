struct GridFrame { vec4 anchor; vec4 eye; };

vec2 gridUv(GridFrame grid, vec2 cell) {
    return (cell+.5)*grid.anchor.zw;
}
vec2 relativeXY(GridFrame grid, vec2 cell) {
    return (cell-grid.anchor.xy)*grid.eye.w-grid.eye.xy;
}
vec2 gridPoint(GridFrame grid, vec2 relative) {
    return grid.anchor.xy+(relative+grid.eye.xy)/grid.eye.w;
}
float filteredElevation(sampler2D heights, GridFrame grid, vec2 cell) {
    return textureLod(heights,gridUv(grid,cell),0.).r*(65535./16.)-128.;
}
float elevation(sampler2D heights,GridFrame grid,vec2 cell) {
    // Request the centre of a 2×2 footprint so hardware sub-texel rounding
    // can't choose the adjacent cell. Compute its weights in shader floats.
    vec2 p=floor(cell);
    vec4 z=textureGather(heights,(p+1.)*grid.anchor.zw,0)*(65535./16.)-128.;
    vec2 f=cell-p;
    vec2 rows=mix(z.wx,z.zy,f.x);
    return mix(rows.x,rows.y,f.y);
}

// Eye-tangent chart for the renderable region. The simulation remains in
// local metres. Rationalized forms avoid large differences of nearby radii.
const float earthMeters=6371000.;
float dropAt(vec2 xy) {
    float q=dot(xy,xy);
    return q/(earthMeters+sqrt(max(0.,earthMeters*earthMeters-q)));
}
float seaHit(float eye,vec3 ray) {
    float h=max(.01,eye);
    float g=h*(2.*earthMeters+h);
    float x=(earthMeters+h)*ray.z;
    float det=x*x-g;
    return x<0. && det>=0.?g/(-x+sqrt(det)):1.e12;
}
