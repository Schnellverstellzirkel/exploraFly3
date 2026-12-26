// Beckmann masking for a projected slope distribution. The horizontal
// components of the direction are expressed in the wind basis.
float smithWater(float cosine,vec2 direction,vec2 alpha2) {
    float a=cosine*inversesqrt(max(dot(alpha2,direction*direction),1.e-12));
    return a>=1.6?1.:((3.535+2.181*a)*a)/(1.+a*(2.276+2.577*a));
}

// The reflected ray moves by 2 d((v.n)n). Project its differential onto
// the radial and tangential axes of the solar limb.
float reflectedVariance(vec3 axis,vec3 r,vec3 n,float nv,mat2 wind,vec2 alpha2) {
    vec2 g=(nv*axis.xy-dot(n,axis)*r.xy)*wind;
    return (2.*n.z*n.z)*dot(g*g,alpha2);
}

// Fourth and sixth moments distinguish a luminous disc from a Gaussian
// with the same covariance. Expand 2 J1(2 sqrt(t))/2 sqrt(t) after
// factoring out exp(-t/2). Use the trace and determinant of C^-1 S.
float discCorrection(float value,float trace,float det,float x) {
    float k1=x-trace;
    float k2=2.*trace*(trace-2.*x)+4.*det*(2.*value-1.);
    float k3=24.*(trace*trace-det)*x-8.*trace*trace*trace-24.*trace*det*(2.*value-1.);
    float fourth=k1*k1+k2;
    float sixth=k1*(fourth+2.*k2)+k3;
    // Continue the cubic at its inflection by its tangent. Otherwise
    // the outer tail can turn upward and produce a second bright rim.
    float b=clamp(trace-2.*det*value/max(x,1.e-10),0.,trace);
    float tail=max(0.,k1-4.*b);
    sixth-=tail*tail*tail;
    return max(0.,1.+(sixth-6.*fourth)/144.);
}

uint glintHash(uint x) {
    x^=x>>16u;
    x*=0x7feb352du;
    x^=x>>15u;
    x*=0x846ca68bu;
    x^=x>>16u;
    return x;
}

// Box-Muller N(0,1) variate from a 32-bit hash, preserving exact far-tail
// statistics out to >4.8 sigma for isolated shoulder sparkles.
float glintNormal(uint h) {
    float u1=(float(h&65535u)+.5)*(1./65536.);
    float u2=(float(h>>16u)+.5)*(1./65536.);
    return sqrt(-2.*log(u1))*cos(6.2831853*u2);
}

// Camera-invariant, anchor-step-exact wind-axis lattice coordinate.
// Splitting dir * gridStep into an exact 10-bit high part + low residual keeps
// anchor * vHi bit-exact in float32 up to +/-160 km (zero swim or modulo seam).
void windLattice(vec2 anchor,vec2 local,vec2 dir,float invL,float shift,out int idx,out float frac) {
    vec2 v=dir*grid.eye.w;
    vec2 vHi=floor(v*64.+.5)*(1./64.);
    vec2 vLo=v-vHi;
    float p0=(anchor.x*vHi.x)*invL;
    float p1=(anchor.y*vHi.y)*invL;
    float f0=floor(p0),f1=floor(p1);
    float rem=(p0-f0)+(p1-f1)+(dot(anchor,vLo)+dot(local,dir)+shift)*invL;
    float f2=floor(rem);
    idx=int(f0)+int(f1)+int(f2);
    frac=rem-f2;
}

// Evaluate one anisotropic pyramid level (lu, lv) of the Deliot & Belcour (HPG 2023)
// distributed Binomial wave-crest glint model. Pure ALU, exact unit expectation.
float glintLevel(vec2 anchor,vec2 local,vec2 d,vec2 side,vec2 qSlope,float windSpeed,
                 float pBase,float calmFade,float lu,float lv) {
    float Lu=exp2(lu),Lv=exp2(lv);
    float invLu=exp2(-lu),invLv=exp2(-lv);
    // Physical capillary-gravity phase speed along wind + dispersion twinkle rate.
    float activeWind=smoothstep(0.,.45,windSpeed);
    float cPhase=min(windSpeed,sqrt(1.561*Lu+.00046/max(Lu,.01)))*activeWind;
    float shift=-cPhase*options.x;
    int ix,iy;
    float fx,fy;
    windLattice(anchor,local,d,invLu,shift,ix,fx);
    windLattice(anchor,local,side,invLv,0.,iy,fy);

    // Effective number of statistically independent wave-crest groups inside
    // this anisotropic cell (JONSWAP dominant gravity-swell correlation lengths).
    // Stays O(1) across 50-600 m flight distances (crisp discrete ripple heads)
    // and grows toward N >> 1 at the far horizon for smooth silver convergence.
    float Nc=(1.+Lu*(1./48.))*(1.+Lv*(1./115.));
    float p=clamp(pBase,1.e-7,.995);
    float lp=p<1.e-3?p*(1.+.5*p):-log(1.-p);
    float x=Nc*lp;
    float pHit=x<1.e-3?x*(1.-.5*x):1.-exp(-x);
    float mu=Nc*p;
    float sigB2=(1.-p)/max(1.e-7,mu);
    float sigLN=sqrt(log(1.+sigB2));
    float wDense=max(smoothstep(1.8,7.0,mu),smoothstep(.65,.96,p));
    // Smoothly transition from discrete localized wave-crest heads to the exact
    // partition-of-unity bilinear cell filter only at true far horizon or calm.
    float ex=max(0.,Nc-1.);
    float discrete=calmFade/(1.+.025*ex*ex);

    // Shift origin by -0.5 so the 2x2 neighborhood (0..1, 0..1) covers every
    // jittered crest ellipse with zero cell-border clipping.
    float ux=fx-.5,uy=fy-.5;
    if(ux<0.){ix-=1;ux+=1.;}
    if(uy<0.){iy-=1;uy+=1.;}
    vec2 cellPos=vec2(ux,uy)+.5; // in [0.5, 1.5)

    // Twinkle phase drift in whitened slope space (faster for short ripples,
    // slower for large swell crests).
    float twinkle=clamp(.55*inversesqrt(max(Lu,.14)),.15,1.5)*activeWind*options.x;
    uint levelKey=glintHash(uint(int(lu)+64)*0x9e3779b9u^uint(int(lv)+64)*0x85ebca77u);

    // Sharp physical curved-crest specular kernel (1 - r^2)^4 (compact support,
    // exact integral over R^2 = 1): sleek ~3:1 cross-wind wave-crest highlights
    // with luminous warm-gold rims and clean dark blue/teal troughs between crests.
    const float Ru=.34,Rv=.54;
    const float invRu=1./Ru,invRv=1./Rv;
    const float crestNorm=5./(pi*Ru*Rv);

    float acc=0.;
    for(int oy=0;oy<2;++oy){
        for(int ox=0;ox<2;++ox){
            int cx=ix+ox,cy=iy+oy;
            uint cellSeed=glintHash(uint(cx)*0x9e3779b9u^glintHash(uint(cy)*0x85ebca77u^levelKey));
            vec2 jit=(vec2(float(cellSeed&1023u),float((cellSeed>>10u)&1023u))*(1./1023.)-.5)*.54;
            vec2 center=vec2(float(ox)+.5,float(oy)+.5)+jit*discrete;
            vec2 dp=cellPos-center;

            // Bilinear partition-of-unity weight (for horizon/calm convergence).
            float wTent=(ox==0?1.-ux:ux)*(oy==0?1.-uy:uy);

            // Organic per-crest angle jitter (+/- 15 deg, Donelan-Banner spread)
            // eliminates any Cartesian grid regularity.
            float ang=(float((cellSeed>>20u)&1023u)*(1./1023.)-.5)*.52*discrete;
            float ca=cos(ang),sa=sin(ang);
            vec2 rd=vec2(dp.x*ca+dp.y*sa,-dp.x*sa+dp.y*ca);
            vec2 er=rd*vec2(invRu,invRv);
            float r2=dot(er,er);
            float q2=max(0.,1.-r2);
            float q4=q2*q2;
            float wCrest=r2<1.?crestNorm*q4*q4:0.;
            float wSpatial=mix(wTent,wCrest,discrete);
            if(wSpatial<=1.e-5)continue;

            // C1-continuous, exact variance-preserving (Heitz & Neyret L2-normalized)
            // standard normal in 2D whitened slope space + smooth temporal drift.
            float phi=float(cellSeed>>24u)*(6.2831853/256.);
            vec2 sc=qSlope+twinkle*vec2(cos(phi),sin(phi));
            vec2 sf=floor(sc);
            vec2 st=sc-sf;
            vec2 sh=st*st*(3.-2.*st);
            vec2 wx=vec2(1.-sh.x,sh.x);wx*=inversesqrt(dot(wx,wx));
            vec2 wy=vec2(1.-sh.y,sh.y);wy*=inversesqrt(dot(wy,wy));
            ivec2 si=ivec2(sf);
            uint s00=glintHash(cellSeed^(uint(si.x)*0x27d4eb2du)^(uint(si.y)*0x165667b1u));
            uint s10=glintHash(cellSeed^(uint(si.x+1)*0x27d4eb2du)^(uint(si.y)*0x165667b1u));
            uint s01=glintHash(cellSeed^(uint(si.x)*0x27d4eb2du)^(uint(si.y+1)*0x165667b1u));
            uint s11=glintHash(cellSeed^(uint(si.x+1)*0x27d4eb2du)^(uint(si.y+1)*0x165667b1u));
            float z=wx.x*(wy.x*glintNormal(s00)+wy.y*glintNormal(s01))
                   +wx.y*(wy.x*glintNormal(s10)+wy.y*glintNormal(s11));

            // Exact-expectation Distributed Binomial realization B (E[B] = 1).
            float zc=clamp(z,-5.5,5.5);
            float Q=1./(1.+exp(zc*(1.5976+.070566*zc*zc))); // upper-tail Phi(-z)
            float bSparse=0.;
            if(Q<pHit){
                float tHit=1.-Q/max(1.e-12,pHit);
                // Smooth peaked solar-crest glint profile (integral 0..1 of 3 t^2 = 1).
                bSparse=(3.*tHit*tHit)/max(1.e-12,pHit);
            }
            float bDense=exp(sigLN*zc-.5*sigLN*sigLN);
            float B=mix(bSparse,bDense,wDense);
            acc+=wSpatial*B;
        }
    }
    return acc;
}

float sunReflection(vec3 n,vec3 view,float nv,Ripples ripple,vec3 reflected,float halfPixel) {
    const float radius=.00465;
    const float r2=radius*radius;
    float nl=dot(n,sun.xyz);
    vec3 sum=view+sun.xyz;
    if(nl<=0.||nv<=0.||sum.z<=.00001)return 0.;
    vec2 residual=sum.xy+sum.z*ripple.slope;
    float extent=radius+sqrt(2.)*halfPixel;
    float reach=sum.z+extent;
    // Conservative support of the solar disc, pixel and all but 1e-8
    // of the Gaussian slope probability. Most of a lake misses the sun.
    float along=clamp(ripple.alongShare,.5,.93);
    float limit=(74.*along)*ripple.unresolved*reach*reach+2.*extent*extent*(1.+dot(ripple.slope,ripple.slope));
    if(dot(residual,residual)>limit)return 0.;
    float windSpeed=length(breeze.xy);
    vec2 d=windSpeed>0.?breeze.xy/windSpeed:vec2(1.,0.);
    vec2 side=vec2(-d.y,d.x);
    mat2 wind=mat2(d,side);
    // Scale- and slick-aware anisotropic slope covariance from the active
    // unresolved bands of the Donelan-Banner + Horvath directional spectrum.
    vec2 alpha2=ripple.unresolved*vec2(2.*along,2.*(1.-along));
    float pixel=halfPixel*halfPixel/3.;
    float weight=smoothstep(0.,.1*r2,ripple.unresolved+pixel);
    float disc=0.;
    if(weight<1.) {
        vec3 delta=reflected-sun.xyz;
        vec3 radial=delta-reflected*dot(reflected,delta);
        radial*=inversesqrt(max(dot(radial,radial),1.e-20));
        float u=pixel+reflectedVariance(radial,reflected,n,nv,wind,alpha2);
        float v=pixel+reflectedVariance(cross(reflected,radial),reflected,n,nv,wind,alpha2);
        // The circular limb recedes quadratically in the tangent direction.
        float width=sqrt(max(1.e-18,5.*u+(2.5/r2)*v*v));
        float edge=radius-length(delta)-.5*v/radius;
        disc=smoothstep(-width,width,edge)*fresnelWater(nv)/(pi*r2);
    }

    // Transform not only the slopes but also the source profile. The
    // differential of (v+l).xy/(v+l).z applied to a uniform disc gives S.
    vec2 p=(sum.xy*wind)/sum.z;
    vec2 q=(residual*wind)/sum.z;
    vec2 l=sun.xy*wind;
    vec2 t=l-sun.z*p;
    float source=.5*r2+2.*pixel;
    float scale=source/(sum.z*sum.z);
    vec2 k=sun.z+l*p;
    vec2 diagonal=scale*(k*k+l.yx*l.yx*(1.+p*p));
    float off=scale*(p.x*p.y-t.x*t.y);
    vec2 a=diagonal+alpha2;
    // det(I + p p' - t t') = (l.z + dot(l.xy,p))^2. The direct
    // subtraction is ill-conditioned with the sun almost at the horizon.
    float root=.5*scale*dot(sum,sum)/sum.z;
    float detS=root*root;
    float mixed=dot(alpha2.yx,diagonal);
    float det=max(1.e-22,detS+mixed+alpha2.x*alpha2.y);
    vec2 z=(a.yx*q-off*q.yx)/det;
    float value=max(0.,dot(z,q));
    if(value>20.)return (1.-weight)*disc;
    float shape=exp(-value);
    if(scale>.012*ripple.unresolved) {
        float fraction=.5*r2/source;
        float tr=fraction*(2.*detS+mixed)/det;
        float minor=fraction*fraction*detS/det;
        float x=2.*fraction*max(0.,value-dot(z*z,alpha2));
        shape*=discCorrection(value,tr,minor,x);
    }
    float m2=1.+dot(p,p);
    float distribution=shape*n.z*m2*m2*inversesqrt(det)/pi;
    float fresnel=fresnelWater(.5*length(sum));
    float masking=smithWater(nl,sun.xy*wind*n.z,alpha2)*
                  smithWater(nv,view.xy*wind*n.z,alpha2);
    float smoothSpec=distribution*masking*fresnel/(4.*nv);

    // Anisotropic multi-scale discrete wave-crest glint NDF (Deliot & Belcour 2023).
    // Preserves mirror-calm lakes (disc) and exact area-averaged energy conservation.
    float calmFade=smoothstep(1.5e-5,2.5e-4,ripple.unresolved);
    if(calmFade>0.&&value<11.5) {
        // Hydrodynamic wave-crest modulation: short ripples strain & cluster on
        // resolved wave crests while troughs stay darker and partially shadowed.
        // Log-normal factor preserves exact unit expectation E[crestMod] = 1.
        float cr=clamp(ripple.crest,-2.5,2.5);
        float cBeta=.45*smoothstep(2.e-5,2.e-3,ripple.unresolved);
        float crestMod=exp(cBeta*cr-.5*cBeta*cBeta);

        // Peak per-crest solar hit probability from the exact solar/slope area ratio.
        float sunShare=sqrt(clamp(detS/det,0.,1.));
        float p0=mix(.115,.995,smoothstep(.02,.65,sqrt(sunShare)));
        float pBase=p0*min(shape,1.25)*crestMod;

        // Exact screen-space Jacobian column-norm projection into wind axes:
        // guarantees consistent crisp pixel-scale ripple heads at every grazing
        // angle and wind azimuth (zero chunky streaks when wind crosses view).
        float footW=max(1.e-3,ripple.mpp*sqrt(max(.18,view.z)));
        float footL=footW/max(view.z,.035);
        float invFootW=1./footW,invFootL=1./footL;
        float hlen=length(view.xy);
        vec2 fxy=hlen>1.e-4?view.xy/hlen:d;
        float duv=dot(fxy,d);
        float dvv=dot(fxy,side);
        float mPerPxU=inversesqrt(max(1.e-12,(dvv*invFootW)*(dvv*invFootW)+(duv*invFootL)*(duv*invFootL)));
        float mPerPxV=inversesqrt(max(1.e-12,(duv*invFootW)*(duv*invFootW)+(dvv*invFootL)*(dvv*invFootL)));
        // Wind-aligned wave-crest cell sizes: bright (1 - r^2)^4 core spans
        // ~1.0-1.9 px along-wind (Nyquist/TAA-safe) x ~3.0-5.8 px cross-wind.
        float targetU=max(.18,1.85*mPerPxU);
        float targetV=max(.56,max(3.6*mPerPxV,2.4*min(mPerPxU,1.5*mPerPxV)));
        float lu=log2(targetU),lv=log2(targetV);
        float lu0=floor(lu),lv0=floor(lv);
        float fu=lu-lu0,fv=lv-lv0;

        // Whitened required micro-slope coordinates (bin width ~0.55 sigma).
        vec2 qSlope=q*inversesqrt(max(.5*alpha2,vec2(1.e-9)))*(1./.55);
        vec2 anchor=grid.anchor.xy;
        vec2 local=grid.eye.xy+ripple.pos;

        // 3-vertex simplex interpolation on the anisotropic (lu, lv) scale pyramid.
        float w0,w1,w2,lu1,lv1;
        if(fu>=fv){
            w0=1.-fu;w1=fu-fv;w2=fv;
            lu1=lu0+1.;lv1=lv0;
        }else{
            w0=1.-fv;w1=fv-fu;w2=fu;
            lu1=lu0;lv1=lv0+1.;
        }
        float glint=0.,wSum=0.;
        if(w0>.02){glint+=w0*glintLevel(anchor,local,d,side,qSlope,windSpeed,pBase,calmFade,lu0,lv0);wSum+=w0;}
        if(w1>.02){glint+=w1*glintLevel(anchor,local,d,side,qSlope,windSpeed,pBase,calmFade,lu1,lv1);wSum+=w1;}
        if(w2>.02){glint+=w2*glintLevel(anchor,local,d,side,qSlope,windSpeed,pBase,calmFade,lu0+1.,lv0+1.);wSum+=w2;}
        glint=wSum>0.?glint/wSum:1.;
        // Liouville radiance ceiling: no microfacet glint can exceed a 100%
        // mirror reflection of the solar disc (also prevents fp16 HDR overflow).
        float solarCeiling=fresnel/(pi*r2);
        smoothSpec=min(smoothSpec*mix(1.,crestMod*glint,calmFade),solarCeiling);
    }
    return mix(disc,smoothSpec,weight);
}
