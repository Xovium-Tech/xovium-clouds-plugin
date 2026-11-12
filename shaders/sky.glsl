#version 330 core
in vec2 uv;
out vec4 color;
uniform mat3 basis;
uniform float farDepth;
void main() {
    vec3 dir = normalize(basis*vec3(uv*2.0-1.0,1.0));
    float sun = max(0.,dot(dir, normalize(vec3(.5,-.2,.9))));
    float altitude = clamp(dir.z,0.,1.);
    vec3 sky = mix(vec3(.545,.716,.92),vec3(.014,.104,.365),pow(altitude,.4)*smoothstep(0.,.04,altitude));
    sky = mix(sky,vec3(.08,.205,.29),smoothstep(.0,.68,-dir.z));
    sky += vec3(1.,.86,.68)*(.19*pow(sun,6.)+.55*pow(sun,230.)+1.6*smoothstep(.99991,.99998,sun));
    color = vec4(sky, 1.);
    gl_FragDepth = farDepth;
}
