// Shared by the half-resolution gather setup and the full-resolution composite.
float signedCoC(float rawDepth,ivec2 pixel) {
    float z=abs(rawDepth);
    if(dofLens.y<=0.||z<1e-4)return 0.;
    float d=z>=64960.?0.:1./max(.08,z);
    if(dofTone.y>=0.)return clamp(dofLens.y*(dofLens.x-d),-dofLens.z,dofLens.z);

    // Direct view. The eye can turn independently of the camera. Preserve
    // only defocus above the retinal discrimination threshold, allowing an
    // untracked glance to land anywhere on the display. Sprague et al.,
    // Fig. 13, fit at 5 mm. Stop at the last measured eccentricity.
    vec2 p=vec2(pixel)+.5-.5*vec2(dofGrid.xy);
    float r2=dot(p,p);
    d*=inversesqrt(1.+r2*observer.x*observer.x);
    float eccentricity=min(8.,sqrt(r2)*observer.y);
    float threshold=observer.z*(.628+.126*eccentricity);
    float disc=dofLens.y*(dofLens.x-d);
    return sign(disc)*clamp(abs(disc)-threshold,0.,dofLens.z);
}
