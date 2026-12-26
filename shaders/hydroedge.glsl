// Coverage of a straight wet/dry boundary over a square pixel. f is positive
// on the wet side, df is its change over one pixel in each raster direction.
float hydroArea(float f,vec2 df) {
    vec2 v=abs(df);
    float a=max(v.x,v.y), b=min(v.x,v.y);
    float reach=.5*(a+b)-abs(f);
    if(reach<=0.) return f>0.?1.:0.;
    // In the triangular tails, both coordinates are constrained. Else
    // the boundary cuts opposite sides of the pixel, leaving a trapezoid.
    float cap=min(reach,b);
    float side=(reach-cap*(1.-.5*cap/max(b,1.e-30)))/a;
    return f>0.?1.-side:side;
}
#include "hydroedge_mesh.glsl"

// Gather west, east, north, south. pixel is the top left corner, in pixels.
// Normalized gather coordinates land half a texel away from a tap change.
vec4 hydroCross(sampler2D map,vec2 pixel,vec2 pitch,vec4 nw) {
    vec4 se=textureGather(map,(pixel+1.)*pitch,0);
    return vec4(nw.x,se.z,nw.z,se.x);
}

vec4 hydroCross(sampler2D map,vec2 pixel,vec2 pitch) {
    return hydroCross(map,pixel,pitch,textureGather(map,pixel*pitch,0));
}

// At a shoreline, terrain clipped at mean sea level is absent on the sea
// side. Fit inverse depth from the visible side only. A real foreground
// occluder with no zero crossing inside this pixel retains its visibility.
vec4 hydroResidual(vec4 terrainZ,sampler2D crest,vec2 pixel,vec2 pitch,
                   float seaZ,vec2 ds,bool waves) {
    vec4 level=seaZ+vec4(-ds.x,ds.x,-ds.y,ds.y);
    if(waves) level=max(level,hydroCross(crest,pixel,pitch));
    return terrainZ-level;
}

float hydroSea(sampler2D land,sampler2D crest,vec2 pixel,vec2 pitch,float z,
               float seaZ,float waveZ,vec2 ds,vec4 sides) {
    float q=z-max(seaZ,waveZ);
    bool dry=q>0.;
    bool waves=waveZ>0.;
    // A clipped half plane crossing this pixel always has a dry axial
    // neighbour. Choose the most interior one, avoiding extrapolation
    // along a tangent to the edge.
    vec2 delta=vec2(0.);
    if(!dry) {
        vec2 best=max(sides.xz,sides.yw);
        q=max(best.x,best.y);
        if(sides.x==q) delta.x=-1.;
        else if(sides.y==q) delta.x=1.;
        else if(sides.z==q) delta.y=-1.;
        else delta.y=1.;
        vec4 shifted=hydroCross(land,pixel+delta,pitch);
        sides=hydroResidual(shifted,crest,pixel+delta,pitch,seaZ+dot(ds,delta),ds,waves);
    }
    vec2 back=sides.xz, front=sides.yw;
    vec2 gradient=max(front,vec2(q))-max(back,vec2(q));
    float centre=q-dot(delta,gradient);
    if(!dry && centre>0.) return 1.;
    return hydroArea(-centre,gradient);
}

// Use the native flood-mask contour, keeping sub-texel coordinates relative
// to the eye. The anchor contains integer atlas coordinates.
float hydroLakeCell(sampler2D lake,GridFrame grid,vec2 local,mat2 dc) {
    vec2 corner=floor(local);
    vec2 t=local-corner;
    vec4 k=textureGather(lake,(grid.anchor.xy+corner+1.)*grid.anchor.zw,0);
    vec2 rows=mix(k.wx,k.zy,t.x);
    float f=mix(rows.x,rows.y,t.y)-.448;
    vec2 g=vec2(mix(k.z-k.w,k.y-k.x,t.y),rows.y-rows.x);
    return hydroArea(f,g*dc);
}

float hydroLake(sampler2D lake,GridFrame grid,vec2 local,mat2 dc,float centre) {
    vec2 span=abs(dc[0])+abs(dc[1]);
    float width=max(span.x,span.y);
    // At a saturated 5x5 binomial mask vertex, moving 1.5 cells along
    // both axes changes the filter by at most (256-13*13)/255.
    if(width<=3. && (centre==0. || centre==1.)) return centre;
    if(width<=.5) return hydroLakeCell(lake,grid,local,dc);
    float wet=0.;
    for(int i=0;i<4;i++) {
        vec2 offset=vec2(i&1,i>>1)*.5-.25;
        wet+=hydroLakeCell(lake,grid,local+dc*offset,.5*dc);
    }
    return .25*wet;
}

// Perspective-correct change of terrain coordinates per raster pixel.
// Choose the lower depth change on either side of a possible occluder.
mat2 hydroFootprint(vec4 sides,vec2 pitch,float z,vec2 p,
                    Lens lens,GridFrame grid) {
    vec2 back=z-sides.xz,front=sides.yw-z;
    vec2 dz=mix(front,back,lessThan(abs(back),abs(front)));
    float k=2.*lens.up.w*pitch.y*lens.forward.w;
    return mat2(k*lens.right.xy-p*dz.x,-k*lens.up.xy-p*dz.y)/(z*grid.eye.w);
}

// lake selects the level supplied to water(). 'water' is a linear radiance
// weight. Axial depth and visibility for later passes remain unfiltered.
struct HydroEdge { float water; bool lake; };

HydroEdge hydroEdge(sampler2D land,sampler2D lake,sampler2D crest,sampler2D heights,
                    Lens lens,GridFrame grid,vec2 limits,ivec2 pixel,vec2 pitch,
                    vec3 ray,vec4 nw,float seaDistance,float waveZ) {
    float z=nw.y;
    vec4 neighbors=hydroCross(land,vec2(pixel),pitch,nw);
    float axial=dot(lens.forward.xyz,ray);
    float seaZ=lens.forward.w/(seaDistance*axial);
    bool dry=z>max(seaZ,waveZ);
    if(dry) {
        vec2 p=ray.xy*(lens.forward.w/(z*axial));
        vec2 local=(grid.eye.xy+p)/grid.eye.w;
        float value=textureLod(lake,gridUv(grid,grid.anchor.xy+local),0.).r;
        float width=2.*lens.up.w*pitch.y*lens.forward.w/(z*grid.eye.w);
        // The entire pixel must point above the horizon to exclude a
        // horizontal lake on a large footprint. Retain the contour itself.
        bool distant=ray.z<2.*pitch.y*lens.up.w && width> -2.*ray.z;
        if(value>=1. && !distant) return HydroEdge(1.,true);
        if(value>0. || distant) {
            mat2 dc=hydroFootprint(neighbors,pitch,z,p,lens,grid);
            float w=hydroLake(lake,grid,local,dc,value);
            if(w>0.) return HydroEdge(w,true);
        }
    }
    if(seaDistance>1.e10) return HydroEdge(waveZ>0. && !dry?1.:0.,false);
    if(!dry && all(equal(neighbors,vec4(0.)))) return HydroEdge(1.,false);
    // Inverse depth is affine on the plane tangent to the water surface.
    vec3 n=vec3(0.,0.,earthMeters+grid.eye.z)+ray*seaDistance;
    float incidence=dot(n,ray);
    if(incidence>=0.) return HydroEdge(z>max(waveZ,seaZ)?0.:1.,false);
    float k=2.*lens.up.w*pitch.y*lens.forward.w/(seaDistance*incidence);
    vec2 ds=k*vec2(dot(n,lens.right.xyz),-dot(n,lens.up.xyz));
    vec4 sides=hydroResidual(neighbors,crest,vec2(pixel),pitch,seaZ,ds,waveZ>0.);
    if(dry && all(greaterThan(sides,vec4(0.)))) return HydroEdge(0.,false);
    if(!dry && all(lessThanEqual(sides,vec4(0.)))) return HydroEdge(1.,false);
    if(limits.x>0. && waveZ<=0.)
        return HydroEdge(hydroContact(heights,grid,lens,limits,ray*seaDistance,n,pitch.y,dry),false);
    return HydroEdge(hydroSea(land,crest,vec2(pixel),pitch,z,seaZ,waveZ,ds,sides),false);
}
