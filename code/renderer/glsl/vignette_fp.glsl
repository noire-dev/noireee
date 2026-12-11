uniform sampler2D u_TextureMap;
uniform vec4 u_EffectParams2;    // vignette intensity, radius, softness, aspect
uniform vec4 u_EffectSrcBounds;
varying vec2 var_TexCoords;

void main()
{
    vec2 extent = max(u_EffectSrcBounds.zw - u_EffectSrcBounds.xy, vec2(0.00001));
    vec2 localUV = clamp((var_TexCoords - u_EffectSrcBounds.xy) / extent, vec2(0.0), vec2(1.0));
    vec2 p = (localUV - vec2(0.5)) * 2.0;
    float aspect = max(u_EffectParams2.w, 0.1);
    vec2 vignetteP = p * vec2(aspect, 1.0);
    float cornerRadius = length(vec2(aspect, 1.0));
    float radial = length(vignetteP) / max(cornerRadius, 0.0001);
    float vignette = smoothstep(u_EffectParams2.y,
                                u_EffectParams2.y + max(u_EffectParams2.z, 0.001),
                                radial);
    vec4 sourceColor = texture2D(u_TextureMap, var_TexCoords);
    sourceColor.rgb *= 1.0 - clamp(u_EffectParams2.x, 0.0, 1.0) * vignette;
    gl_FragColor = sourceColor;
}
