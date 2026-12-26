// Matches fly::PageEye in engine/visibility.hpp. Each page spans 128 m.
// Subtract the eye's bin while the complete indices are still integers.
struct PageEye { ivec2 index; vec2 residual; };

vec2 pageRelative(ivec2 page, uint xy, PageEye eye) {
    ivec2 code = ivec2(xy & 65535u, xy >> 16);
    ivec2 delta = page * 65536 + code - eye.index;
    return vec2(delta) * (1. / 512.) + eye.residual;
}
