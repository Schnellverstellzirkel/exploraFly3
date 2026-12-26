#ifndef FLY_BOTANICS_GLSL
#define FLY_BOTANICS_GLSL

// Linear sRGB. V and L are unit vectors pointing OUT toward eye and source.
// direct * beam / pi + (diffuse irradiance / pi) * sky. Beam already includes
// light interception. Never apply another Lambert cosine to a canopy.
// Spectra, closure derivation and independent tests in research/botanics.
struct Botanical {
    vec3 beam, sky;
};

// Pointwise phase integrated over isotropic two-sided leaf normals. The two
// weights multiply measured reflectance and transmittance respectively.
vec2 botanicalPhase(float c) {
    float q=c*c;
    float f=1.+q*(.51672705+q*(-.02830003+q*.08236931));
    return vec2(.212206591*f)+vec2(1./3.,-1./3.)*c;
}

// Reciprocal BRF for a mature stand. Pine/birch area fractions sum to <=1,
// spruce fills the remainder. n describes the mean terrain, not bump detail.
// Return sky for the local hemisphere. Apply terrain sky visibility outside.
Botanical botanicsForest(vec3 n,vec3 V,vec3 L,vec2 mixPB) {
    // Three spectra span the fitted four-term model. Both collinear
    // directions remain exact. At the hot spot, r + dr is the open clump.
    vec3 r=vec3(.0557196,.0611603,.0195559)
          +mixPB.x*vec3(.0302878,.0236912,.016757)
          +mixPB.y*vec3(.0374599,.0443605,.0133197);
    vec3 t=vec3(.0321486,.0348361,.0126025)
          +mixPB.x*vec3(-.0040592,-.0011203,-.0068057)
          +mixPB.y*vec3(.0048548,.0143344,-.0111144);
    vec3 dr=vec3(.0371026,.0610531,.0293805)
          +mixPB.x*vec3(.0226565,.0217689,.0270576)
          +mixPB.y*vec3(-.0170776,-.0321147,.0056232);
    vec3 delta=L-V;
    float d2=dot(delta,delta);
    float c=max(-1.,1.-.5*d2);
    // Shadow hiding on two scales, whole crowns and individual shoots.
    float broad=.0729/(.0729+d2);
    float narrow=1.+.02617994/(.02617994+sqrt(d2));
    float l=max(0.,dot(n,L));
    float v=max(0.,dot(n,V));
    // C1 bounded oblique limit of the single-scattering path integral.
    vec2 g=max(vec2(0.),.5-vec2(l,v));
    vec2 phase=botanicalPhase(c)*(l*narrow/(l+v+dot(g,g)));
    float openWeight=phase.x*broad;
    // Cosine-weighted hemisphere integral of the same kernel.
    vec2 dome=vec2(.4016745,.3549291)+v*(vec2(-.2526248,-.6341549)
             +v*(vec2(.2328172,.4292342)+v*vec2(-.0796682,-.1169134)))
             +g.y*g.y*(vec2(-.3337847,-.014931)+g.y*vec2(-.229452,-.5196997));
    float openSky=.0527143+v*.0082049-g.y*g.y*.0909324;
    return Botanical(phase.x*r+phase.y*t+openWeight*dr,
                     dome.x*r+dome.y*t+openSky*dr);
}

void botanicalMaterial(uint species,out vec3 r,out vec3 t) {
    r=species==2u?vec3(.1132045,.1344592,.0678794)
          :species==1u?vec3(.1457665,.1676734,.092751)
                       :vec3(.0928222,.1222134,.0489364);
    t=species==2u?vec3(.0448183,.0624217,.0030163)
          :species==1u?vec3(.0471173,.0657077,.0144365)
                       :vec3(.0531086,.0687374,.030974);
}

// First visible point q on a unit sphere after inverse ellipsoid scaling.
// V and L stay in world space. This integrates the occupied branch patches
// of one tree. Terrain, cloud and neighbouring trees still shadow it.
Botanical botanicsShell(vec3 q,vec3 V,vec3 L,uint species) {
    vec3 r,t;
    botanicalMaterial(species,r,t);
    // Mean access and vertical gradient, plus the open backscatter limit.
    vec3 a=species==2u?vec3(.57910959,-.10776937,.95046305)
          :species==1u?vec3(.57399192,-.09547025,.89631771)
                       :vec3(.52074679,.00549919,.91191958);
    float base=a.x+a.y*q.z;
    vec3 delta=L-V;
    float d2=dot(delta,delta);
    float c=max(-1.,1.-.5*d2);
    float sharedRay=.02617994/(.02617994+sqrt(d2));
    float z=V.z;
    float access=base+z*(.11018023-.09511894*z-.17944162*q.z)
                +L.z*L.z*L.z*(.38590856*q.z-.14780829)
                +dot(q.xy,delta.xy)*(.41000545+.14113679*c)-.08419467*c;
    vec2 beam=botanicalPhase(c)*clamp(mix(access,a.z,sharedRay),0.,1.);
    // The corresponding world-hemisphere integral. A shared pair of weights
    // multiplies the same projected reflection and transmission spectra.
    vec2 sky=vec2(-.01258741,.02173406)
        +z*(vec2(.03174125,.01648001)
        +z*(vec2(-.01448396,-.08608919)+z*vec2(-.03133509,.03296443)))
        +q.z*(vec2(.04253075,.04193258)
        +z*(vec2(-.03786547,-.13194268)+z*vec2(-.0475954,.0645149)))
        +dot(q.xy,V.xy)*(vec2(-.11543716,-.23242571)+z*vec2(-.12577287,.09163581))
        +base*(vec2(.4726038,.46778886)+z*vec2(.31099463,-.27543519));
    return Botanical(beam.x*r+beam.y*t,sky.x*r+sky.y*t);
}

// One visible clump, applicable to a crown shell or bent leaf cluster.
// skyVisibility and beamVisibility describe external occluders only.
// Species indices are shared with branches.glsl. No texture or sampler.
Botanical botanicsCrown(vec3 outward,vec3 V,vec3 L,uint species,
                        float skyVisibility,float beamVisibility) {
    vec3 r,t;
    botanicalMaterial(species,r,t);
    // A two-sided card can expose the exit side of its proxy sphere.
    // Reconstruct the entry normal along the same ray for the chord model.
    float signedV=dot(outward,V);
    vec3 n=outward-2.*min(0.,signedV)*V;
    float v=abs(signedV);
    float u=dot(n,L);
    vec3 delta=L-V;
    float d2=dot(delta,delta);
    float c=max(-1.,1.-.5*d2);
    float overlap=.02617994/(.02617994+sqrt(d2));
    // Two quadrature points on the view chord. Solve distance to sunlight
    // inside a unit sphere, correcting the shared path near backscatter.
    vec2 s=v*vec2(.32505939,1.54931276);
    vec2 q=u-s*c;
    vec2 distanceToLight=sqrt(q*q+s*(2.*v-s))-q;
    vec2 tr=exp2(-1.19022341*(distanceToLight-overlap*min(distanceToLight,s)));
    float w=.5+v*(.10238802+.07554253*v*v);
    vec2 phase=botanicalPhase(c)*(mix(tr.y,tr.x,w)*beamVisibility);
    // Isotropic world sky with both the bent normal and view direction.
    vec2 dome=vec2(.3809073,.3817809)+v*(vec2(-.0827185,-.0951906)+v*(vec2(-.0120277,-.0538225)))
             +n.z*(vec2(.1152374,.1124478)+v*(vec2(-.0196767,.0035327)+v*(vec2(-.0066191,-.021407))))
             +V.z*(vec2(.2676968,-.2676904)+v*(vec2(-.1886756,-.0371617)+v*(vec2(.034759,.0735628))));
    return Botanical(phase.x*r+phase.y*t,(dome.x*r+dome.y*t)*skyVisibility);
}

// Use when the light visibility estimate is an unconditional average over
// other branches on the SAME tree. A hit lies on a clear view ray. Include
// its correlation with the light ray as they approach one another. The
// optional slope is the magnitude of the directional gradient in branchSun.
Botanical botanicsBranch(vec3 outward,vec3 V,vec3 L,uint species,
                         float skyVisibility,float beamVisibility,float slope) {
    vec3 delta=L-V;
    float d2=dot(delta,delta);
    // Two correlation lengths for shoots and crowns. A single weight from
    // paired visibility on all mesh variants. The sky term integrates it.
    float d=sqrt(d2);
    float sharedRay=max(0.,1.-.25*d2)*mix(.02617994/(.02617994+d),.27/(.27+d),.6144665);
    float sharedSky=.1020859+.072938*V.z;
    // Isotropic sky convolved with both the shared path and the baked
    // directionality. Use the original normal for visibility and the
    // reconstructed entry normal for scattering, as in botanicsCrown.
    float v=dot(outward,V);
    float k=2.*min(0.,v);
    float entryZ=outward.z-k*V.z;
    float gradient=.18107298+v*(.03762062-.18107298*k)
                  -outward.z*(.03633214*V.z+.12267797*entryZ+.05118245);
    float access=clamp(mix(skyVisibility,1.,sharedSky)+slope*gradient,0.,1.);
    return botanicsCrown(outward,V,L,species,access,
                         mix(beamVisibility,1.,sharedRay));
}

Botanical botanicsBranch(vec3 outward,vec3 V,vec3 L,uint species,
                         float skyVisibility,float beamVisibility) {
    return botanicsBranch(outward,V,L,species,skyVisibility,beamVisibility,0.);
}

// Multipliers for light reaching a separately rendered understorey.
// effectiveLai includes clumping. sunUp = L.z. No extra ground cosine here.
// Skip for resolved shadows or the stand response, which already includes gaps.
Botanical botanicsShade(float sunUp,float effectiveLai,vec2 mixPB) {
    vec3 a=effectiveLai*(vec3(.4753564,.4671926,.4868356)
                       -mixPB.x*vec3(.0062499,.0052587,.0033725)
                       -mixPB.y*vec3(.0148621,.0164129,.0045596));
    vec3 b=effectiveLai*(vec3(.0044710,.0061252,.0019727)
                       +mixPB.x*vec3(.0060625,.0049624,.0060822)
                       +mixPB.y*vec3(.0069267,.0058811,.0088378));
    // Narrow conifer crowns expose more overhead sky. Preserve the effective
    // area measured in five rings of hemispherical photographs.
    float k=.4250352-.3881698*mixPB.y;
    float mu=max(.0001,sunUp);
    float mu4=mu*mu;
    mu4*=mu4;
    float projected=1.+k*(.16608382-mu4*mu4);
    vec3 direct=exp2((-1.44269504*projected)*(a/mu+b));
    // Four positive nodes for the same angular law under an isotropic sky.
    vec4 depth=-1.44269504*(1.+k*vec4(.1660838,.1659244,.1108900,-.4871180));
    vec3 sky=.0304962*exp2(depth.x*(10.5350242*a+b))
            +.2154561*exp2(depth.y*(2.9832479*a+b))
            +.4904612*exp2(depth.z*(1.4363612*a+b))
            +.2635865*exp2(depth.w*(1.0546760*a+b));
    return Botanical(direct,sky);
}
#endif
