uniform sampler2D u_TextureMap;
uniform vec2      u_InvTexRes;
uniform vec4      u_Color;

varying vec2      var_TexCoords;

void main()
{
    /*
     * Depth-independent screen-space diffuse prefilter.
     * A normalized 3x3 Gaussian uses the complete scene: dark, mid and bright
     * pixels all contribute. The downsample pyramid below extends the blur
     * radius without sampling depth or normals.
     */
    vec2 d = u_InvTexRes;

    vec3 c = texture2D(u_TextureMap, var_TexCoords).rgb * 4.0;
    c += texture2D(u_TextureMap, var_TexCoords + vec2(-d.x,  0.0)).rgb * 2.0;
    c += texture2D(u_TextureMap, var_TexCoords + vec2( d.x,  0.0)).rgb * 2.0;
    c += texture2D(u_TextureMap, var_TexCoords + vec2( 0.0, -d.y)).rgb * 2.0;
    c += texture2D(u_TextureMap, var_TexCoords + vec2( 0.0,  d.y)).rgb * 2.0;
    c += texture2D(u_TextureMap, var_TexCoords + vec2(-d.x, -d.y)).rgb;
    c += texture2D(u_TextureMap, var_TexCoords + vec2( d.x, -d.y)).rgb;
    c += texture2D(u_TextureMap, var_TexCoords + vec2(-d.x,  d.y)).rgb;
    c += texture2D(u_TextureMap, var_TexCoords + vec2( d.x,  d.y)).rgb;

    /* Keep alpha useful for the ONE / ONE_MINUS_SRC_ALPHA blend path. */
    gl_FragColor = vec4(c * (1.0 / 16.0), 1.0) * u_Color;
}
