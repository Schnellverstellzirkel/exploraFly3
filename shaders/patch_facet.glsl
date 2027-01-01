#ifndef EXPLORA_PATCH_FACET
#define EXPLORA_PATCH_FACET

// Use the same binary32 arithmetic as terrain.vert. In particular,
// rounding the two absolute atlas coordinates can move a nominally
// diagonal vertex off the diagonal by a fraction of a grid cell.
vec2 patchMorphed(GridFrame grid,vec2 cell,vec2 odd,float radius,float clearance2) {
    vec2 d=relativeXY(grid,cell);
    float r=sqrt(max(clearance2,dot(d,d)));
    return cell-odd*smoothstep(.75,.9998,r/radius);
}

float patchOrient(vec2 a,vec2 b,vec2 p) {
    vec2 u=b-a,v=p-a;
    // Folding swaps X and Y. Both products must round alike so a point
    // on the diagonal stays on it. A fused multiply-subtract can leave
    // a positive residual in both orientations and skip the whole face.
    precise float area=u.x*v.y-u.y*v.x;
    return area;
}

// Choose the nearer dyadic boundary in atlas space. Decide which side
// of that boundary contains the hit before rounding it to atlas space.
vec2 patchFloor(GridFrame grid,vec2 cell,vec2 xy,float period) {
    vec2 nearest=roundEven(cell/period)*period;
    return nearest-period*vec2(lessThan(xy,relativeXY(grid,nearest)));
}

// Return the three counterclockwise vertices of the active terrain facet
// as columns in absolute survey-cell coordinates. xy is eye-relative in
// metres. limits holds the terrain density and squared clearance in m².
// Both step sizes are in survey cells. stepCell precedes geomorphing.
mat3x2 patchFacetAt(GridFrame grid,vec2 limits,vec2 xy,float minimumStepCell,
                    out float stepCell) {
    float d2=max(limits.y,dot(xy,xy));
    float base=minimumStepCell*grid.eye.w*limits.x;
    float level=ceil(.5*log2(max(1.,d2/(base*base))));
    // The 4096-cell root tile has the same 16 intervals as its children.
    stepCell=min(256.,minimumStepCell*exp2(level));
    vec2 cell=gridPoint(grid,xy);
    // The CPU splits a tile using its closest point. Within one tile
    // diagonal of a transition the child may be fully collapsed.
    float span=16.*stepCell;
    vec2 lo=relativeXY(grid,patchFloor(grid,cell,xy,span));
    vec2 gap=max(vec2(0.),max(lo,-lo-span*grid.eye.w));
    float end=stepCell*grid.eye.w*limits.x;
    if(stepCell>minimumStepCell && max(limits.y,dot(gap,gap))<.25*end*end) stepCell*=.5;

    // A block of 2x2 terrain intervals has eight triangular facets.
    // Split at the actual middle vertex, then fold the upper half.
    vec2 a=patchFloor(grid,cell,xy,2.*stepCell);
    vec2 i=a+2.*stepCell;
    float radius=stepCell*grid.eye.w*limits.x;
    vec2 e=patchMorphed(grid,a+stepCell,vec2(stepCell),radius,limits.y);
    // Measure the diagonal after the same eye-relative conversion as
    // terrain.vert. At long range the two axes can round differently.
    vec2 origin=relativeXY(grid,a);
    vec2 local=xy-origin;
    vec2 mid=relativeXY(grid,e)-origin;
    vec2 last=relativeXY(grid,i)-origin;
    bool upper=local.x+local.y<mid.x+mid.y
               ? (mid.y==0. || patchOrient(vec2(0.),mid,local)>0.)
               : patchOrient(mid,last,local)>0.;
    vec2 east=upper?vec2(0.,stepCell):vec2(stepCell,0.);
    vec2 north=east.yx;
    vec2 b=patchMorphed(grid,a+east,east,radius,limits.y);
    vec2 f=patchMorphed(grid,i-north,north,radius,limits.y);
    vec2 low=relativeXY(grid,b)-origin;
    vec2 high=relativeXY(grid,f)-origin;
    if(upper) {
        local=local.yx;
        low=low.yx;
        mid=mid.yx;
        high=high.yx;
        last=last.yx;
    }
    vec2 u=b,v=f,w=e;
    if(low.x>0. && mid.y>0. && patchOrient(low,mid,local)>=0. &&
       patchOrient(vec2(0.),mid,local)<=0.) {
        u=a; v=b;
    } else if(patchOrient(mid,high,local)>=0. && patchOrient(mid,last,local)<=0.) {
        u=e; w=i;
    } else if(high.y>0. && patchOrient(low,high,local)<=0.) {
        v=a+2.*east; w=f;
    }
    return upper?mat3x2(u,w,v):mat3x2(u,v,w);
}

mat3x2 patchFacet(GridFrame grid,vec2 limits,vec2 xy,out float stepCell) {
    return patchFacetAt(grid,limits,xy,.25,stepCell);
}
#endif
