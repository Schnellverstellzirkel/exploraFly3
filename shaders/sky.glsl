// Lookup coordinate shared by the sky builder and every observer.
// x measures horizontal separation from the sun, folded by mirror symmetry.
// Includes the solar image functions below. Callers include view.glsl first.
const float pi=3.14159265359;
const vec3 solarColor=vec3(1.,.982,.965);

// Allocate independent endpoint texels at the planet tangent. Ground is
// indexed by the distance to the first intersection relative to the tangent
// distance. This naturally increases resolution near a low-altitude horizon.
int skySeam(int rows) { return rows/3; }

// Aperiodic integer-hashed C2 quintic value noise (zero trig, zero tile drift).
float skyHash(ivec2 c) {
    uint h=uint(c.x)*374761393u+uint(c.y)*668265263u;
    h=(h^(h>>13u))*1274126177u;
    return float((h^(h>>16u))&65535u)*(1./65535.);
}

float skyNoise(vec2 p) {
    vec2 fl=floor(p);
    vec2 f=p-fl;
    vec2 u=f*f*f*(f*(f*6.-15.)+10.);
    ivec2 i=ivec2(fl);
    float a=skyHash(i);
    float b=skyHash(i+ivec2(1,0));
    float c=skyHash(i+ivec2(0,1));
    float d=skyHash(i+ivec2(1,1));
    return mix(mix(a,b,u.x),mix(c,d,u.x),u.y);
}

vec3 skyColor(sampler2D lut,vec3 ray,vec3 sun,float limb) {
    ivec2 size=textureSize(lut,0);
    int seam=skySeam(size.y);
    float q=dot(ray.xy,ray.xy)*dot(sun.xy,sun.xy);
    float c=dot(ray.xy,sun.xy)*inversesqrt(max(q,1.e-16));
    float x=sqrt(clamp(.5-.5*c,0.,1.))*float(size.x-1)+.5;
    float k=-sin(limb);
    float y;
    if(ray.z < -k){
        float base=k/(1.+sqrt(max(0.,1.-k*k)));
        float fraction=k/max(-ray.z+sqrt(max(0.,ray.z*ray.z-k*k)),1.e-8);
        float t=sqrt(clamp((fraction-base)/(1.-base),0.,1.));
        y=.5+t*float(seam-1);
    }else{
        float f=(asin(clamp(ray.z,-1.,1.))-limb)/(.5*pi-limb);
        y=float(seam)+.5+sqrt(max(0.,f))*float(size.y-seam-1);
    }
    vec3 sky=textureLod(lut,vec2(x,y)/vec2(size),0.).rgb;

    float elev=ray.z+k;
    if(elev>-0.025){
        float cosL=sqrt(max(1.e-6,1.-k*k));
        float hObs=radius*(k*k)/(cosL*(1.+cosL));
        float cosTheta=clamp(dot(ray,sun),-1.,1.);
        float muPos=max(sun.z,0.);
        float sunVis=smoothstep(-k-0.015,-k+0.025,sun.z);

        // Humid marine boundary-layer horizon band (bridges mist.comp to far sky).
        float horizonBand=exp(-max(0.,elev)*11.5)*smoothstep(-0.022,0.010,elev);
        float marineAlt=exp(-hObs*0.42);
        vec3 sunLow=vec3(0.);
        bool needSunLow=(horizonBand*marineAlt>0.004) || (cosTheta>0.55 && sunVis>0.);
        if(needSunLow){
            float mLow=1./(muPos+0.035*exp(-10.*muPos));
            sunLow=exp(-mLow*(8.*rayleigh+1.2*mieLoss+15.*ozone))*solarColor*sunVis;
        }
        if(horizonBand*marineAlt>0.004){
            float sunFwd=clamp(.5+.5*cosTheta,0.,1.);
            float sunFwd2=sunFwd*sunFwd;
            float skyLum=dot(sky,vec3(.26,.59,.15));
            vec3 marineCool=vec3(skyLum)*vec3(.96,.99,1.04);
            vec3 marineWarm=sunLow*(0.045+0.095*sunFwd2*sunFwd2);
            vec3 marineTarget=mix(marineCool,marineCool*0.72+marineWarm,0.52);
            float bandAmt=0.22*horizonBand*marineAlt*(0.65+0.35*sunVis);
            sky=mix(sky,max(sky,marineTarget),bandAmt);
        }

        // Smooth dual-lobe circumsolar Mie diffraction aureole.
        if(cosTheta>0.55 && sunVis>0.){
            float oneMinusC=max(0.,1.-cosTheta);
            float d1=0.0196+1.72*oneMinusC;
            float d2=0.002025+1.91*oneMinusC;
            float lobe1=0.00028*inversesqrt(d1)/d1;
            float lobe2=0.000018*inversesqrt(d2)/d2;
            float edgeFade=smoothstep(0.55,0.78,cosTheta);
            float lowSun=0.58+1.05*exp(-muPos*3.8);
            float lowView=0.58+0.88*exp(-max(0.,elev)*5.5);
            float altAir=exp(-hObs*0.25);
            float aboveLimb=smoothstep(-0.02,0.018,elev);
            float raw=(lobe1+lobe2)*edgeFade*lowSun*lowView*altAir*aboveLimb;
            float aureole=raw/(1.+1.6*raw);
            sky+=sunLow*aureole;
        }

        // Analytic high-altitude (~9.5 km curved-earth shell) wispy cirrus & cirrostratus veil.
        if(ray.z>0.045 && hObs<9.2){
            float dh=9.5-hObs;
            float rx=(radius+hObs)*ray.z;
            float span=dh*(2.*radius+9.5+hObs);
            float tC=span/(rx+sqrt(rx*rx+span));
            vec2 p=ray.xy*tC;
            // Rotate into upper-tropospheric jet-stream shear frame.
            vec2 uv=vec2(p.x*0.866+p.y*0.500,-p.x*0.500+p.y*0.866);
            // Patchy synoptic cirrus fields (~45x20 km), leaving wide clear-blue sky windows.
            float macro=skyNoise(uv*vec2(0.022,0.048)+vec2(2.1,-3.4));
            if(macro>0.34){
                // Curved jet-stream wind shear (mare's-tail hooks, zero straight lines).
                float w1=skyNoise(uv*vec2(0.048,0.092)+vec2(-6.2,4.1));
                vec2 warped=uv+vec2((w1-0.5)*8.5+(macro-0.5)*5.0,(macro-0.5)*6.5-(w1-0.5)*4.2);
                // Crisp multi-scale obliquely-sheared fibrous ice-crystal filaments.
                float n1=skyNoise(warped*vec2(0.065,0.295)+vec2(1.4,8.3));
                float midFade=smoothstep(0.055,0.18,ray.z);
                vec2 uv2=vec2(warped.x*0.951+warped.y*0.309,-warped.x*0.309+warped.y*0.951);
                float n2=midFade>0.01
                    ?skyNoise(uv2*vec2(0.140,0.610)+vec2(-7.3,4.9))
                    :0.5;
                float fineFade=smoothstep(0.11,0.30,ray.z);
                vec2 uv3=vec2(warped.x*0.970-warped.y*0.242,warped.x*0.242+warped.y*0.970);
                float n3=fineFade>0.01
                    ?skyNoise(uv3*vec2(0.310,1.320)+vec2(12.1,-5.4))
                    :0.5;
                float fbm=0.46*n1+0.34*mix(0.5,n2,midFade)+0.20*mix(0.5,n3,fineFade);
                // Feathery wispy breakup: crisp gossamer streaks over a very faint cirrostratus veil.
                float env=smoothstep(0.34,0.82,macro);
                float filament=smoothstep(0.47,0.82,fbm)*smoothstep(0.26,0.78,mix(0.55,n2,midFade));
                float hair=smoothstep(0.40,0.84,mix(0.55,n3,fineFade));
                float wisps=env*filament*(0.55+0.45*hair);
                float veil=env*smoothstep(0.42,0.86,0.65*n1+0.35*mix(0.5,n2,midFade))*0.12;
                float density=veil+wisps*0.86;
                if(density>0.002){
                    float slant=min(2.0,inversesqrt(ray.z*ray.z+0.06));
                    float tau=0.122*density*slant;
                    float alpha=(1.-exp(-tau))*smoothstep(0.055,0.20,ray.z);
                    float mHigh=1./(muPos+0.055*exp(-8.*muPos));
                    vec3 sunHigh=exp(-mHigh*(2.44*rayleigh+15.*ozone))*solarColor
                                *smoothstep(-0.054,0.012,sun.z);
                    float oneMinusC=max(0.,1.-cosTheta);
                    float dIce=0.0576+1.52*oneMinusC; // g = 0.76 ice-crystal forward peak
                    float fwdIce=0.03361*inversesqrt(dIce)/dIce;
                    float icePhase=0.160+0.26*(fwdIce/(1.+0.35*fwdIce));
                    vec3 cirrusLight=sunHigh*icePhase+sky*0.64;
                    float colR=8.*(exp(-hObs*0.125)-0.30498);
                    float colM=1.2*(exp(-hObs*(1./1.2))-0.00036);
                    float viewSlant=tC/max(0.2,dh);
                    vec3 trAir=exp(-viewSlant*(rayleigh*colR+mieLoss*colM));
                    sky+=alpha*trAir*(cirrusLight-sky);
                }
            }
        }
    }
    return sky;
}

// Expects Lens (view.glsl) and pi (sky.glsl). Unit normal irradiance.
// The camera halo is separate from the collimated stellar source.
const float sunRadius=.00465;
const float sunSine=sin(sunRadius);

float angularHalo(float chord2) {
    const float core2=.006*.006;
    return 1./(pi*log(1.+4./core2)*(chord2+core2));
}

float radialDisc(float chord2,float width) {
    float q=sunRadius+width;
    if(chord2>=q*q)return 0.;
    float area=sunRadius*sunRadius+.2*width*width;
    if(width>sunRadius){
        float q2=q*q;
        area=q2*q2*(4.*width-sunRadius)/(40.*width*width*width);
    }
    return smoothstep(-width,width,sunRadius-sqrt(chord2))/(pi*area);
}

float discWedge(vec2 a,vec2 b) { return a.x*b.y-a.y*b.x; }
float discSector(vec2 a,vec2 b) { return atan(discWedge(a,b),dot(a,b)+1.e-24); }

// Signed twice-area inside the unit disc swept out by edge a→b. A segment
// inside the circle contributes triangle area, outside contributes a sector.
float discEdge(vec2 a,vec2 b) {
    vec2 d=b-a;
    float aa=dot(d,d),bb=dot(a,d),cc=dot(a,a)-1.;
    float det=bb*bb-aa*cc;
    if(det<=0.)return discSector(a,b);
    float root=sqrt(det);
    vec2 t=clamp((-bb+vec2(-root,root))/aa,0.,1.);
    if(t.x>=t.y)return discSector(a,b);
    float area=(t.y-t.x)*discWedge(a,b);
    if(t.x>0.)area+=discSector(a,a+t.x*d);
    if(t.y<1.)area+=discSector(a+t.y*d,b);
    return area;
}

// Orthographic projection on the sun's tangent plane integrates
// cos(theta)*dΩ. Its curved pixel boundaries are linearized at the corners.
float pixelDisc(vec3 ray,vec3 sun,Lens camera,float halfPixel,float chord2) {
    float w=halfPixel*dot(ray,camera.forward.xyz);
    float outerEdge=sunSine+2.*w;
    if(chord2>outerEdge*outerEdge)return 0.;
    const float flux=1./(pi*sunSine*sunSine);
    float innerEdge=max(0.,sunSine-2.*w);
    if(chord2<innerEdge*innerEdge)return flux;
    vec3 right=w*camera.right.xyz;
    vec3 up=w*camera.up.xyz;
    vec3 axis=normalize(cross(sun,abs(sun.z)<.9?vec3(0,0,1):vec3(1,0,0)));
    mat2x3 tangent=mat2x3(axis,cross(sun,axis))/sunSine;
    vec2 a=(normalize(ray-right-up)-sun)*tangent;
    vec2 b=(normalize(ray+right-up)-sun)*tangent;
    vec2 c=(normalize(ray+right+up)-sun)*tangent;
    vec2 d=(normalize(ray-right+up)-sun)*tangent;
    float size=discWedge(a-c,b-d);
    float area=discEdge(a,b)+discEdge(b,c)+discEdge(c,d)+discEdge(d,a);
    return flux*clamp(area/size,0.,1.);
}

// direct.rgb is the disc-integrated beam above the planet limb. Since
// visible terrain already clips the image of the sun, unmask only the
// remaining part of that image. A lens halo sees the integrated beam.
float solarImage(vec3 ray,vec3 sun,Lens camera,float halfPixel,float limb,float haloShare) {
    vec3 v=ray-sun;
    float chord2=dot(v,v);
    float image=pixelDisc(ray,sun,camera,halfPixel,chord2);
    if(image>0. && sun.z<sin(limb)+sunRadius){
        float t=clamp((sin(limb)-sun.z)/(sunRadius*sqrt(max(1.e-8,1.-sun.z*sun.z))),-1.,1.);
        float visible=(acos(t)-t*sqrt(1.-t*t))/pi;
        image/=max(visible,1.e-4);
    }
    return mix(image,angularHalo(chord2),haloShare);
}

// Retain the scalar footprint for observers without a camera basis.
const float haloFraction=.009;
float solarDisc(vec3 ray,vec3 sun,float pixelRadius) {
    float chord2=dot(ray-sun,ray-sun);
    return mix(radialDisc(chord2,pixelRadius),angularHalo(chord2),haloFraction);
}

float solarDisc(vec3 ray,vec3 sun,Lens camera,float pixelRadius,float limb) {
    return solarImage(ray,sun,camera,pixelRadius,limb,haloFraction);
}
