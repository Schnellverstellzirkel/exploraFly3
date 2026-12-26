// Signed distance to the more restrictive of two parallel supporting lines.
// A projected gable is the hull of two rectangles plus the ridge. Its edges
// come from the XY axes, the vertical walls and the two roof slopes.
float axisGap(vec2 n,vec2 p,vec4 m,vec2 slope){
    float len2=dot(n,n);
    if(len2<1e-10)return -1e5;
    float run=abs(n.x)*m.x;
    float halfSpan=run+abs(n.y)*m.y;
    float projected=dot(n,p);
    float shift=dot(n,slope);
    float top=run+abs(shift)*m.w;
    float bound=max(halfSpan+abs(shift)*m.z,top);
    float value=shift>0.?max(projected-bound,-projected-halfSpan)
                       :max(projected-halfSpan,-projected-bound);
    return value*inversesqrt(len2);
}
float gableGap(vec3 p,vec4 size,vec2 slope){
    float peak=size.z+size.w-p.z;
    vec4 m=vec4(size.x,size.y*clamp(peak/size.w,0.,1.),max(0.,size.z-p.z),max(0.,peak));
    mat2 r=mat2(0.,1.,-1.,0.);
    vec2 offset=(m.w-m.z)*slope;
    float d=max(axisGap(vec2(1,0),p.xy,m,slope),axisGap(vec2(0,1),p.xy,m,slope));
    d=max(d,axisGap(r*slope,p.xy,m,slope));
    d=max(d,axisGap(r*(offset+vec2(0,m.y)),p.xy,m,slope));
    d=max(d,axisGap(r*(offset-vec2(0,m.y)),p.xy,m,slope));
    return max(d,-peak);
}

float houseGap(vec3 p,vec4 m,vec2 slope){
    // Project the inset wall volume and the two roof planes separately.
    // Rays above eave level see a clipped portion of each plane.
    vec4 wall=m;
    wall.xy-=.29;
    float dy=.29*m.w/m.y;
    wall.z+=dy;
    wall.w-=dy;
    float blocker=gableGap(p,wall,slope);
    float rise=m.z+m.w-p.z;
    vec2 ridge=p.xy-slope*rise;
    float coverage=clamp(rise/m.w,0.,1.);
    for(int j=0;j<2;++j){
        vec2 axis=vec2(0.,j==0?m.y:-m.y)-slope*m.w;
        float side=abs(ridge.x*axis.y-ridge.y*axis.x)-m.x*abs(axis.y);
        vec2 q=.5*axis*coverage;
        vec2 cap=abs(ridge-q)-abs(q);
        float end=max(cap.x-m.x,cap.y);
        float gap=max(side*inversesqrt(max(1.e-7,dot(axis,axis))),end);
        blocker=min(blocker,max(gap,-rise));
    }
    return blocker;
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
