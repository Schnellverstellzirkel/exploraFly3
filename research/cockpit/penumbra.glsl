// Vertex approximation of the two incident shadow profile parameters.
// Retain unclipped height and radius until the fragment.
vec2 penumbra(vec3 rel) {
    vec2 cell=gridPoint(grid,rel.xy);
    float z=grid.eye.z+rel.z;
    vec2 centre=gridPoint(grid,craft.origin.xy);
    vec2 upper=vec2(textureSize(occlusion,0))-3.;
    if(all(greaterThanEqual(centre,vec2(2.)))&&all(lessThanEqual(centre,upper))) {
        vec3 e=envelopeAt(occlusion,cell);
        return vec2(z-e.y,e.z);
    }
    return vec2(airLight(occlusion,cell,z),0.);
}
