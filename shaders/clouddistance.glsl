// Signed byte in the final field. Wet support occupies 0–32, dry
// distance uses the remaining quarter-voxel codes. Saturating the
// longest steps at 3568 m can only shorten an empty-space skip.
const float cloudDistanceZero=32./255.;

// Let D be distance to the trilinear support, P a lattice vertex
// sampled with interpolation weights, and q the support point nearest
// to the query p. Then mean(D(P))² <= mean(|P-q|²), which is at most
// D(p)² + 3*64²/4. The extra 9 m covers subtexel rounding.
float cloudStepSquared(vec4 sampleValue) {
    float d=max(0.,(sampleValue.b-cloudDistanceZero)*4080.-9.);
    return d*d-3072.;
}
