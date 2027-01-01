#ifndef FLY_PASTURE
#define FLY_PASTURE
#include "binder.glsl"
#include "botanics.glsl"

// Distance to the footprint of a surveyed strip, including its ends.
// Maintenance extends well beyond the paved shoulder on either side.
float stripSetback(vec2 p,vec4 axis,float width){
    vec2 d=axis.zw-axis.xy;
    float extent=length(d);
    vec2 along=d/extent;
    vec2 v=p-.5*(axis.xy+axis.zw);
    vec2 q=vec2(dot(v,vec2(along.y,-along.x)),dot(v,along));
    return length(max(abs(q)-vec2(width,.5*extent),vec2(0.)));
}

// Managed fraction and relative influence of the second strip.
vec2 tendedField(vec2 p){
    float a=stripSetback(p,runway12,halfWidth12);
    float b=stripSetback(p,runway03,halfWidth03);
    return vec2(1.-smoothstep(150.,240.,min(a,b)),smoothstep(-24.,24.,a-b));
}

// Symmetric 2-tap quadrature along the major axis of the projected
// pixel. Two square, mip-filtered kernels reproduce the long-axis
// variance and cap anisotropy at two. Survey samples are 2 m apart.
vec4 fieldSample(vec2 uv,mat2 J){
    mat2 w=J*transpose(J);
    vec2 d=vec2(w[0].x-w[1].y,2.*w[0].y);
    float gap=length(d);
    float major=.5*(w[0].x+w[1].y+gap);
    if(major<4.)return textureLod(airfield,uv,0.);
    float sub=max(4.,max(.25*major,major-gap));
    float level=.5*log2(.25*sub);
    if(major-sub<.01)return textureLod(airfield,uv,level);
    vec2 axis=d.x>0.?vec2(gap+d.x,d.y):vec2(d.y,gap-d.x);
    vec2 shift=normalize(axis)*sqrt((major-sub)/12.)/airSpan;
    return .5*(textureLod(airfield,uv-shift,level)+textureLod(airfield,uv+shift,level));
}

// The 2 m visible and infrared signals diverge from their 8 m
// neighbourhood at broken cover. Keep the signed visible difference
// for the exposed substrate, with a soft limit at 30% contrast.
vec2 fieldVariation(vec2 uv,vec2 cover,float width,float managed){
    if(managed<=0.||width>=6.)return vec2(0.);
    vec2 spread=(cover-textureLod(airfield,uv,2.).rg)*vec2(20.,6.);
    float contrast=.4*spread.x*inversesqrt(1.+1.778*spread.x*spread.x);
    return managed*(1.-smoothstep(2.,6.,width))*vec2(smoothstep(.04,1.,dot(spread,spread)),contrast);
}

// Symmetric 2x2 covariance, packed xx, yy, xy. The visible cut leaves
// occupy a vertical interval. At grazing incidence their projected
// depth contributes as much to the footprint as the lens does.
vec3 outer2(vec2 v){return vec3(v*v,v.x*v.y);}

struct GrassFootprint {
    vec2 root,light,toSun;
    vec3 pixel,shape;
    float area,managed,reach;
};

// Convolve each Gaussian with the pixel in metres. The determinant
// ratio preserves its integral as the ellipse turns or expands.
vec3 grassClumps(GrassFootprint field,float spacing){
    vec3 pixel=field.pixel/(spacing*spacing);
    float support=pixel.x+pixel.y;
    if(support>=.1112)return vec3(0.);
    vec3 c=pixel+field.shape;
    float det=c.x*c.y-c.z*c.z;
    vec3 k=vec3(c.y,c.x,-2.*c.z)*(-.72134752/det);
    vec2 cell=field.root/spacing;
    vec2 origin=floor(cell);
    vec2 f=fract(cell);
    vec3 sum=vec3(0.);
    for(int i=0;i<4;i++){
        vec2 corner=vec2(i&1,i>>1);
        vec2 seed=hash22(origin+corner+vec2(14.7,51.3));
        vec2 r=f-corner-.84*(seed-.5);
        // Cut patches have symmetric variations in stem density.
        // Undisturbed pasture retains scattered dark rosettes.
        float a=fract(17.*seed.x+29.*seed.y);
        float a2=a*a;
        vec2 amplitude=mix(vec2(a2*a2-.2,a2),vec2(a-.5),field.managed);
        // The nearest omitted root is at least .58 cells away.
        float edge=1.-smoothstep(.43,.58,max(abs(r.x),abs(r.y)));
        sum+=vec3(amplitude.x,r*amplitude.y)*(edge*exp2(dot(outer2(r),k)));
    }
    // Negative gradient of the filtered density. Its component along
    // the light gives the incidence change on the side of the tuft.
    vec2 grad=(c.yx*sum.yz-c.z*sum.zy)/det;
    float slope=dot(grad,field.light)*mix(.12,field.reach/spacing,field.managed);
    // Project the shifted Gaussian onto the lobe and its derivatives.
    // The overlap decays to zero as the two paths become independent.
    vec2 delta=field.toSun/spacing;
    float cover=exp2(.5*dot(outer2(delta),k))*(sum.x-dot(grad,delta));
    float weight=field.area*inversesqrt(det)*(1.-smoothstep(.0312,.1112,support));
    return vec3(sum.x,slope,cover)*weight;
}

// Leaf density, change in direct incidence and density on the
// displaced light path. Three overlapping patches of tilted shoots
// per triangular cell. The next root is at least sqrt(3)/2 cells
// away, where both the radial profile and its gradient vanish.
vec3 shoots(vec2 root,vec2 light,float variance,float spacing,float rise,float delta2){
    float resolved=variance/(spacing*spacing);
    if(resolved>=.23)return vec3(0.);
    vec2 p=root/spacing;
    vec2 q=vec2(p.x-.577350269*p.y,1.15470054*p.y);
    uvec2 cell=uvec2(ivec2(floor(q)));
    vec2 f=fract(q);
    float density=0.,slope=0.;
    const uint dx=747796405u,dy=0x9e3779b9u;
    for(int k=0;k<3;k++){
        uvec2 c=k==0?uvec2(1,0):k==1?uvec2(0,1):uvec2(f.x+f.y>=1.);
        uint h=(cell.x+c.x)*dx+(cell.y+c.y)*dy+2891336453u;
        h=((h>>((h>>28u)+4u))^h)*277803737u;
        h^=h>>22u;
        // Match slope variance at a vertex to its mean over the cell.
        vec2 tilt=vec2(uvec2(h,h>>8u)&255u)*(2.956/255.)-1.478;
        vec2 r=f-vec2(c);
        r=vec2(r.x+.5*r.y,.866025404*r.y);
        float z=float(h>>16u)*(1./65535.)-.5+dot(tilt,r);
        float a=max(0.,1.-(4./3.)*dot(r,r));
        density+=a*a*z;
        slope+=a*dot(a*tilt-(16./3.)*z*r,light);
    }
    float lightSlope=-slope*(rise/spacing);
    // Match the second spectral moments of the profile and its
    // gradient. The same density moment sets the correlation with
    // the column traversed by light reaching the litter.
    vec2 resolvedPair=vec2(density,lightSlope)*exp(-vec2(3.85,8.72)*resolved);
    resolvedPair*=.742*(1.-smoothstep(.055,.23,resolved));
    return vec3(resolvedPair,resolvedPair.x*exp(-3.85*delta2/(spacing*spacing)));
}

// A short blade section seen between its neighbours can still resolve
// when the full height distribution has a very long projected footprint.
// Project the tilted section into the tangent plane and integrate its
// visible area and two-sided scattering over the pixel ellipse.
vec4 bladeTips(vec2 root,vec2 slope,vec3 pixel,vec2 view,vec2 light,
               vec4 mean,float amount){
    // Two independently oriented tips per root. Their visible segments
    // are 1.6 mm wide and 9 mm tall in standard deviations.
    const float spacing=.022;
    vec2 cell=root/spacing;
    vec2 origin=floor(cell);
    vec2 f=fract(cell);
    vec4 sum=vec4(0.);
    float mass=0.;
    const float width=.0016/spacing;
    vec3 base=vec3(width*width,width*width,0.)+pixel/(spacing*spacing);
    for(int i=0;i<4;i++){
        vec2 corner=vec2(i&1,i>>1);
        vec2 seed=hash22(origin+corner+vec2(4.3,17.1));
        vec2 r=f-corner-.88*(seed-.5);
        vec2 angles=6.28318531*fract(mat2(17.,29.,29.,-17.)*seed);
        // The nearest omitted root is at least 0.56 cells away.
        float taper=1.-smoothstep(.41,.56,max(abs(r.x),abs(r.y)));
        for(int j=0;j<2;j++){
            vec2 normal=vec2(cos(angles[j]),sin(angles[j]));
            vec2 bend=.62*vec2(normal.y,-normal.x);
            vec2 axis=(slope-bend)*(.009/spacing);
            float area=width*width*(width*width+dot(axis,axis));
            vec3 c=base+outer2(axis);
            float det=c.x*c.y-c.z*c.z;
            vec2 offset=r-(.0040/spacing)*bend;
            float squared=dot(vec3(c.yx,-2.*c.z),outer2(offset))/det;
            float weight=taper*sqrt(area/det)*exp2(-.72134752*squared);
            // Signs agree in reflection and disagree in transmission.
            vec2 d=vec2(dot(view,normal),dot(light,normal));
            sum+=weight*vec4(abs(d),max(vec2(0.),vec2(1.,-1.)*(d.x*d.y)));
            mass+=weight;
        }
    }
    // Replace at most the visible fraction of the unresolved layer.
    return mean+(sum-mass*mean)*(amount/max(1.,mass));
}

// Bound deviations symmetrically so even a deep gap has positive leaf area.
float grassCover(float x){
    return x*inversesqrt(1.+2.*x*x);
}

// Optical response of a short porous layer above a lit soil boundary.
// Integrate the first direct scatter over simultaneous viewing and
// illumination paths. The view and sun see the same cut-blade lean.
vec3 pastureLight(vec2 p,mat2 J,vec2 mowing,float live,float grade,vec2 growth,
                  vec3 V,float v,float l,float visible,vec3 sky,vec3 beam,out float wax){
    vec3 L=sunlight.xyz;
    float managed=mowing.x;
    float variation=growth.x;
    // Graded fields retain a short cut. Drainage banks and steep
    // verges retain taller shoots and less cut litter on the soil.
    float rough=managed*smoothstep(.05,.17,grade);
    float cut=managed-rough;
    float height=mix(.19,.084,cut);
    vec2 shift=V.xy*(height/max(.018,v));
    // An RMS local slope of 0.10 limits the path at grazing angles.
    vec2 oblique=inversesqrt(vec2(.01)+.99*vec2(v*v,l*l));
    // Keep upright cut blades above the flattened litter. As the mowing
    // influence falls, both populations share the same layer again.
    vec2 side=sqrt(max(vec2(0.),1.-vec2(v*v,l*l)));
    float upright=.26+.36*live;
    // A view first crosses the top 55% of the canopy. Its visible
    // depth follows a truncated exponential. Use its conditional mean
    // and variance for the displaced root and the projected footprint.
    float tau=(.42+.52*live)*upright*(.63661977*side.x/max(.018,v));
    float layer=tau*(8.+tau);
    float depth=(60.+layer)/(120.+tau*(36.+layer));
    float mean=mix(.5,1.-.55*depth,managed);
    float spread=.05*(1.-.7*managed)+managed*.3025/(1.+.065*tau*tau);
    vec2 root=p+mean*shift;
    vec2 floorRoot=p+mix(.5,.225,managed)*shift;
    vec3 pixel=(outer2(J[0])+outer2(J[1]))/12.;
    float trace=pixel.x+pixel.y;
    vec3 footprint=pixel+(spread/12.)*outer2(shift);
    float span=footprint.x+footprint.y;
    float patchiness=0.,tufts=0.,lean=0.;
    vec3 clumps=vec3(0.);
    float dry=managed*(1.-smoothstep(.15,.55,live));
    vec2 along12=normalize(runway12.zw-runway12.xy);
    vec2 along03=normalize(runway03.zw-runway03.xy);
    bool secondary=mowing.y>.5;
    vec2 along=secondary?along03:along12;
    if(span<80.){
        float resolved=1.-smoothstep(3.,80.,span);
        patchiness=(vnoise(rot37*root*.097+vec2(8.7,9.3))-.5)*resolved;
        if(cut>0.){
            vec2 axis=vec2(along.y,-along.x);
            vec2 q=(root-(secondary?runway03.xy:runway12.xy))*mat2(axis,along);
            float warp=vnoise(q*vec2(.055,.014))-.5;
            const float rate=3.14159265/2.85;
            float across=dot(outer2(axis)*vec3(1.,1.,2.),footprint);
            // Alternating mower passes bend stems, changing projected
            // leaf area. Filter their fundamental before evaluating it.
            float alignment=1.-2.*mowing.y;
            lean=.018*resolved*cut*alignment*alignment*sin(rate*(q.x+1.6*warp))
                *exp(-.5*rate*rate*across);
        }
        float reach=height*oblique.y;
        vec2 shiftToSun=floorRoot-root+L.xy*((mean-.225)*reach);
        // A 1 m lag in the survey retains twice the correlation
        // along the strip as across it. Rotate the covariance smoothly
        // where the two strips meet, keeping the roots in world space.
        vec2 axis=normalize(mix(along12,-along03,mowing.y));
        vec2 width=mix(vec2(.157),vec2(.118,.202),managed);
        vec2 variance=width*width;
        vec3 shape=vec3(variance.xx,0.)+outer2(axis)*(variance.y-variance.x);
        GrassFootprint field=GrassFootprint(root,L.xy,shiftToSun,footprint,shape,
                                            width.x*width.y,managed,reach);
        float broad=.53+.15*dry+.25*variation;
        float fine=mix(.20,.66,managed)+.08*dry+.15*variation;
        if(managed>0.)clumps=managed*broad*grassClumps(field,2.85);
        if(managed<1.)clumps+=.165*(1.-managed)*grassClumps(field,1.45);
        field.shape*=1.32;
        field.area*=1.32;
        clumps+=fine*grassClumps(field,.578);
        if(span<.17){
            float litter=vnoise(rot67*floorRoot*1.24)-.5;
            tufts+=.285*litter*(1.-smoothstep(.01,.17,span));
            // Shoot clusters, nodes on runners, then individual tufts.
            // Each height perturbation displaces the finer roots along
            // the viewing ray. Include the accumulated slope variance
            // in the next footprint, with less vertical spread per tier.
            float blur=span-trace;
            vec2 toward=L.xy*oblique.y;
            float delta2=dot(shiftToSun,shiftToSun);
            vec3 cluster=shoots(rotN41*root,rotN41*toward,trace+.19*blur,.31,.047,delta2);
            vec2 path=V.xy*(mean*oblique.x);
            float slope2=dot(path,path);
            vec2 next=root+path*(.047*cluster.x);
            float middle=(1.+.0093*slope2)*trace+.06*blur;
            vec3 young=shoots(rot67*next,rot67*toward,middle,.092,.022,delta2);
            next+=path*(.022*young.x);
            float small=(1.+.0324*slope2)*trace+.01*blur;
            cluster+=young+shoots(rot37*next,rot37*toward,small,.031,.010,delta2);
            // Standing shoots displace some of the fallen straw.
            tufts-=.065*cluster.x;
            clumps.xz+=.169*cluster.xz;
            clumps.y+=.76*cluster.y;
        }
    }
    float area=.42+.52*live+.29*patchiness;
    float contrast=1.+.7*variation+.10*dry;
    area*=1.-.44*variation-.06*dry;
    float stalk=managed*upright;
    float mixed=(upright-stalk)/(1.-stalk);
    // The solar ray reaching the litter and the ray observing
    // the tops traverse correlated, spatially displaced columns.
    float standing=area*stalk;
    float tuft=grassCover(contrast*3.2*clumps.x);
    float topArea=standing*(1.+tuft);
    float shadeArea=standing*(1.+grassCover(contrast*3.2*clumps.z));
    float matArea=(area-standing)*(1.+managed*grassCover(contrast*(2.5*tufts+.68*clumps.x)));
    // The azimuthal integral for upright blades is 3 sin(view) sin(sun)
    // / 4. Divide by the projected blade area 2 sin(view) / pi.
    float c=clamp(dot(V,L),-1.,1.);
    float product=side.x*side.y;
    float horizontal=clamp((c-v*l)/max(1.e-5,product),-1.,1.);
    vec2 azimuth=botanicalPhase(horizontal);
    vec2 bladePhase=azimuth;
    float incidence=1.17809725*side.y;
    vec2 uprightArea=.63661977*side;

    if(cut>0.&&trace<.000112&&v>.10){
        float amount=cut*smoothstep(.10,.24,v)*(1.-smoothstep(.000003,.000112,trace));
        vec4 meanTip=vec4(uprightArea,.75*product*azimuth);
        vec4 tip=bladeTips(p+.775*shift,V.xy/v,pixel,V.xy,L.xy,meanTip,amount);
        uprightArea=tip.xy;
        bladePhase=tip.zw/max(1.e-5,tip.x);
        incidence=1.;
    }
    vec2 alongLean=vec2(dot(V.xy,along),dot(L.xy,along))*lean;
    vec2 upper=oblique*max(vec2(0.),uprightArea+alongLean);
    vec2 projection=mix(vec2(.5),.63661977*side,mixed);
    vec2 lower=projection*oblique;
    vec2 top=exp(-topArea*upper);
    vec2 mat=exp(-matArea*lower);
    float shade=exp(-shadeArea*upper.y);
    vec2 through=vec2(top.x,shade)*mat;
    float upperHit=upper.x/max(1.e-5,upper.x+upper.y)*(1.-top.x*top.y);
    float lowerMask=(1.-mat.x*mat.y)*top.x*shade;
    float lowerHit=lower.x/(lower.x+lower.y)*lowerMask;
    vec2 blades=bladePhase*(incidence*upperHit);
    vec2 litter=mix(.5*botanicalPhase(c),.75*product*azimuth,mixed)*(lowerHit/projection.x);
    // The flattest cut blades lie in gaps between tufts. Model gaps in
    // both height bands of the mat for a coherent wax reflection. The
    // same filtered tuft controls exposed area and facet roughness.
    vec2 window=exp(-.067*(oblique*oblique-1.));
    float gaps=window.x*window.y;
    float facing=.16*cut*(1.-tuft)*gaps*gaps;
    float slope=.099+.034*tuft;
    wax=pi*facing*lowerMask*binderGGX(l,v,2.*(1.+c),slope*slope);
    // The underlying tissue receives and returns only light transmitted
    // by the dielectric interface. Use Schlick on entry and exit.
    float body=.96*.96*(1.-fifthPower(1.-v))*(1.-fifthPower(1.-l));
    litter*=1.-facing*(1.-body);
    // Standing cut shoots transmit less blue than the dry lower mat.
    vec3 passing=mix(vec3(.360,.301,.181),vec3(.364,.224,.081),managed);
    vec3 transmitted=(passing*litter.y+vec3(.38,.224,.022)*blades.y)
                    *(1.-.22*live-.18*rough);
    vec3 reflected=vec3(1.45,2.54,2.56)*blades.x
                  +(1.+vec3(.53,1.58,1.40)*managed)*litter.x;
    // A taller patch presents its bright flank to the sun. Bound
    // steep slopes symmetrically and leave diffuse sky unmodified.
    float flank=1.+clumps.y*inversesqrt(1.+clumps.y*clumps.y);
    vec3 first=vec3(1.91,1.95,1.44)*(visible*flank*(reflected+transmitted));
    // Diffuse sky integrates a shorter path than the low solar beam.
    // The earth beneath the litter is visible through both strata.
    float upperSky=exp(-.83*topArea);
    vec3 bottom=mix(vec3(1.65,1.63,1.32),vec3(1.86,1.71,1.47),managed);
    // The older, exposed thatch absorbs more of the blue skylight.
    bottom-=vec3(.04,.12,.29)*(managed*(1.-smoothstep(.33,.68,live)));
    vec3 fill=sky*(vec3(1.67,1.63,1.40)*(1.-top.x)
                  +bottom*(top.x*upperSky*(1.-mat.x)));
    // See the pale substrate through a gap in the darker, compressed
    // straw. The gap must also admit light from the source. Integrate
    // the same overlap over the sky hemisphere for the diffuse term.
    vec2 hidden=managed*(1.-vec2(.852,window.y)*window.x);
    vec3 floorLight=vec3(.89,.81,.67)*(1.+growth.y);
    vec3 floorShadow=floorLight-vec3(.44,.36,.28);
    vec3 under=through.x*((floorLight-hidden.x*floorShadow)*sky*exp(-.83*(topArea+matArea))
              +(floorLight-hidden.y*floorShadow)*through.y*beam);
    // Interreflection from exposed straw under cut stems. Sum diffuse
    // returns with a mean escape probability for the cut litter layer.
    vec3 recollision=cut*vec3(.094,.108,.038);
    // Denser growth is darker and relatively greener than dry gaps.
    vec3 tint=vec3(1.)+cut*(vec3(-.054,-.002,-.04)+vec3(.088,.012,.062)*live)
             +vec3(.21,.12,-.07)*patchiness+vec3(-.25,.04,-.29)*clumps.x;
    tint/=1.-recollision;
    float surface=(.66*tufts-.77*clumps.x)*(1.-.065*cut);
    return (first+fill+under)*tint*max(.28,1.+surface);
}

// Compacted earth and drying grass either side of the graded pavement.
// Keep sealed crossings open. Bare soil replaces both grass and binder.
vec3 gradedShoulder(Pavement strip,vec2 p,float width,vec3 base,float paved,
                    inout float grass,inout float apron){
    vec2 q=strip.local;
    float edge=abs(q.x)-strip.halfWidth;
    float end=min(q.y,strip.extent-q.y);
    if(edge<-.4||edge>4.5||end< -18.)return base;
    float warp=(vnoise(vec2(q.y*.065,sign(q.x)*4.3))-.5)*1.25
              +(vnoise(vec2(q.y*.32,q.x*.55))-.5)*.45*bandAtten(.45*width);
    float d=edge+.5*warp;
    float w=smoothstep(-18.,10.,end)*smoothstep(-.4,-.01,edge)*(1.-paved)*(1.-smoothstep(.4,2.,width));
    float grit=(vnoise(rot67*p*5.4+vec2(9.1,23.7))-.5)*bandAtten(5.4*width);
    float clod=(vnoise(rotN41*p*1.4+vec2(2.3,41.1))-.5)*bandAtten(1.4*width);
    vec3 compacted=vec3(.170,.177,.161)*(1.+clod*.48+grit*.58);
    vec3 thatch=vec3(.274,.289,.207)*(1.+clod*.36+grit*.52);
    float soil=w*(1.-smoothstep(.15,1.40,d));
    apron*=1.-soil;
    grass*=1.-soil;
    base=mix(base,thatch,w*.66*(1.-smoothstep(2.4,4.,d)));
    return mix(base,compacted,soil);
}
#endif
