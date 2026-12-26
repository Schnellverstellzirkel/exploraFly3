// Project the same regular, geomorphed patch surface as terrain.vert.
// One 2x2 quad of the uncollapsed lattice has eight triangular facets.
// Every other vertex tends continuously to the preceding even coordinate.
float hydroOdd(vec2 xy,vec2 limits,float end) {
    float distance=sqrt(max(limits.y,dot(xy,xy)));
    return 1.-smoothstep(.75,.9998,distance/end);
}

float hydroSide(vec2 a,vec2 b,vec2 p) {
    vec2 ab=b-a,ap=p-a;
    return ab.x*ap.y-ab.y*ap.x;
}

vec3 hydroVertex(sampler2D heights,GridFrame grid,vec2 cell) {
    vec2 d=relativeXY(grid,cell);
    float h=elevation(heights,grid,cell);
    return vec3(d,h-grid.eye.z-dropAt(d));
}

// limits.x is the terrain density, limits.y is the squared eye clearance.
// The normal may be unnormalized. Its scale cancels from the area formula.
vec3 hydroFacet(sampler2D heights,GridFrame grid,vec2 limits,vec2 xy,out vec3 vertex) {
    float d2=max(limits.y,dot(xy,xy));
    float base=.25*grid.eye.w*limits.x;
    float level=ceil(.5*log2(max(1.,d2/(base*base))));
    float stepCell=.25*exp2(min(level,10.));
    vec2 cell=gridPoint(grid,xy);
    // A tile splits according to its closest point. Within one tile
    // diagonal of a transition the child may be fully collapsed.
    float span=16.*stepCell;
    vec2 lo=relativeXY(grid,floor(cell/span)*span);
    vec2 gap=max(vec2(0.),max(lo,-lo-span*grid.eye.w));
    float end=stepCell*grid.eye.w*limits.x;
    if(stepCell>.25 && max(limits.y,dot(gap,gap))<.25*end*end) stepCell*=.5;
    float stepM=stepCell*grid.eye.w;
    vec2 corner=floor(cell/(2.*stepCell))*(2.*stepCell);
    vec2 local=(cell-corner)/stepCell;
    vec2 origin=relativeXY(grid,corner);
    bool transpose=local.y>local.x;
    if(transpose) {
        local=local.yx;
        origin=origin.yx;
    }
    // The main diagonal remains fixed. Work only in the lower half.
    float range=stepM*limits.x;
    vec2 b=vec2(hydroOdd(origin+vec2(stepM,0.),limits,range),0.);
    vec2 e=vec2(hydroOdd(origin+stepM,limits,range));
    vec2 f=vec2(2.,hydroOdd(origin+vec2(2.*stepM,stepM),limits,range));
    vec2 u=b,v=f,w=e;
    if(hydroSide(b,e,local)>0.) {
        u=vec2(0.); v=b;
    } else if(hydroSide(e,f,local)>=0.) {
        u=e; w=vec2(2.);
    } else if(hydroSide(b,f,local)<0.) {
        v=vec2(2.,0.); w=f;
    }
    if(transpose) {
        u=u.yx;
        vec2 tmp=v.yx;
        v=w.yx;
        w=tmp;
    }
    vertex=hydroVertex(heights,grid,corner+stepCell*u);
    vec3 second=hydroVertex(heights,grid,corner+stepCell*v);
    vec3 third=hydroVertex(heights,grid,corner+stepCell*w);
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
