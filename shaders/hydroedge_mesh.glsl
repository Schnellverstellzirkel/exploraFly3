#include "patch_facet.glsl"

vec3 hydroVertex(sampler2D heights,GridFrame grid,vec2 cell) {
    vec2 d=relativeXY(grid,cell);
    float h=elevation(heights,grid,cell);
#ifdef GRADE_BINDING
    vec2 grade=gradeAt(cell);
    h+=grade.x*grade.y;
#endif
    return vec3(d,h-grid.eye.z-dropAt(d));
}

// The normal may be unnormalized. Its scale cancels from the area formula.
vec3 hydroFacet(sampler2D heights,GridFrame grid,vec2 limits,vec2 xy,out vec3 vertex) {
    float stepCell;
    mat3x2 corners=patchFacet(grid,limits,xy,stepCell);
    vertex=hydroVertex(heights,grid,corners[0]);
    vec3 second=hydroVertex(heights,grid,corners[1]);
    vec3 third=hydroVertex(heights,grid,corners[2]);
    return cross(second-vertex,third-vertex);
}

float hydroContact(sampler2D heights,GridFrame grid,Lens lens,vec2 limits,
                   vec3 p,vec3 normal,float pitch,bool dry) {
    vec3 anchor;
    vec3 n=hydroFacet(heights,grid,limits,p.xy,anchor);
    // A foreground cliff may hide a separate water surface behind it.
    // Its silhouette needs a visibility filter independent of the shore.
    if(n.z<=0. || (dot(n,p-anchor)<0.)!=dry) return dry?0.:1.;
    float depth=dot(normal,p);
    float scale=2.*lens.up.w*pitch*dot(lens.forward.xyz,p);
    float reach=.5*scale*(abs(dot(normal,lens.right.xyz))+abs(dot(normal,lens.up.xyz)));
    if(-depth<=reach) return dry?0.:1.;
    float wet=0.;
    for(int i=0;i<4;i++) {
        vec2 offset=vec2(i&1,i>>1)*.5-.25;
        vec3 shift=scale*(lens.right.xyz*offset.x-lens.up.xyz*offset.y);
        float ratio=depth/(depth+dot(normal,shift));
        vec3 q=(p+shift)*ratio;
        vec3 a;
        vec3 facet=hydroFacet(heights,grid,limits,q.xy,a);
        float height=dot(facet,q-a);
        vec3 plane=facet-normal*(dot(facet,a)/depth);
        vec2 gradient=(.5*scale*ratio)*vec2(dot(plane,lens.right.xyz),-dot(plane,lens.up.xyz));
        wet+=hydroArea(height,gradient);
    }
    return .25*wet;
}
