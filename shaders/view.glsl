// Inputs in metres relative to the eye. Do not subtract absolute float positions.
struct Lens { vec4 right; vec4 forward; vec4 up; vec4 offset; };

vec3 viewRay(Lens lens, vec2 ndc) {
    ndc+=lens.offset.xy;
    return normalize(lens.forward.xyz + lens.right.xyz * (ndc.x * lens.right.w)
                                      - lens.up.xyz * (ndc.y * lens.up.w));
}

vec4 project(Lens lens, vec3 relative) {
    vec4 clip=vec4(dot(lens.right.xyz, relative) / lens.right.w,
               -dot(lens.up.xyz, relative) / lens.up.w,
                lens.forward.w, dot(lens.forward.xyz, relative));
    clip.xy-=lens.offset.xy*clip.w;
    return clip;
}
