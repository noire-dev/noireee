uniform vec3 u_SkyTopColor;
uniform vec3 u_SkyBottomColor;
uniform float u_SkyFadeBias;
uniform float u_SkyBrightness;
uniform float u_SunSize;
uniform vec3 u_SunColor;
uniform vec3 u_SunDirection;

// volumetric clouds: two finished sky maps, cross-faded while the next one is built
uniform sampler2D u_CloudMapPrev;
uniform sampler2D u_CloudMap;
uniform float u_CloudBlend;
uniform int u_CloudsEnabled;
uniform vec3 u_CloudColor;
uniform float u_CloudExposure;
uniform float u_CloudHorizonFade;

varying vec3 var_SkyDirection;

void main() {
    vec3 dir = normalize(var_SkyDirection);
    float h = clamp(dir.z, 0.0, 1.0);
    float bias = clamp(u_SkyFadeBias, 0.05, 8.0);
    float a = pow(h, bias);
    float b = pow(1.0 - h, bias);
    float gradient = a / max(a + b, 0.00001);
    vec3 color = mix(u_SkyBottomColor, u_SkyTopColor, gradient);

    vec3 sunDir = normalize(u_SunDirection);
    float sunDot = clamp(dot(dir, sunDir), -1.0, 1.0);

    if (u_SunSize > 0.0) {
        float outerSun = cos(radians(clamp(u_SunSize, 0.001, 90.0)));
        float innerSun = cos(radians(clamp(u_SunSize * 0.80, 0.001, 90.0)));
        float sunMask = smoothstep(outerSun, innerSun, sunDot);
        color = mix(color, u_SunColor, sunMask);
    }

    color *= u_SkyBrightness;

    if (u_CloudsEnabled != 0 && dir.z > -0.02) {
        // hemi-octahedral lookup, same mapping as clouds_fp.glsl
        vec3 d = vec3(dir.xy, max(dir.z, 0.0));
        vec2 p = d.xy / max(abs(d.x) + abs(d.y) + d.z, 0.00001);
        vec2 uv = vec2(p.x + p.y, p.x - p.y) * 0.5 + 0.5;

        vec4 cloud = mix(texture2D(u_CloudMapPrev, uv), texture2D(u_CloudMap, uv), u_CloudBlend);
        if (cloud.a > 0.001) {
            // exposure + filmic tone mapping + gamma of the original compositor
            vec3 c = max(cloud.rgb / cloud.a, 0.0) * u_CloudExposure;
            c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
            c = pow(c, vec3(1.0 / 2.2)) * u_CloudColor;

            float fade = smoothstep(-0.02, max(u_CloudHorizonFade, -0.019), dir.z);
            color = mix(color, c, clamp(cloud.a, 0.0, 1.0) * fade);
        }
    }

    gl_FragColor = vec4(color, 1.0);
}
