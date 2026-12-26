#ifndef EXPLORA_EROSION_CONTACT_GLSL
#define EXPLORA_EROSION_CONTACT_GLSL
#include "erosion.glsl"
#include "patch_facet.glsl"

// Eye-relative XY in metres. limits = density and squared clearance, as
// in the primary terrain pass. Caller selects the actual finest cell step.
// Use erosionGroundAt directly when every contacted patch is uncollapsed.
vec3 erosionContact(sampler2D heights,GridFrame grid,sampler2D lakes,vec2 xy,
                    vec2 limits,float minimumStepCell) {
    float stepCell;
    mat3x2 cell=patchFacetAt(grid,limits,xy,minimumStepCell,stepCell);
    vec2 a=relativeXY(grid,cell[0]);
    vec2 b=(cell[1]-cell[0])*grid.eye.w,c=(cell[2]-cell[0])*grid.eye.w;
    vec3 z;
    for(int k=0;k<3;k++) {
        float h=stepCell>=1.?elevation(heights,grid,cell[k])
                           :erosionHeight(heights,grid,cell[k],lakes);
        z[k]=h-dropAt(relativeXY(grid,cell[k]));
    }
    // Interpolate on the projected triangle. Its apparent world altitude
    // includes the camera chart's small analytic curvature correction.
    float det=b.x*c.y-b.y*c.x;
    if(det<=0.)return vec3(z.x+dropAt(a),0.,0.);
    vec2 g=((z.y-z.x)*vec2(c.y,-c.x)+(z.z-z.x)*vec2(-b.y,b.x))/det;
    float height=z.x+dot(xy-a,g)+dropAt(xy);
    return vec3(height,g+xy*inversesqrt(earthMeters*earthMeters-dot(xy,xy)));
}
#endif
