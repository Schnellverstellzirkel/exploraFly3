// Deposits are stationary in the airframe. Distances and footprints in m.
// Integrate a ring around a flush head against a Gaussian approximation to
// the pixel (variance width^2 / 12). As the pitch disappears, integrate the
// same kernel along the row. This preserves dirt between subpixel heads.
float grimeRing(vec2 q,float radius,float pitch,vec2 widths){
    float r=1.2*radius;
    vec2 inv=inversesqrt(r*r+widths*widths*(1./6.));
    vec2 ratio=r*inv;
    vec2 k=q*inv;
    k*=k;
    vec2 moment=ratio*ratio*(k-.5);
    float head=(1.+moment.x+moment.y)*ratio.y*exp2(-1.442695*k.y);
    float row=(1.+moment.x)*(2.126945*radius/pitch);
    float fade=smoothstep(.22,.70,widths.y/pitch);
    return 2.718282*ratio.x*exp2(-1.442695*k.x)*mix(head,row,fade);
}

// Integral of a tent distribution across a seam, clipped to its shoulders.
float grimeJoint(float d,float halfWidth,float wd){
    vec2 t=clamp((abs(d)+vec2(-.5,.5)*wd)/halfWidth,-1.,1.);
    vec2 f=t*(1.-.5*abs(t));
    return (f.y-f.x)*(halfWidth/wd);
}

// Gaussian effective footprint in radians of the local deposit pattern.
float grimeWave(vec3 p,vec3 pixel,vec3 k){
    float w=dot(pixel,abs(k));
    return sin(dot(p,k))*exp2(-.060112*w*w);
}

// A second fraction is carried in the boundary layer along the hull.
// First-passage density on an absorbing surface with transverse spread.
// K = stand-off^2 / (4 diffusivity / speed) = 4 m. Start at the aft
// fairing edge, then relax from the bottom rim to the exhaust axis.
float grimeWall(float s,float h,float footprint){
    float loss=exp2(-.48*s);
    float d=h+.227+.14*loss;
    float v=.0025+.0015*s+(footprint*footprint)*(1./12.);
    float inv=1./s;
    return 2.8*loss*loss*inv*inversesqrt(s*v)*exp2(-5.77078*inv-.721348*d*d/v);
}

// Widen the exhaust plume in both transverse directions. Evaluate at
// each curved surface, including the fairing and the upper wing fillet.
// The projected nozzle and pipe centre follow exterior.cpp's Python lip.
float grimeJet(vec3 p,vec3 pixel){
    float s=max(0.,-p.y-1.047);
    float sigma=.152+.094*s;
    float v=sigma*sigma+dot(pixel.xz,pixel.xz)*(1./24.);
    vec2 q=vec2(abs(p.x)-.824,p.z+.125+.045*s);
    float profile=(.152*.152/v)*exp2(-.721348*dot(q,q)/v-.48*s);
    // The first 40 mm have exp(-K/s) below 4e-44. Skip the singularity.
    if(material==BODY&&p.y< -1.768)
        profile+=grimeWall(-p.y-1.728,details.x,pixel.z+.08*pixel.y);
    // Fine striations bend with the broad wake. Bound the phase change
    // from both the plume inclination and the 7 mm lateral displacement.
    vec3 r=vec3(q.x,sign(p.x)*s,q.y);
    const vec3 k=vec3(11.9,1.29,67.1);
    vec3 width=pixel;
    width.z+=.045*width.y;
    float streak=grimeWave(r,width,k);
    r.z+=.007*streak;
    width.z+=.007*dot(width,k);
    float grain=grimeWave(r,width,vec3(63.5,4.87,-183.9));
    // Short-range deposit at the fairing's direct contact line.
    float liner=material==HOOD?details.y:0.;
    liner*=liner;
    liner*=liner;
    liner*=liner;
    return smoothstep(.10,.343,s)*(profile+.72*liner)*(1.+.29*streak+.16*grain);
}

// A trace of lubricant entrained into the local boundary layer. A moving
// source spreads in cross-flow and loses fluid to the paint as it travels.
float grimeRun(vec2 path,vec2 pixel,float sigma,float loss){
    float s=max(0.,path.x);
    float v=sigma*sigma+.000062*s+pixel.y*pixel.y*(1./12.);
    float start=clamp(.5+path.x/max(2.*sigma,pixel.x),0.,1.);
    return start*sigma*inversesqrt(v)*exp2(-.721348*path.y*path.y/v-loss*s);
}

void airWear(inout vec3 base,inout float rough,vec3 p,vec3 localN,vec3 pixel,Joint j,
             vec2 q,float radius,vec2 widths){
    // Dry dirt lodges in recesses. Density varies over the full skin so
    // adjacent hatches and seams share a continuous, filtered pattern.
    float deposit=0.;
    // q.x is absolute distance to the joint minus the head offset.
    // The full seam and both shoulders lie inside this support.
    if(q.x<4.*radius+widths.x){
        float coarse=grimeWave(p,pixel,vec3(19.2,9.1,-15.7));
        float fine=grimeWave(p,pixel,vec3(-87.6,72.7,99.2));
        // Millimetre-scale capillary dirt granulation along fastener rings and seams.
        float speck=grimeWave(p,pixel,vec3(341.3,-289.7,417.1));
        float dirt=1.+.38*coarse+.29*fine+.21*speck;
        float ring=grimeRing(q,radius,j.pitch,widths);
        float joint=grimeJoint(j.d,.013+.5*j.width,widths.x);
        deposit=dirt*(.11*joint+.12*ring);
        base*=1.-vec3(.90,1.,1.075)*deposit;
        rough+=.65*deposit;
    }

    if(p.y< -1.147&&(material==BODY||material==HOOD||
                      (material==WING&&localN.z>0.&&abs(p.x)<1.9))){
        // Two passes through equivalent fresh soot. MAC 7.5 m^2/g at
        // 550 nm, inverse wavelength absorption at 610, 550 and 460 nm.
        float sootMottle=grimeWave(p,pixel,vec3(213.4,29.7,-461.8));
        float sootSpeck=grimeWave(p,pixel,vec3(-527.1,91.3,683.2));
        float mass=.064*grimeJet(p,pixel)*(1.+1.4*deposit)*(1.+.09*sootMottle+.06*sootSpeck);
        vec3 t=exp2((-2.*7.5*1.442695*mass)*vec3(.90164,1.,1.19565));
        base=mix(vec3(.016,.014,.013),base,t);
        rough=mix(.69,rough,t.g);
    }

    // Service residue below the starboard engine access hatch and at
    // both outboard filler rings. Follow the same charts as the skin.
    float oil;
    if(material==BODY&&p.x>0.&&p.y>-.1&&p.y<2.1&&abs(details.x)<.3){
        float s=2.022-p.y;
        float h=details.x+.045;
        vec2 footprint=vec2(pixel.y,.76*pixel.z+.08*pixel.y);
        float drift=.022*max(0.,s)+.012*(1.-exp2(-27.*max(0.,s)));
        oil=.72*grimeRun(vec2(s,h+drift),footprint,.0042,4.4)
            +.38*grimeRun(vec2(-h,s),footprint.yx,.003,17.);
    }else if(material==WING&&localN.z>0.&&abs(abs(p.x)-4.424)<.25&&p.y<.56){
        float s=.495-p.y;
        float x=abs(p.x)-4.424-.012*s;
        oil=.34*grimeRun(vec2(s,x),pixel.yx,.010,6.);
    }else return;
    // Viscous micro-filament breakup and matte dust adhesion along oil borders.
    float bead=grimeWave(p,pixel,vec3(247.3,41.8,-319.6));
    float oilFilm=clamp(oil*(1.+.14*bead),0.,1.);
    float dustRim=oilFilm*(1.-oilFilm);
    base*=1.-vec3(.205,.276,.346)*oilFilm-vec3(.11,.12,.10)*dustRim;
    rough=mix(rough,.215,oilFilm)+.14*dustRim;
}
