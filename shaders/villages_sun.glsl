// Projecting a gable parallel to the sun sweeps the eave and ridge over
// the horizontal rectangle at receiver height. The convex hull has at most
// seven supporting lines. Compute signed distances to the exposed supports.
// Each projected roof normal also bounds the corresponding overhang panel.
float houseGap(vec3 p,vec4 m,vec2 slope){
    float peak=m.z+m.w-p.z;
    float scale=clamp(peak/m.w,0.,1.);
    float a=m.x-.29;
    float b=min(m.y-.29,m.y*scale);
    float wall=max(0.,m.z+.29*m.w/m.y-p.z);
    vec2 shift=peak*slope;
    vec2 ridge=p.xy-shift;
    vec2 centre=.5*shift;
    float d=abs(p.x-centre.x)-a-abs(centre.x);
    float front=max(b+abs(slope.y)*wall,abs(shift.y));
    float side=slope.y>0.?p.y:-p.y;
    d=max(d,max(side-front,-side-b));
    float ortho=abs(slope.y*p.x-slope.x*p.y)-a*abs(slope.y)-b*abs(slope.x);
    float s2=dot(slope,slope);
    if(s2>1.e-10)d=max(d,ortho*inversesqrt(s2));
    float roof=1e5;
    for(int j=0;j<2;++j){
        float sy=j==0?m.y:-m.y;
        vec2 axis=vec2(0.,sy)-slope*m.w;
        vec2 n=vec2(axis.y,-axis.x)*inversesqrt(max(1.e-9,dot(axis,axis)));
        float q=dot(ridge,n);
        if(abs(slope.x)>1.e-7){
            float along=slope.x*sy>0.?q:-q;
            d=max(d,along-a*abs(n.x));
        }
        // A ray starting above the eave sees only the remaining upper panel.
        vec2 halfAxis=.5*axis*scale;
        vec2 cap=abs(ridge-halfAxis)-abs(halfAxis);
        float end=max(cap.x-m.x,cap.y);
        roof=min(roof,max(abs(q)-m.x*abs(n.x),end));
    }
    return max(min(d,roof),-peak);
}

// Project a rectangular slab. The section between its top and underside
// sweeps a segment in the receiver plane.
float deckGap(vec3 p,vec4 m,vec2 slope){
    float from=max(-.5*m.z-p.z,0.);
    float to=.5*m.z-p.z;
    vec2 shift=.5*(to-from)*slope;
    vec2 q=p.xy-.5*(from+to)*slope;
    vec2 cap=abs(q)-m.xy-abs(shift);
    vec2 n=vec2(slope.y,-slope.x);
    float side=abs(dot(n,q))-dot(abs(n),m.xy);
    float edge=dot(n,n)<1.e-10?-1e5:side*inversesqrt(dot(n,n));
    return max(max(cap.x,cap.y),max(-to,edge));
}
