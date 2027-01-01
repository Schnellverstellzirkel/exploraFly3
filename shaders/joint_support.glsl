// Sparse 10 m support for both the strip generator and depth resolve.
// Each block shares its final row/column with the next one.
uvec2 jointRows(uvec2 p) {
    if(any(greaterThanEqual(p,uvec2(16384))))return uvec2(0);
    uint tile=jointPages[p.y>>12u][p.x>>12u];
    if(tile==0u)return uvec2(0);
    p&=4095u;
    uint page=gradeWords[tile+(p.y>>4u)*256u+(p.x>>4u)];
    if(page==0u)return uvec2(0);
    p&=15u;
    uint col=p.x/3u;
    uint k=page+p.y*6u+col;
    return uvec2(gradeWords[k],gradeWords[k+6u])>>((p.x-3u*col)*8u);
}

// The four corner weights cover the entire 10 m survey cell.
float jointWeight(vec2 cell) {
    uvec2 row=jointRows(uvec2(ivec2(floor(cell))));
    vec2 f=fract(cell);
    vec2 t=mix(vec2(row&255u),vec2((row>>8u)&255u),f.x);
    return mix(t.x,t.y,f.y)*(1./255.);
}

// At an attached point, evaluate the actual two triangles across each
// 2.5 m patch. The linear part survives subdivision. In the mixed term
// x*y becomes min(x,y) on a unit square split along its rising diagonal.
float jointFacetWeight(uvec2 origin,vec2 f) {
    uvec2 rows=jointRows(origin);
    vec2 left=vec2(rows&255u),right=vec2((rows>>8u)&255u);
    vec2 v=mix(left,right,f.x);
    vec2 uv=fract(f*4.);
    float twist=(right.y-right.x)-(left.y-left.x);
    float corner=min(uv.x,uv.y)-uv.x*uv.y;
    return (mix(v.x,v.y,f.y)+(1./16.)*twist*corner)*(1./255.);
}
