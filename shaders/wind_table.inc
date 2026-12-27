// Bearing limits, signed normalized decode and grid shared with the CPU sampler.
const int paneColumns = 80;
const int paneRows = 40;
const vec4 paneBounds = vec4(-.65, -.565, 1.088, .363);
const vec4 paneBias = vec4(-4., -1., 2., 2.7);
const vec4 paneRange = vec4(6.5, 2.5, 2.25, 2.25);
