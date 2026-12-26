// Thread-local scratch & dust state populated by crystal() for anisotropic
// sunlit micro-scratch glints (Raymond et al. 2016 / Velinov et al. 2018).
vec4 dialScratchState = vec4(0.);
float dialDustHaze = 0.;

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
    float pmax=max(px.x,px.y);
    float edge=max(1.-smoothstep(.0,.091+px.x,abs(abs(p.x)-.037/.247)),
                   smoothstep(.808,.987,r));
    // Screwdriver-slip burrs and fine radial tool scratches crossing the slot lip.
    float slipMask=0.;
    if (pmax < .16 && tag < .5) {
        vec2 q = p + vec2(seed * 3.1, -seed * 2.7);
        float nearSlot = 1. - smoothstep(.04, .34, abs(p.x) - .14);
        vec3 burr = microScratchLayer(mat2(.94, -.34, .34, .94) * q,
                                      vec2(.14, .42), .016, pmax, .48);
        slipMask = burr.x * nearSlot * (.45 + .55 * seed);
    }
    // Fine concentric lathe turning marks on the domed screw crown.
    float turnKeep = exp2(-2.3732 * (26. * pmax) * (26. * pmax));
    float lathe = cos(circle * 26. * r + 6.28 * seed) * turnKeep;
    float abrasion=clamp(.19+(patina.r-1.)*4.8+.31*seed,0.,1.);
    float bare=clamp(.075+.78*abrasion*(.24+.88*edge)+.68*slipMask,0.,1.);
    // Oil and grime trapped inside the slot recess and beneath the outer seat.
    float seatGrime = smoothstep(.78, .98, r) * (.35 + .45 * fract(seed * 7.3));
    if(tag>0.) {
        bare*=.18;
        rough=max(rough,.653);
        ao*=tag>1.?.30:.52;
        seatGrime = max(seatGrime, .55);
    }
    vec3 darkSteel = mix(vec3(.027,.030,.032), vec3(.014,.013,.011), seatGrime);
    vec3 bareAlloy = vec3(.505,.492,.438) * (1. + .08 * lathe);
    base=mix(darkSteel,bareAlloy,bare)*patina;
    metal=mix(.25,.925,bare);
    rough=mix(rough,.245-.04*slipMask,bare) + .11 * seatGrime * (1. - bare);
}

// The sightline travels through a smooth crystal over a textured dial
// card. Store the glass marks on its outer face, the pigments deeper
// in the case. Each is sampled in its own chart through head motion.
void crystal(int id,vec2 surface,vec2 card,vec2 dx,vec2 dy,vec3 t,vec3 b,
             inout vec3 base,inout float rough,inout vec3 n) {
    dialScratchState = vec4(0.);
    dialDustHaze = 0.;
    vec2 seed=vec2(.618,.733)*float(id);
    vec4 print=textureGrad(finishMap,.511*card+seed,.511*dx,.511*dy)*255.-vec4(128.,128.,128.,53.);
    vec4 film=textureGrad(finishMap,.941*surface-seed,.941*dx,.941*dy)*255.-vec4(128.,128.,128.,53.);
    float pigment=1.+clamp(dot(print,vec4(.0025,.0019,.019,.005)),-.36,.41);
    float px = max(length(dx), length(dy));
    float r2 = dot(surface, surface);
    float edge = smoothstep(.80, .994, r2);

    // Gravity-settled meniscus dust concentrated along the lower bezel lip,
    // plus sparse micro-dust specks and faint finger-oil smudge roughness.
    float gravityLip = edge * (.45 + .85 * smoothstep(.35, -.85, surface.y));
    vec3 dustNoise = microNoiseGrad(surface * 19. + seed * 11.3);
    vec3 moteNoise = microNoiseGrad(surface * 68. - seed * 7.1);
    float dustKeep = exp2(-2.3732 * (28. * px) * (28. * px));
    float dust = smoothstep(38., 64., abs(film.x) + .36 * abs(film.y));
    float rimClump = gravityLip * smoothstep(-.25, .65, dustNoise.x + .45 * moteNoise.x * dustKeep);
    float fineMotes = smoothstep(.78, .96, moteNoise.x) * dustKeep * (.28 + .72 * edge);
    float speck = clamp(.20 * dust + .005 * film.z + .0011 * film.w + .42 * rimClump + .24 * fineMotes, 0., .58);

    // Subtle organic finger-oil smudge patches shifting glass roughness.
    vec2 smudgeCtr = .38 * vec2(sin(float(id) * 2.13 + .7), cos(float(id) * 3.07 - .4));
    float smudge = exp2(-6.5 * dot(surface - smudgeCtr, surface - smudgeCtr))
                 * smoothstep(-.15, .55, dustNoise.x) * (.35 + .65 * fract(float(id) * .381966));

    // Analytically filtered micro-scratches on outer crystal glass:
    // (1) sparse curved rag-wiping arcs around an off-centre pivot,
    // (2) two sparse isotropically oriented incidental hairline scratches.
    float scCov = 0.;
    vec2 scNormal2 = vec2(0.);
    vec2 scTan2 = vec2(1., 0.);
    if (px < .036) {
        // Curved wiping arcs: polar coordinates about an off-centre rag pivot.
        vec2 pivot = .34 * vec2(sin(float(id) * 1.91 + 1.1), cos(float(id) * 2.63 - .6));
        vec2 rel = surface - pivot;
        float wr = length(rel);
        float wa = atan(rel.y, rel.x);
        vec2 radial = rel / max(wr, 1.e-4);
        vec2 tangArc = vec2(-radial.y, radial.x);
        vec3 wipe = microScratchLayer(vec2(wr, wa * .42) + seed * .17,
                                      vec2(.048, .28), .0034, px, .38);
        // Two sparse isotropically oriented incidental hairline layers.
        vec4 sA = microScratchIso(surface + seed * .31, .34, .0030, px, .44);
        vec4 sB = microScratchIso(surface - seed * .43 + vec2(.19, -.13), .26, .0024, px, .34);
        scNormal2 = radial * wipe.y * .95 + sA.yz * .90 + sB.yz * .85;
        float wW = wipe.x, wA = sA.x, wB = sB.x;
        scCov = clamp(wW + wA + wB, 0., 1.);
        if (wW >= wA && wW >= wB) scTan2 = tangArc;
        else if (wA >= wB) scTan2 = vec2(-sin(sA.w), cos(sA.w));
        else scTan2 = vec2(-sin(sB.w), cos(sB.w));
    }

    base *= pigment;
    // Bezel-lip ochre-grey dust and frosted micro-scratch scattering.
    vec3 dustTint = mix(vec3(.265,.248,.204), vec3(.35,.32,.25), rimClump);
    base = mix(base, dustTint, speck * (.28 + .68 * edge));
    base += vec3(.048, .046, .041) * scCov;
    rough = clamp(rough + .0009 * film.w + .22 * speck + .065 * smudge + .17 * scCov, .095, .44);
    n = normalize(n + (film.x * t + film.y * b) * (.00015 + .00057 * speck)
                    + (scNormal2.x * t + scNormal2.y * b) * .12);
    if (scCov > .001) {
        vec3 worldTan = normalize(scTan2.x * t + scTan2.y * b);
        dialScratchState = vec4(worldTan, scCov);
    }
    dialDustHaze = clamp(speck * .78 + smudge * .35 + scCov * .70, 0., 1.);
}

// Anisotropic micro-groove sunlight glint BRDF (Raymond et al. 2016 /
// Velinov et al. 2018). A scratch reflects direct sunlight brightest when
// the half-vector is perpendicular to the scratch tangent (h . t_s ~ 0).
vec3 crystalScratchGlint(vec3 n, vec3 v, vec3 l) {
    float sc = dialScratchState.w;
    if (sc <= .001) return vec3(0.);
    vec3 h = normalize(v + l);
    vec3 ts = dialScratchState.xyz;
    vec3 us = normalize(cross(n, ts));
    float ht = dot(h, ts);
    float hu = dot(h, us);
    float vh = max(0., dot(v, h));
    // Narrow longitudinal lobe along scratch tangent, wide across V-groove walls.
    float lobe = exp2(-92. * ht * ht - 2.8 * hu * hu);
    float fresnel = .08 + .92 * pow5(1. - vh);
    return vec3(1.0, .97, .91) * (sc * lobe * fresnel * 2.4);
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
    // Hand-worn knurl crests polish slightly brighter while valleys trap dust.
    float wear = .5 + .5 * microNoiseGrad(vec2(details.x * 11., details.y * 7.)).x;
    float crest = max(0., a * c) * strength * wear;
    float trough = max(0., -a * c) * strength;
    base *= 1. - strength * .14 * (1. + a * c);
    base = mix(base, vec3(.21, .20, .18), .22 * crest);
    base += vec3(.006, .006, .005) * trough;
    float q=rough*rough;
    float residual=.5*slope*slope*(1.-a*a+.1764*(1.-b*b));
    rough=sqrt(sqrt(min(1.,q*q+residual))) - .07 * crest + .06 * trough;
    rough=clamp(rough, .18, .92);
}
