// Sparse 10 m support for both the strip generator and depth resolve.
// Each block shares its final row/column with the next one.
float jointWeight(vec2 cell) {
    uvec2 p=uvec2(ivec2(floor(cell)));
    if(any(greaterThanEqual(p,uvec2(16384))))return 0.;
    uint tile=jointPages[p.y>>12u][p.x>>12u];
    if(tile==0u)return 0.;
    p&=4095u;
    uint page=gradeWords[tile+(p.y>>4u)*256u+(p.x>>4u)];
    if(page==0u)return 0.;
    p&=15u;
    uint col=p.x/3u;
    uint k=page+p.y*6u+col;
    uvec2 row=uvec2(gradeWords[k],gradeWords[k+6u])>>((p.x-3u*col)*8u);
    vec2 f=fract(cell);
    vec2 t=mix(vec2(row&255u),vec2((row>>8u)&255u),f.x);
    return mix(t.x,t.y,f.y)*(1./255.);
}
