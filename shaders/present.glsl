#ifndef FLY_PRESENT_GLSL
#define FLY_PRESENT_GLSL
// Rgba8 in SPIR-V only matches an RGBA8 view. For BGRA surfaces the
// optional native shader lets the view perform channel conversion.
#ifdef FLY_NATIVE_BGRA
#extension GL_EXT_shader_image_load_formatted : require
#define DISPLAY_IMAGE(slot) layout(binding=slot)
#else
#define DISPLAY_IMAGE(slot) layout(binding=slot,rgba8)
#endif
#endif
