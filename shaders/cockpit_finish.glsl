// Exposed edges on the sheet metal and on the spun bezels wear first.
// A chart follows the hardware, so polish never swims with the camera.
void panelFinish(int id,vec2 footprint,inout vec3 base,inout float rough,
                 inout float metal,inout vec3 n,inout float ao) {
    vec2 p=details.xy;
    vec3 localN=transpose(bodyAxes())*n;
    vec3 coat=vec3(1.);
    bool grip=material==LEATHER || material==ROCKER || material==DARK;
    float scale=grip?6.4:(material==INSTRUMENT?4.7:2.9);
    applyPaint(coat,rough,n,scale*localPos,localN);

    // Dominant-axis body-space coordinates in metres for isotropic millimetre
    // crinkle enamel, edge chipping, micro-scratches, and crevice dust.
    vec3 an = abs(localN);
    vec2 uv = (an.x >= an.y && an.x >= an.z) ? localPos.yz
            : (an.y >= an.z) ? localPos.zx : localPos.xy;
    float stepM = max(1.e-5, length(fwidth(localPos)));
    vec3 macroMottle = microNoiseGrad(uv * 22. + vec2(float(id) * 1.37, -float(id) * .83));
    vec3 chipFine = microNoiseGrad(uv * 118. - vec2(3.1, 7.4));
    float crevice = smoothstep(.86, .28, ao);

    float edge=0.;
    if(id==32||id==35||id==36) {
        // The clipped perimeter and the thin, pressed fold around the
        // attachment face are measured in the part's own chart.
        vec2 halfSize=id==36?vec2(.05,.049):vec2(.155,.103);
        vec2 q=halfSize*(1.-abs(2.*p-1.));
        float distance=min(q.x,q.y);
        float px=max(1.e-6,2.*dot(halfSize,footprint));
        edge=1.-smoothstep(.00045,.0019+.46*px,distance);
        if(id==32)base=vec3(.102,.115,.118);
        if(id==36) {
            // An unpainted two-piece cover, slightly different alloys.
            base=vec3(.244,.246,.235)*mix(.62,1.,step(.468,p.y));
            float joint=stripe(p.y-.468,.003,footprint.y+.00001);
            base*=1.-.75*joint;
            rough=.48;
            metal=.51;
        } else {
            float ridge=stripe(distance-.0032,.00052,px);
            base*=1.-.23*ridge;
        }
    }
    if(id==33) {
        float gap=length(p)-.954;
        vec2 side=abs(p);
        float bore=length(side-.767);
        float shadow=1.-smoothstep(.01,.131,gap);
        shadow=max(shadow,1.-smoothstep(.049,.135,bore));
        ao*=1.-.47*shadow;
        float outer=1.-max(side.x,side.y);
        edge=1.-smoothstep(.0,.028,min(outer,abs(bore-.08)));
    }
    if(id==34||id==38) {
        // The outer shoulder wears through to metal in interrupted
        // arcs. The opening itself is blackened to reduce stray light.
        float lip=smoothstep(.269,.297,p.y);
        edge=max(lip,.42*stripe(p.y-.177,.005,.001+footprint.y));
        rough=mix(rough,.31,lip*.55);
        ao*=.52+.48*smoothstep(.148,.268,p.y);
    }

    // General physical perimeter edge detection for console castings, levers,
    // switch plates, and frame members carrying unit [0,1] face charts.
    // Guard against metric signed charts (rounded() in cockpit.cpp where
    // footprint ~ stepM) so their x=0 / y=0 centreline is never treated as an edge.
    if (edge <= 0. && !grip && id != 8 && id != 9 && id != 36) {
        float minU = min(p.x, 1. - p.x);
        float minV = min(p.y, 1. - p.y);
        if (minU > 1.e-4 && minV > 1.e-4 && footprint.x > 1.8 * stepM && footprint.y > 1.8 * stepM) {
            float dU = (minU / footprint.x) * stepM;
            float dV = (minV / footprint.y) * stepM;
            float dEdge = min(dU, dV);
            float corner = smoothstep(.012, .001, max(dU, dV));
            float rimMask = 1. - smoothstep(.0006, .0038 + .4 * stepM, dEdge);
            // Break edge into irregular hand-worn flakes so edges never look outlined.
            float flake = smoothstep(.18, .66, .52 * macroMottle.x + .48 * chipFine.x + .35 * corner);
            edge = rimMask * flake * .85;
        }
    }

    // Authentic 1950s FAA black crinkle/wrinkle-finish enamel on instrument
    // panels, castings, and housings. Buckled ridges are band-limited in
    // body-space metres with LEAN-consistent variance folding into roughness.
    bool painted = !grip && id != 8 && id != 9 && id != 36;
    float scratchWear = 0.;
    if (painted) {
        float crinkleAmp = material == TEXTURE_PLATE ? 1.15
                         : material == INSTRUMENT ? .95
                         : material == PANEL ? .85 : .55;
        // Bright signal enamels (yellow jettison lever, red/ivory buttons) are
        // smooth gloss/semi-gloss lacquer rather than heavy crinkle paint.
        bool brightEnamel = (id == 2 || id == 3 || id == 4 || id == 11);
        if (brightEnamel) crinkleAmp = .18;

        float burnish = clamp(.32 + .42 * (coat.r - 1.) * 3. + .28 * macroMottle.x, 0., 1.);
        float crinkleVar = 0.;
        if (stepM < .0045) {
            float keep1 = exp2(-2.3732 * (520. * stepM) * (520. * stepM));
            float keep2 = exp2(-2.3732 * (1160. * stepM) * (1160. * stepM));
            float warp = macroMottle.x * .0026 + chipFine.x * .0009;
            vec3 c1 = microNoiseGrad((uv + vec2(warp, -warp)) * 520.);
            vec3 c2 = microNoiseGrad((uv + vec2(-warp, warp) * .8) * 1160. + vec2(11.3, -5.7));
            // Smooth ridged buckling: tight valleys, rounded satin crests.
            float invR = inversesqrt(c1.x * c1.x + .045);
            float ridge = 1. - sqrt(c1.x * c1.x + .045);
            vec2 ridgeGrad = (-c1.x * invR) * c1.yz;
            float att = crinkleAmp * (1. - .42 * burnish);
            vec2 cSlope = ridgeGrad * (.062 * att * keep1) + c2.yz * (.024 * att * keep2);
            crinkleVar += (.0026 * att * att) * (1. - keep1 * keep1)
                        + (.00045 * att * att) * (1. - keep2 * keep2);
            // Trapped light-dust in tight crinkle valleys vs burnished satin crests.
            float valley = clamp(1. - ridge, 0., 1.) * keep1 * crinkleAmp;
            float crest = smoothstep(.52, .94, ridge) * keep1 * crinkleAmp;
            base += vec3(.0075, .0074, .0066) * valley * (.40 + .60 * crevice);
            rough = clamp(rough + .12 * valley - .065 * crest * (.4 + .6 * burnish), .18, .92);

            // Sparse isotropic millimetre-scale tool/handling scuff scratches.
            if (stepM < .0022) {
                vec4 sc1 = microScratchIso(uv, .022, .00014, stepM, brightEnamel ? .36 : .24);
                scratchWear = sc1.x;
                if (scratchWear > 0.) cSlope += .085 * sc1.yz;
            }
            vec3 cObj = (an.x >= an.y && an.x >= an.z) ? vec3(0., cSlope.x, cSlope.y)
                      : (an.y >= an.z) ? vec3(cSlope.y, 0., cSlope.x)
                      : vec3(cSlope.x, cSlope.y, 0.);
            cObj -= localN * dot(localN, cObj);
            n = normalize(n + bodyAxes() * cObj);
        } else {
            float att = crinkleAmp * (1. - .42 * burnish);
            crinkleVar = .00305 * att * att;
        }
        float a = rough * rough;
        rough = sqrt(sqrt(clamp(a * a + crinkleVar, .0016, 1.)));

        // High-touch bright controls (e.g. yellow canopy jettison lever, red
        // buttons) pick up dark gloved-hand grime and worn satin grip patina.
        if (brightEnamel) {
            float handSoil = clamp(.28 + .42 * macroMottle.x + .25 * chipFine.x + .35 * crevice, 0., 1.);
            base *= mix(vec3(1.), vec3(.66, .63, .56), .38 * handSoil);
            rough = clamp(rough - .09 * (1. - handSoil) + .14 * handSoil, .22, .78);
        }
    } else if (material == LEATHER) {
        // Glare-shield coaming leather pad: sun-baked pebble grain, subtle
        // directional stress creases, and worn warm-brown scuffing on crown.
        float crownSun = smoothstep(.15, .75, localN.z);
        if (stepM < .004) {
            float keepL = exp2(-2.3732 * (760. * stepM) * (760. * stepM));
            vec3 l1 = microNoiseGrad(uv * 760.);
            float lSc = microScratchIso(uv, .022, .00014, stepM, .24).x;
            float flex = smoothstep(.60, .98, -sin(uv.x * 290. + 2.2 * macroMottle.x)) * keepL;
            vec2 lSlope = l1.yz * (.038 * keepL);
            vec3 lObj = (an.x >= an.y && an.x >= an.z) ? vec3(0., lSlope.x, lSlope.y)
                      : (an.y >= an.z) ? vec3(lSlope.y, 0., lSlope.x)
                      : vec3(lSlope.x, lSlope.y, 0.);
            lObj -= localN * dot(localN, lObj);
            n = normalize(n + bodyAxes() * lObj);
            base = mix(base, vec3(.058, .044, .033),
                       clamp(.28 * flex + .30 * lSc + .22 * crownSun * smoothstep(.1, .7, macroMottle.x), 0., .65));
            rough = clamp(rough + .12 * lSc + .08 * flex - .06 * crownSun, .34, .88);
        }
    } else if (material == ROCKER || material == DARK) {
        // Moulded Bakelite switches, control stick head, and black rubber grips:
        // finger-oil gloss burnishing on high points and fine handling scuffs.
        float rub = smoothstep(-.2, .55, macroMottle.x + .4 * chipFine.x);
        rough = clamp(rough - .085 * rub + .075 * crevice, .18, .85);
        if (stepM < .0025) {
            float keepR = exp2(-2.3732 * (880. * stepM) * (880. * stepM));
            vec3 rg = microNoiseGrad(uv * 880.);
            float rSc = microScratchIso(uv, .018, .00013, stepM, .24).x;
            base += vec3(.012, .011, .010) * rSc + vec3(.004) * max(0., -rg.x) * keepR * crevice;
            rough = clamp(rough + .12 * rSc, .18, .88);
        }
    }

    // Three-stage edge wear: burnished enamel -> zinc-chromate/grey primer ->
    // scratched bare aluminium alloy, plus crevice dust & smudge contrast.
    float polish=clamp(.19+(coat.r-1.)*4.+.24*chipFine.x,0.,1.);
    float chipNoise = smoothstep(.14, .68, polish + .22 * macroMottle.x);
    float worn = clamp(edge * (.05 + .95 * chipNoise) + .62 * scratchWear, 0., 1.);
    float primer = smoothstep(.14, .44, worn) * (1. - smoothstep(.52, .80, worn));
    float exposed = smoothstep(.42, .82, worn);
    base*=mix(vec3(1),coat,grip?.64:1.);
    if (painted) {
        vec3 primerCol = (material == SEAT_FRAME || id == 3) ? vec3(.21, .22, .125) : vec3(.19, .20, .195);
        base = mix(base, primerCol, primer * .82);
        rough = mix(rough, .62, primer * .70);
    }
    vec3 bareMetal = vec3(.315, .302, .275) * (1. + .16 * chipFine.x);
    base=mix(base,bareMetal,exposed);
    rough=mix(rough,.265,exposed);
    metal=mix(metal,.89,exposed);

    // Subtle trapped ochre-grey dust in recessed crevices & finger-oil roughness variation.
    float dustPatch = smoothstep(-.35, .55, macroMottle.x + .45 * chipFine.x);
    base = mix(base, vec3(.068, .064, .054), crevice * dustPatch * .26 * (1. - metal));
    rough = clamp(rough + .14 * crevice * dustPatch + .055 * macroMottle.x * (1. - exposed), .16, .93);
}

// Local opening toward the canopy, plus the pilot occultation missing
// from the exterior probe. The unlit part receives a diffuse cabin bounce.
float reflectionAccess(vec3 reflected, float rough) {
    vec3 ray=transpose(bodyAxes())*reflected;
    float edge=(1.11-localPos.z)*2.;
    float blur=.12+.8*rough*rough;
    float sky=smoothstep(edge-blur,edge+blur,ray.z);
    vec3 pilot=vec3(0.,-.18,1.51)-localPos;
    float forward=dot(pilot,ray);
    vec3 miss=pilot-forward*ray;
    float diameter=length(miss);
    float clear=smoothstep(.081-.19*blur,.156+.19*blur,diameter);
    return sky*mix(1.,clear,smoothstep(.08,.27,forward));
}
