// Turned, darkened steel. The chalked lip at a screwdriver contact is
// independent of the thickness of the two machined faces and slot floor.
void fastener(vec2 p,vec2 px,inout vec3 base,inout float rough,
              inout float metal,inout vec3 n,inout float ao) {
    float tag=floor(details.w),seed=fract(details.w);
    vec3 localN=transpose(bodyAxes())*n;
    vec3 patina=vec3(1.);
    rough=.445+.091*seed;
    applyPaint(patina,rough,n,77.*localPos,localN);
    float r=length(p);
    float edge=max(1.-smoothstep(.0,.091+px.x,abs(abs(p.x)-.037/.247)),
                   smoothstep(.808,.987,r));
    float abrasion=clamp(.19+(patina.r-1.)*4.8+.31*seed,0.,1.);
    float bare=clamp(.075+.78*abrasion*(.24+.88*edge),0.,1.);
    if(tag>0.) {
        bare*=.18;
        rough=max(rough,.653);
        ao*=tag>1.?.32:.54;
    }
    base=mix(vec3(.029,.032,.034),vec3(.474,.464,.407),bare)*patina;
    metal=mix(.25,.912,bare);
    rough=mix(rough,.274,bare);
}

// The sightline travels through a smooth crystal over a textured dial
// card. Store the glass marks on its outer face, the pigments deeper
// in the case. Each is sampled in its own chart through head motion.
void crystal(int id,vec2 surface,vec2 card,vec2 dx,vec2 dy,vec3 t,vec3 b,
             inout vec3 base,inout float rough,inout vec3 n) {
    vec2 seed=vec2(.618,.733)*float(id);
    vec4 print=textureGrad(finishMap,.511*card+seed,.511*dx,.511*dy)*255.-vec4(128.,128.,128.,53.);
    vec4 film=textureGrad(finishMap,.941*surface-seed,.941*dx,.941*dy)*255.-vec4(128.,128.,128.,53.);
    float pigment=1.+clamp(dot(print,vec4(.0025,.0019,.019,.005)),-.36,.41);
    float dust=smoothstep(40.,64.,abs(film.x)+.36*abs(film.y));
    float speck=clamp(.21*dust+.005*film.z+.0011*film.w,0.,.26);
    float edge=smoothstep(.842,.994,dot(surface,surface));
    base*=pigment;
    base=mix(base,vec3(.269,.253,.207),speck*(.31+.64*edge));
    rough=clamp(rough+.0009*film.w+.19*speck,.105,.32);
    n=normalize(n+(film.x*t+film.y*b)*(.00015+.00057*speck));
}

// Attenuate each harmonic by the projected pixel variance. A filtered
// groove still scatters light, so return its lost slope variance to GGX.
void fluting(float turns,float relief,float strength,vec2 dx,vec2 dy,vec3 rx,vec3 ry,
             inout vec3 base,inout float rough,inout vec3 n) {
    vec2 cycles=turns*vec2(dx.x,dy.x);
    float a=exp2(-2.3731*dot(cycles,cycles));
    float b=a*a*a*a;
    float phase=circle*turns*details.x;
    float c=cos(phase);
    vec3 u=cross(ry,n),v=cross(n,rx);
    vec3 axis=dx.x*u+dy.x*v;
    axis*=sign(dot(u,rx))*inversesqrt(max(1.e-32,dot(axis,axis)));
    float slope=strength*relief;
    n=normalize(n+axis*(slope*sin(phase)*(a+.84*b*c)));
    base*=1.-strength*.14*(1.+a*c);
    float q=rough*rough;
    float residual=.5*slope*slope*(1.-a*a+.1764*(1.-b*b));
    rough=sqrt(sqrt(min(1.,q*q+residual)));
}
