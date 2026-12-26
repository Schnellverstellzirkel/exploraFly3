// Four normalized circular segment areas. Fitting the smooth factor
// left after taking out (1-x)^(3/2) avoids acos near a grazing edge.
vec4 discCaps(vec4 x){
    vec4 y=1.-x;
    vec4 p=1.570796327+x*(.35615403+x*(-.05418048+x*(.01678649-.00400683*x)));
    return y*sqrt(y)*p;
}

// Integral of one disc over a rectangular footprint in seam coordinates.
// q is the signed displacement from the centre. Both widths are full
// pixel footprints. The two chart axes need not have the same scale.
float discCoverage(vec2 q,float r,vec2 widths){
    vec2 w=max(widths,vec2(.04*r));
    vec2 edge=abs(q)-.5*w;
    vec2 nearest=max(edge,vec2(0.));
    if(dot(nearest,nearest)>=r*r)return 0.;
    float gain=r*r/(w.x*w.y);
    if(all(lessThanEqual(edge,vec2(-r))))return 3.141592654*gain;
    vec2 farSide=abs(q)+.5*w;
    if(dot(farSide,farSide)<=r*r)return 1.;
    vec4 h=clamp((abs(q).xyxy+vec4(-.5,-.5,.5,.5)*w.xyxy)/r,-1.,1.);
    vec4 cap=discCaps(abs(h));
    vec4 x=h.xxzz,y=h.ywyw,xy=x*y;
    vec4 area=.7853981634-.5*(cap.xxzz+cap.ywyw);
    vec4 integral=mix(xy,sign(xy)*area,greaterThan(x*x+y*y,vec4(1.)));
    return clamp(dot(integral,vec4(1.,-1.,-1.,1.))*gain,0.,1.);
}
