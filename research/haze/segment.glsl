// Inputs are virtual eye distances in km. Beer transmission and in-scatter
// are measured between the reflecting water plane and terrain, never over
// the part of the virtual viewing ray below that plane.
struct FiniteAir { vec3 light; vec3 through; };
FiniteAir reflectedSegment(sampler2D beamLut,sampler2D bounceLut,sampler2D shadows,
                           vec3 ray,float start,float end,int samples) {
    FiniteAir a=FiniteAir(vec3(0.),vec3(1.));
    if(start>=end)return a;
    float eye=.001*(2.*options.z-grid.eye.z);
    float c=clamp(dot(ray,sun.xyz),-1.,1.);
    vec2 phase=scatteringPhase(c);
    float dt=(end-start)/float(samples);
    for(int i=0;i<samples;i++){
        float x=start+dt*(float(i)+.5);
        vec2 lateral=ray.xy*(x*1000.);
        float h=max(0.,eye+ray.z*x+.001*dropAt(lateral));
        float sunCos=((radius+eye)*sun.z+x*c)/(radius+h);
        float visible=cloudLight(lateral,h*1000.)*airLight(shadows,gridPoint(grid,lateral),h*1000.);
        vec3 beam=sunlight(beamLut,h,sunCos);
        vec3 bounce=indirect(bounceLut,h,sunCos);
        vec3 molecular=rayleigh*exp(-h/8.);
        float aerosol=exp(-h/1.2);
        // Both endpoints are at terrain heights. Ozone starts above this range.
        vec3 sigma=molecular+mieLoss*aerosol;
        vec3 source=beam*(phase.x*molecular+phase.y*(mie*aerosol))*visible+
                    bounce*(molecular+mie*aerosol);
        vec3 tau=dt*sigma;
        vec3 tr=exp(-tau);
        a.light+=a.through*source*pathWeight(tau,tr,sigma);
        a.through*=tr;
    }
    a.light*=solarColor;
    return a;
}
