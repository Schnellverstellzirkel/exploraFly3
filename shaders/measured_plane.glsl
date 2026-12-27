// Inverse axial depth is affine on a projected planar triangle. Pick
// the side that predicts the centre from its first two neighbours,
// separately in x and y. This rejects the far side of a silhouette.
float slopeAt(vec2 neg,vec2 pos,float z) {
    vec2 d=vec2(z-neg.x,pos.x-z);
    vec2 e=abs(vec2(2.*neg.x-neg.y,2.*pos.x-pos.y)-z);
    // Prefer a small step in the case of two equally curved surfaces.
    vec2 residual=e+.015*abs(d);
    return residual.x<residual.y?d.x:d.y;
}

vec3 measuredPlane(sampler2D depths,ivec2 pixel,ivec2 dims,Lens camera,float z,vec3 ray) {
    // Limit the second sample to the actual viewport (the cabin mirror
    // can occupy only a sub-rectangle of its backing depth image).
    ivec2 hi=dims-1;
    vec2 l=vec2(texelFetch(depths,ivec2(max(pixel.x-1,0),pixel.y),0).x,
                texelFetch(depths,ivec2(max(pixel.x-2,0),pixel.y),0).x);
    vec2 r=vec2(texelFetch(depths,ivec2(min(pixel.x+1,hi.x),pixel.y),0).x,
                texelFetch(depths,ivec2(min(pixel.x+2,hi.x),pixel.y),0).x);
    vec2 t=vec2(texelFetch(depths,ivec2(pixel.x,max(pixel.y-1,0)),0).x,
                texelFetch(depths,ivec2(pixel.x,max(pixel.y-2,0)),0).x);
    vec2 b=vec2(texelFetch(depths,ivec2(pixel.x,min(pixel.y+1,hi.y)),0).x,
                texelFetch(depths,ivec2(pixel.x,min(pixel.y+2,hi.y)),0).x);
    vec2 delta=vec2(slopeAt(l,r,z),slopeAt(t,b,z));
    if(pixel.x==0)delta.x=r.x-z;
    if(pixel.x==hi.x)delta.x=z-l.x;
    if(pixel.y==0)delta.y=b.x-z;
    if(pixel.y==hi.y)delta.y=z-t.x;
    // Solve the unit-incidence plane directly in camera space. No
    // subtraction of nearly equal reconstructed kilometre coordinates.
    vec2 partial=delta*vec2(-.5,.5)*vec2(dims)/vec2(camera.right.w,camera.up.w);
    vec3 n=partial.x*camera.right.xyz+partial.y*camera.up.xyz;
    vec3 f=camera.forward.xyz;
    return normalize(n-f*(z+dot(n,ray)/dot(f,ray)));
}
