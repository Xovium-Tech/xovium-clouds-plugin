#version 330 core
in vec2 uv;
// X and Y carry integrated daylight and ambient light, Z carries the
// opacity-weighted distance, W carries coverage. All are premultiplied.
out vec4 result;
uniform sampler3D field;
uniform sampler3D detail;
uniform mat3 basis;
uniform vec3 origin;
uniform float height;
uniform float rangeMetres;
uniform float density;
uniform int samples;
void main() {
    result = vec4(0);
    vec3 ray = normalize(basis * vec3(uv*2.0-1.0, 1.0));
    float dz = abs(ray.z) < 1e-6 ? 1e-6 : ray.z;
    vec2 ends = (vec2(0, height) - origin.z) / dz;
    float start = max(0.0, min(ends.x, ends.y));
    float stop = min(rangeMetres, max(ends.x, ends.y));
    if (stop <= start) return;

    // A shuffled 2x2 stratification suppresses banding at the horizon
    // without a history buffer or flicker from frame-dependent noise.
    uvec2 pix = uvec2(gl_FragCoord.xy);
    uint seed = (pix.x >> 1) * 0x9e3779b9u + (pix.y >> 1) * 0x85ebca6bu;
    seed = (seed ^ (seed >> 16)) * 0x7feb352du;
    float jitter = fract(float(seed & 65535u) / 65536.0 + .5*float(pix.x & 1u) + .25*float(pix.y & 1u));
    float span = stop - start;
    // Near-horizontal rays take shorter steps close to the aircraft.
    float curve = .87 * smoothstep(450.0, 2900.0, span);
    float t = start;
    float transmission = 1.0;
    for (int i=1; i<=samples; ++i) {
        float u = float(i) / float(samples);
        float next = start + span * mix(u, u*u, curve);
        float dt = next - t;
        float d = t + dt*jitter;
        t = next;
        vec3 p = origin + ray*d;
        vec3 q = p / vec3(4800.0,4800.0,height);
        vec2 f = textureLod(field, q, 0).rg;
        if (f.r < .02) continue;
        float curl = textureLod(detail, p/288.0, 0).r - .5;
        float wisps = textureLod(detail, p/96.0, 0).r - .5;
        float rho = smoothstep(.18,.95,f.r + curl*.97 + wisps*.44);
        rho *= 1.0 - smoothstep(rangeMetres*.75, rangeMetres, d);
        float a = (1.0 - exp(-rho*density*dt)) * transmission;
        // Darken the lee side of small lobes without a second ray march.
        float shelter = textureLod(field, q + vec3(.005,-.002,.097), 0).r;
        float light = f.g * clamp(1.08-.32*shelter-.32*curl-.14*wisps, .4, 1.12);
        result += a * vec4(light, q.z, d, 1.0);
        transmission -= a;
        if (transmission < .012) break;
    }
}
