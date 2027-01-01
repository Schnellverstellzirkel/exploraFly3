#ifndef FLY_PASTURE
#define FLY_PASTURE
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

float tendedField(vec2 p){
    float d=min(stripSetback(p,runway12,halfWidth12),stripSetback(p,runway03,halfWidth03));
    return 1.-smoothstep(150.,240.,d);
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

// Symmetric 2x2 covariance, packed xx, yy, xy. The visible cut leaves
// occupy a vertical interval. At grazing incidence their projected
// depth contributes as much to the footprint as the lens does.
vec3 outer2(vec2 v){return vec3(v*v,v.x*v.y);}

// Sparse, randomly rooted clumps. Convolve each Gaussian with the
// footprint in ground space. The determinant ratio preserves integrated
// contrast as the ellipse rotates or expands under the moving eye.
float grassClumps(vec2 p,vec3 footprint,float spacing,vec2 light){
    const float variance=.0144;
    vec3 c=footprint/(spacing*spacing)+vec3(variance,variance,0.);
    float support=c.x+c.y;
    if(support>=.14)return 0.;
    float det=c.x*c.y-c.z*c.z;
    vec3 k=vec3(c.y,c.x,-2.*c.z)*(-.72134752/det);
    // A directional derivative of that same lobe puts the bright
    // stems on the sunward face, their shadow on the opposite face.
    vec2 dipole=(c.yx*light-c.z*light.yx)*(.12/det);
    vec2 cell=p/spacing;
    vec2 origin=floor(cell);
    vec2 f=fract(cell);
    float sum=0.;
    for(int i=0;i<4;i++){
        vec2 corner=vec2(i&1,i>>1);
        vec2 seed=hash22(origin+corner+vec2(14.7,51.3));
        vec2 r=f-corner-.84*(seed-.5);
        // Rare dark rosettes amongst the pale stubble. The amplitude
        // has zero mean for a uniform seed.
        float a=fract(17.*seed.x+29.*seed.y);
        float a2=a*a;
        sum+=(.2-a2*a2+a2*dot(r,dipole))*exp2(dot(outer2(r),k));
    }
    return sum*(variance*inversesqrt(det))*(1.-smoothstep(.06,.14,support));
}

// Optical response of a short porous layer above a lit soil boundary.
// Integrate the first direct scatter over simultaneous viewing and
// illumination paths. The view and sun see the same cut-blade lean.
vec3 pastureLight(Pavement strip,vec2 p,mat2 J,float managed,float live,float grade,
                  vec3 V,float v,float l,float visible,vec3 sky,vec3 beam){
    vec3 L=sunlight.xyz;
    // Graded fields retain a short cut. Drainage banks and steep
    // verges retain taller shoots and less cut litter on the soil.
    float rough=managed*smoothstep(.05,.17,grade);
    float cut=managed-rough;
    float height=mix(.19,.084,cut);
    vec2 shift=V.xy*(height/max(.018,v));
    vec2 root=p+.5*shift;
    // Residual spread around the mean cut height is 6.5% RMS.
    vec3 footprint=(outer2(J[0])+outer2(J[1])+.05*outer2(shift))/12.;
    float span=footprint.x+footprint.y;
    float patchiness=0.,tufts=0.,lean=0.;
    if(span<80.){
        float resolved=1.-smoothstep(3.,80.,span);
        patchiness=(vnoise(rot37*root*.097+vec2(8.7,9.3))-.5)*resolved;
        if(cut>0.){
            vec2 q=strip.local+.5*shift*strip.axes;
            float warp=vnoise(q*vec2(.055,.014))-.5;
            const float rate=3.14159265/2.85;
            vec2 axis=strip.axes[0];
            float across=dot(outer2(axis)*vec3(1.,1.,2.),footprint);
            // Alternating mower passes bend stems, changing projected
            // leaf area. Filter their fundamental before evaluating it.
            lean=.018*resolved*cut*sin(rate*(q.x+1.6*warp))*exp(-.5*rate*rate*across);
        }
        vec2 sun=L.xy*visible;
        tufts=.31*grassClumps(root,footprint,1.45,sun)+.51*grassClumps(root,footprint,.51,sun);
        if(span<.17){
            float litter=vnoise(rot67*root*1.24)-.5;
            tufts+=.285*litter*(1.-smoothstep(.01,.17,span));
        }
        // Keep the finer cut-stem distribution continuous across roots.
        // Its angular response comes from the same layer as the clumps.
        if(span<.012){
            float stems=vnoise(rotN41*root*3.1)-.5;
            tufts+=.225*stems*(1.-smoothstep(.001,.012,span));
            if(span<.001){
                float grain=vnoise(rot67*root*10.4)-.5;
                tufts+=.29*grain*(1.-smoothstep(.0001,.001,span));
            }
        }
    }
    vec2 along=strip.axes[1];
    // An RMS local slope of 0.10 limits the path at grazing angles.
    vec2 oblique=inversesqrt(vec2(.01)+.99*vec2(v*v,l*l));
    // Keep upright cut blades above the flattened litter. As the mowing
    // influence falls, both populations share the same layer again.
    vec2 side=sqrt(max(vec2(0.),1.-vec2(v*v,l*l)));
    float upright=.26+.36*live;
    float area=.42+.52*live+.29*patchiness;
    float stalk=managed*upright;
    float mixed=(upright-stalk)/(1.-stalk);
    vec2 alongLean=vec2(dot(V.xy,along),dot(L.xy,along))*lean;
    vec2 upper=oblique*max(vec2(0.),.63661977*side+alongLean);
    vec2 projection=mix(vec2(.5),.63661977*side,mixed);
    vec2 lower=projection*oblique;
    vec2 top=exp(-(area*stalk)*upper);
    vec2 mat=exp(-(area*(1.-stalk))*lower);
    vec2 through=top*mat;
    float upperHit=upper.x/max(1.e-5,upper.x+upper.y)*(1.-top.x*top.y);
    float lowerHit=lower.x/(lower.x+lower.y)*(1.-mat.x*mat.y)*top.x*top.y;
    // The azimuthal integral for upright blades is 3 sin(view) sin(sun)
    // / 4. Divide by the projected blade area 2 sin(view) / pi.
    float c=clamp(dot(V,L),-1.,1.);
    float product=side.x*side.y;
    float horizontal=clamp((c-v*l)/max(1.e-5,product),-1.,1.);
    vec2 azimuth=botanicalPhase(horizontal);
    vec2 blades=azimuth*(1.17809725*side.y*upperHit);
    vec2 litter=mix(.5*botanicalPhase(c),.75*product*azimuth,mixed)*(lowerHit/projection.x);
    vec3 passing=mix(vec3(.360,.301,.181),vec3(.385,.310,.158),managed)*(1.-.22*live-.18*rough);
    vec3 reflected=vec3(1.13,1.35,1.36)*blades.x
                  +(1.+vec3(.24,.59,.58)*managed)*litter.x;
    vec3 first=vec3(1.91,1.95,1.44)*(visible*(reflected+passing*(blades.y+litter.y)));
    // Diffuse sky integrates a shorter path than the low solar beam.
    // The dark organic boundary is only visible through both strata.
    float upperSky=exp(-.83*area*stalk);
    vec3 bottom=mix(vec3(1.65,1.63,1.32),vec3(1.86,1.71,1.47),managed);
    vec3 fill=sky*(vec3(1.67,1.63,1.40)*(1.-top.x)
                  +bottom*(top.x*upperSky*(1.-mat.x)));
    vec3 boundary=mix(vec3(.89,.81,.67),vec3(.44,.36,.28),managed);
    vec3 under=boundary*through.x*(sky*exp(-.83*area)+through.y*beam);
    // Interreflection from exposed straw under cut stems. Sum diffuse
    // returns with a mean escape probability for the cut litter layer.
    vec3 recollision=cut*vec3(.094,.108,.038);
    vec3 tint=(vec3(1.)+vec3(.21,.12,-.07)*patchiness)/(1.-recollision);
    return (first+fill+under)*tint*max(.28,1.+tufts);
}

// Broken caliche and drying grass either side of the graded pavement.
vec3 gradedShoulder(Pavement strip,vec2 p,float width,vec3 base){
    vec2 q=strip.local;
    float edge=abs(q.x)-strip.halfWidth;
    float end=min(q.y,strip.extent-q.y);
    if(edge<-.4||edge>4.5||end< -18.)return base;
    float warp=(vnoise(vec2(q.y*.065,sign(q.x)*4.3))-.5)*1.25
              +(vnoise(vec2(q.y*.32,q.x*.55))-.5)*.45*bandAtten(.45*width);
    float d=edge+warp;
    float w=smoothstep(-18.,10.,end)*smoothstep(-.4,.08,edge)*(1.-smoothstep(.4,2.,width));
    float grit=(vnoise(rot67*p*5.4+vec2(9.1,23.7))-.5)*bandAtten(5.4*width);
    float clod=(vnoise(rotN41*p*1.4+vec2(2.3,41.1))-.5)*bandAtten(1.4*width);
    vec3 caliche=vec3(.315,.296,.232)*(1.+clod*.22+grit*.30);
    vec3 thatch=vec3(.265,.270,.192)*(1.+clod*.18+grit*.24);
    base=mix(base,thatch,w*.48*(1.-smoothstep(.95,3.25,d)));
    return mix(base,caliche,w*.72*(1.-smoothstep(.15,1.35,d)));
}
#endif
