layout(local_size_x=8,local_size_y=8) in;
layout(binding=1) uniform sampler2D beamLut;
layout(binding=2) uniform sampler2D bounceLut;
layout(binding=3) uniform sampler2D atlas;
layout(binding=4) uniform sampler3D sectors;
layout(binding=5,rgba16f) uniform writeonly image3D field;

vec3 gasLight(vec3 beam,vec3 bounce,float mu,float lateral,vec3 scatterR,float aerosol){
    float cosTheta=clamp(mu*sun.z+sqrt(max(0.,1.-mu*mu))*lateral,-1.,1.);
    vec2 phase=scatteringPhase(cosTheta);
    return (beam*(phase.x*scatterR+phase.y*mie*aerosol)+bounce*(scatterR+mie*aerosol))
           /(scatterR+mieLoss*aerosol);
}

// Integrate incoming radiance over solid angle. A new maximum in
// sin(elevation) hides the same part of the sky integral in this sector.
// Evaluate terrain once on each visible strip, including its air path.
vec4 localIncident(vec2 uv,float h,int steps){
    vec4 center=textureLod(atlas,uv,0.);
    h=max(h,center.a+.005);
    float cut=horizon(h);
    vec3 beam=sunlight(beamLut,h,sun.z);
    vec3 bounce=indirect(bounceLut,h,sun.z);
    vec3 total=vec3(0.);
    float terrain=0.;
    int bearings=textureSize(sectors,0).z;
    vec2 metric=(1000./grid.eye.w)*grid.anchor.zw;
    float skyLayer=fieldLayer(h,float(imageSize(field).z));
    for(int j=0;j<bearings;j++){
        float angle=float(j)*(2.*pi/float(bearings));
        vec2 dir=vec2(cos(angle),sin(angle));
        // Stop at the last measured surface texel. Replicating the
        // border by sampler clamping would extend cliffs across open sea.
        vec2 stepUV=dir*metric;
        vec2 span=mix(uv,1.-uv,greaterThan(stepUV,vec2(0.)))-.5/vec2(textureSize(atlas,0));
        vec2 reach=span/max(abs(stepUV),vec2(1.e-10));
        float range=min(16.,min(reach.x,reach.y));
        float lateral=dot(dir,sun.xy);
        float last=-1.,r0=0.,z0=center.a-h;
        vec4 prev=center;
        for(int k=0;k<steps;k++){
            float t=(float(k)+1.)/float(steps);
            float distance=range*t*t*t;
            vec2 location=uv+stepUV*distance;
            vec4 site=textureLod(atlas,location,0.);
            float dz=site.a-h-distance*distance*(.5/radius);
            float mu=dz*inversesqrt(distance*distance+dz*dz);
            if(mu>last){
                float halfMu=.5*(mu+last);
                // Invert the median sin(elevation) for this radial strip.
                // Visible strips can begin midway between the two samples.
                float invHorizontal=inversesqrt(max(1.e-8,1.-halfMu*halfMu));
                float slope=halfMu*invHorizontal;
                float u=clamp((slope*r0-z0)/max(1.e-8,dz-z0-slope*(distance-r0)),0.,1.);
                vec4 surface=mix(prev,site,u);
                float mid=.5*(h+surface.a);
                vec3 molecular=rayleigh*exp(-mid/8.);
                float aerosol=exp(-mid/1.2);
                float path=mix(r0,distance,u)*invHorizontal;
                vec3 tr=exp(-path*(molecular+mieLoss*aerosol));
                vec3 source=gasLight(beam,bounce,halfMu,lateral,molecular,aerosol);
                total+=mix(source,surface.rgb,tr)*(.5*(mu-last));
                last=mu;
            }
            prev=site;
            r0=distance;
            z0=dz;
        }
        if(last<cut){
            // Unresolved distant region. Continue to spherical sea level.
            float mu=.5*(last+cut),x=-(radius+h)*mu,a=h*(2.*radius+h);
            float lengthKm=a/(x+sqrt(max(0.,x*x-a)));
            vec3 molecular=rayleigh*exp(-h/16.);
            float aerosol=exp(-h/2.4);
            vec3 source=gasLight(beam,bounce,mu,lateral,molecular,aerosol);
            vec3 background=vec3(.024,.061,.079)*(max(0.,sun.z)*beam/pi+bounce);
            vec3 tr=exp(-lengthKm*(molecular+mieLoss*aerosol));
            total+=mix(source,background,tr)*(.5*(cut-last));
        }
        terrain+=.5*(1.+last);
        float t=sqrt(max(0.,(last-cut)/(1.-cut)));
        vec3 q=vec3((.5+16.*t)/17.,skyLayer,(float(j)+.5)/float(bearings));
        total+=textureLod(sectors,q,0.).rgb;
    }
    return vec4(total,terrain)/float(bearings);
}
