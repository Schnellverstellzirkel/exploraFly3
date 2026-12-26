// Quarter-voxel distance to the trilinear support of the condensate.
// Interpolating a 1-Lipschitz distance adds at most sqrt(3)/2 voxels
// of error by Jensen. Subtract one voxel to include subtexel rounding.
float cloudStep(vec4 sampleValue) {
    return sampleValue.b*4080.-64.;
}
