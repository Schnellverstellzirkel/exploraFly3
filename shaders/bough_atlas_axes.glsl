#ifndef FLY_BOUGH_AXES
#define FLY_BOUGH_AXES
// x,y measured in crown radii. z in half-heights above mid-stem.
const vec2 boughSpan=vec2(1.25,1.34);
const vec2 boughScale=vec2(28./64.,36./80.)/boughSpan;
const float boughGridN=8.;
const float boughGridInv=1./8.;
// Biased hemispherical octahedral grid: smoothly spans v.z in [-0.355 (axes) / -0.473 (diag), +1.0]
// with ~14 deg uniform angular spacing and zero polar singularity.
const float boughOctBias=.38;
const float boughTau=6.28318530718;
const float boughDepthSpan=3.2;

vec3 boughOctToDir(vec2 oct) {
    vec2 xy=vec2(oct.x+oct.y,oct.x-oct.y)*.5;
    float z=1.-(1.+boughOctBias)*(abs(xy.x)+abs(xy.y));
    return normalize(vec3(xy,z));
}

// Exact algebraic inverse of boughOctToDir. Rays below the rim clamp radially onto the rim.
vec2 boughDirToOct(vec3 d) {
    float r1=abs(d.x)+abs(d.y);
    float denom=max(max(r1,1e-6),d.z+(1.+boughOctBias)*r1);
    vec2 xy=d.xy/denom;
    return clamp(vec2(xy.x+xy.y,xy.x-xy.y),-1.,1.);
}

vec3 boughCellDir(ivec2 cell) {
    return boughOctToDir(vec2(cell)*(2./7.)-1.);
}

// Right-handed horizon-aligned orthonormal frame mat3(right, up, viewDir).
mat3 boughFrame(vec3 dir) {
    float h2=dot(dir.xy,dir.xy);
    vec3 right=h2>1e-8?vec3(-dir.y,dir.x,0.)*inversesqrt(h2):vec3(1.,0.,0.);
    vec3 up=cross(dir,right);
    return mat3(right,up,dir);
}

mat3 boughCellAxes(ivec2 cell) {
    return boughFrame(boughCellDir(cell));
}
#endif
