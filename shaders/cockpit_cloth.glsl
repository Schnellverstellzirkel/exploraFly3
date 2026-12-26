// Shared thread-local cloth fuzz state for seat/cockpit fabrics (0 = clean).
float cockpitClothFuzz = 0.;

// Single-cell isotropically rotated, organically curved stray cotton filament.
// Uses a full 360-degree hashed angle and S/C curl per cell so stray wisps
// look like authentic curled cotton hairs rather than aligned dashes.
// Returns vec4(lit fiber coverage, offset micro-shadow, slope.x, slope.y).
vec4 clothFilamentIso(vec2 p, float cellSize, float radius, float px, float density, vec2 seedOff) {
    vec2 u = (p + seedOff) / cellSize;
    vec2 id = floor(u);
    vec2 f = fract(u) - .5;
    vec4 r = microHash4(id);
    if (r.w > density) return vec4(0.);
    float ang = 6.2831853 * r.x;
    float ca = cos(ang), sa = sin(ang);
    vec2 jitter = (r.yz - .5) * .26;
    vec2 fl = mat2(ca, sa, -sa, ca) * (f - jitter);
    float span = mix(.12, .30, fract(r.x * 13.7));
    float ay = abs(fl.y);
    if (ay >= span) return vec4(0.);
    // Authentic S/C-curved cotton hair profile.
    float c2 = (fract(r.y * 19.3) - .5) * 2.4;
    float c3 = (fract(r.z * 29.1) - .5) * 4.5;
    float cx = fl.y * fl.y * (c2 + c3 * fl.y);
    float dist = (fl.x - cx) * cellSize;
    float w = max(px, 1.e-6);
    float env = smoothstep(span, span * .22, ay);
    float fib = clamp((radius + .5 * w - abs(dist)) / w, 0., min(1., 2. * radius / w)) * env;
    float shDist = dist - 1.6 * radius;
    float sh = clamp((1.15 * radius + .5 * w - abs(shDist)) / w, 0.,
                     min(1., 2.3 * radius / w)) * env * (1. - fib);
    float side = clamp(dist / max(radius + .5 * w, 1.e-5), -1., 1.);
    vec2 g = vec2(ca, sa) * (-side * fib);
    return vec4(fib * (.55 + .45 * fract(r.y * 11.3)), sh * .34, g.x, g.y);
}

// Millimetre-scale curly stray cotton hairs, frayed seam/selvedge loose
// threads, and tiny worn-seam snags. Sparse & fine on flat cloth, richer
// along worn seams, pocket mouths, and webbing selvedges.
float clothStrayFibers(vec2 p, float px, float edgeProx,
                       out float shadow, out float fuzzBoost, out vec2 slope) {
    shadow = 0.;
    slope = vec2(0.);
    fuzzBoost = .28 * edgeProx;
    if (px > .0014) return 0.;
    // Layer 1: very fine, sparse curly surface lint (~0.048 mm radius, 5.8 mm cell).
    vec4 f1 = clothFilamentIso(p, .0058, .000048, px, .14 + .32 * edgeProx, vec2(0.));
    // Layer 2: frayed seam & webbing-border loose thread wisps (~0.072 mm, concentrated at edges).
    vec4 f2 = vec4(0.);
    if (edgeProx > .08) {
        f2 = clothFilamentIso(p, .0042, .000072, px, .08 + .58 * edgeProx, vec2(.019, -.027));
    }
    // Occasional tiny pulled-yarn snag / micro-nick right along worn seams & pockets.
    float snagShadow = 0.;
    if (edgeProx > .22 && px < .00075) {
        vec2 su = p / .016;
        vec2 sid = floor(su), sf = fract(su) - .5;
        vec4 sr = microHash4(sid + vec2(41., 17.));
        if (sr.w < .12 + .22 * edgeProx) {
            vec2 sp = (sf - (sr.xy - .5) * .42) * .016;
            float dSnag = length(sp * vec2(1.3, .8));
            float w = max(px, 1.e-6);
            snagShadow = clamp((.00038 + .5 * w - dSnag) / w, 0., min(1., .00076 / w)) * .52;
            float dLoop = abs(length(sp - vec2(.00052, .00028)) - .00042);
            float loopCov = clamp((.000085 + .5 * w - dLoop) / w, 0., min(1., .00017 / w));
            f2.x = max(f2.x, loopCov * .85);
        }
    }
    float cov = clamp(f1.x + f2.x, 0., 1.);
    shadow = clamp(f1.y + f2.y + snagShadow, 0., .60);
    slope = (f1.zw + f2.zw) * .18;
    fuzzBoost = clamp(fuzzBoost + 1.15 * cov + .34 * edgeProx, 0., 1.45);
    return cov;
}

// Natural anisotropic cotton yarn slubbing (breaking up periodic digital
// weaves) plus localized fuzzy micro-pilling & abraded lint nap on wear zones.
float clothSlubAndPill(vec2 p, vec2 px, float wearZone, out float pillMask, out vec2 slope) {
    float pmax = max(px.x, px.y);
    float keepWarp = exp2(-2.3732 * (760. * px.x) * (760. * px.x));
    float keepWeft = exp2(-2.3732 * (680. * px.y) * (680. * px.y));
    vec3 slubW = microNoiseGrad(vec2(p.x * 760., p.y * 28.));
    vec3 slubF = microNoiseGrad(vec2(p.x * 33., p.y * 680.) + vec2(7.3, -4.1));
    float slub = .078 * slubW.x * keepWarp + .068 * slubF.x * keepWeft;
    slope = vec2(.024 * slubW.y * keepWarp, .022 * slubF.z * keepWeft);
    pillMask = 0.;
    if (pmax < .0015 && wearZone > .05) {
        float keepP = exp2(-2.3732 * (1250. * pmax) * (1250. * pmax));
        vec3 pn = microNoiseGrad(p * 1250. + vec2(-13.1, 8.7));
        vec3 cl = microNoiseGrad(p * 110. + vec2(4.2, -9.5));
        float cluster = smoothstep(.08, .68, cl.x + .38 * wearZone);
        pillMask = smoothstep(.46, .90, pn.x) * cluster * wearZone * keepP;
        slope += pn.yz * (.052 * pillMask);
    }
    return slub;
}

// Energy-conserving grazing microfiber sheen tint (Estevez & Kulla 2017 +
// Zeltner et al. 2022). Worn/frayed cotton fibers scatter paler desaturated
// grazing halos than the underlying dyed fabric.
vec3 clothFuzzTint(vec3 base, float fuzzExtra) {
    vec3 root = sqrt(max(base, vec3(0.)));
    float luma = dot(root, vec3(.299, .587, .114));
    vec3 paleFiber = mix(root, vec3(luma * 1.18 + .045), .48);
    vec3 tint = mix(.14 * root, .28 * paleFiber, clamp(fuzzExtra * .65, 0., 1.));
    return min(tint, vec3(.52));
}

// Buff and olive webbing use woven fibres. Fade each thread family at
// its own projected sampling limit. Ties wrapped around different axes
// retain continuous body-space phases.
vec3 webbing(int code,vec3 tint,vec3 p,vec3 footprint,vec3 normalBody) {
    vec3 rate=vec3(835.,746.,787.);
    vec3 thread=cos((2.*pi)*rate*p)*(1.-smoothstep(vec3(.26),vec3(.52),rate*footprint));
    vec3 weave=thread.yzx*thread.zxy;
    vec3 an = abs(normalBody);
    vec2 uv = (an.x >= an.y && an.x >= an.z) ? p.yz
            : (an.y >= an.z) ? p.zx : p.xy;
    vec2 px2 = (an.x >= an.y && an.x >= an.z) ? footprint.yz
             : (an.y >= an.z) ? footprint.zx : footprint.xy;
    float pmax = max(px2.x, px2.y);
    float pill = 0., fSh = 0., fuzz = 0.;
    vec2 slSlope, fibSlope;
    float slub = clothSlubAndPill(uv, px2, .45, pill, slSlope);
    float fib = clothStrayFibers(uv, pmax, .35, fSh, fuzz, fibSlope);
    float soil = microNoiseGrad(uv * 28. + float(code)).x;
    cockpitClothFuzz = clamp(fuzz + .45 * pill, 0., 1.2);
    vec3 col = tint * (1. + (code == 13 ? .129 : .112) * dot(normalBody * normalBody, weave)
                       + slub + .10 * soil);
    col *= 1. - .28 * fSh;
    // Cloth-matched slightly paler cotton fibers (catch sunlight mainly via grazing sheen).
    vec3 fiberTint = col * 1.28 + vec3(.018, .017, .014);
    col = mix(col, fiberTint, clamp(.48 * fib + .24 * pill, 0., .62));
    return col;
}

// Sine-squared Charlie distribution with Neubelt visibility. For the
// chosen exponent the normalized D is 2(1-NoH²)/pi.
float fibreLobe(vec3 n,vec3 v,float nv,float nl) {
    vec3 h=v+sun.xyz;
    float nh=max(0.,dot(n,h));
    float sin2=1.-clamp(nh*nh/max(dot(h,h),1.e-10),0.,1.);
    return (.5/pi)*sin2/max(nv+nl-nv*nl,.0001);
}

// Hemispherical directional reflectance of exactly the lobe above for
// uniform incident radiance. See research/cockpit/cloth.py for the
// analytic integral and the bounded-domain rational approximation.
float fibreIntegral(float nv) {
    float x=sqrt(nv);
    float num=.75+x*(3.680772+x*(-3.570997-.177398*x));
    float den=1.+x*(5.009284+2.179239*x);
    return num/den;
}
