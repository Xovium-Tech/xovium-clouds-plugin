#version 330 core
in vec2 uv;
out vec4 color;
uniform sampler2D clouds;
uniform vec2 used;
uniform mat3 basis;
uniform vec3 depthParams;
void main() {
    vec2 texels = vec2(textureSize(clouds, 0));
    vec2 limit = used - .5/texels;
    vec2 p = uv*used;
    vec2 k = .53/texels;
    vec4 c = .25*(texture(clouds,min(p+k,limit))+texture(clouds,min(p-k,limit))
                 +texture(clouds,min(p+vec2(k.x,-k.y),limit))
                 +texture(clouds,min(p+vec2(-k.x,k.y),limit)));
    if (c.a < .001) discard;
    vec3 view = basis*vec3(uv*2.0-1.0,1.0);
    vec3 ray = normalize(view);
    float d = c.z / c.a;
    float z = max(depthParams.x,d/length(view));
    // Hardware depth test handles solid foregrounds at full resolution,
    // including multisampling. Never write into the simulator's depth buffer.
    gl_FragDepth = clamp(depthParams.y + depthParams.z/z,0.,1.);
    float sun = max(0.,dot(ray, normalize(vec3(.5,-.2,.9))));
    vec3 shadow = vec3(.166,.225,.324)*c.a + vec3(.20,.24,.29)*c.y;
    vec3 lit = shadow + vec3(.74,.67,.55)*c.x*(1.+.60*pow(sun,12.));
    float haze = 1.-exp(-.000116*d);
    vec3 horizon = mix(vec3(.565,.735,.91),vec3(.85,.89,.94),pow(sun,5.));
    color = vec4(mix(lit,c.a*horizon,haze), c.a);
}
