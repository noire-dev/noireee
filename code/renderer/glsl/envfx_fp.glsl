// Screen space passes of tr_clouds.c / tr_env.c, one variant per define:
//  ENV_COMPOSITE  clouds (low resolution) over the scene, depth aware upsample
//  ENV_SUNMASK    dims the sun-rays buffer behind clouds
//  ENV_SKYSHADOW  sun + cloud shadows and day tint on the 3D skybox mini world
//  ENV_WET        rain: darkens exposed surfaces (multiply)
//  ENV_WET_ADD    rain: cubemap reflections on exposed surfaces (add)
//  ENV_OVERLAY    rain: streaks on the screen

varying vec2 var_Tex;
varying vec3 var_ViewDir;   // forward component is 1, so position = origin + dir * linear depth

uniform sampler2D u_Clouds;
uniform sampler2D u_SceneDepth;
uniform vec4 u_DepthRect;   // viewport inside the depth texture
uniform vec2 u_Proj;        // projectionMatrix[10], [14]
uniform vec3 u_ViewOrigin;
uniform float u_Time;

#if defined(ENV_COMPOSITE) || defined(ENV_SKYSHADOW) || defined(ENV_WET) || defined(ENV_WET_ADD)
float sceneDepth(vec2 uv)
{
	return textureLod(u_SceneDepth, u_DepthRect.xy + uv * u_DepthRect.zw, 0.0).r;
}

float linearDepth(float d)
{
	return u_Proj.y / (2.0 * d - 1.0 + u_Proj.x);
}
#endif

#if defined(ENV_COMPOSITE)

uniform sampler2D u_SkyDepth;
uniform vec4 u_SkyProj;     // mini world projection, z = scale, w = present
uniform vec2 u_LowSize;
uniform vec3 u_CloudColor;
uniform float u_CloudExposure;

// 1 / distance: 0 for the open sky, so sky and geometry never mix
float inverseDistance(vec2 uv)
{
	float d = sceneDepth(uv);
	if (d < 0.999999) return 1.0 / linearDepth(d);

	if (u_SkyProj.w > 0.5)
	{
		float s = textureLod(u_SkyDepth, u_DepthRect.xy + uv * u_DepthRect.zw, 0.0).r;
		if (s < 0.999999) return (2.0 * s - 1.0 + u_SkyProj.x) / (u_SkyProj.y * u_SkyProj.z);
	}
	return 0.0;
}

void main()
{
	float full = inverseDistance(var_Tex);
	vec2 low = var_Tex * u_LowSize - 0.5;
	ivec2 base = ivec2(floor(low));
	vec2 f = fract(low);
	ivec2 last = ivec2(u_LowSize) - 1;

	vec4 sum = vec4(0.0);
	float total = 0.0;

	for (int i = 0; i < 4; i++)
	{
		ivec2 offset = ivec2(i & 1, i >> 1);
		ivec2 texel = clamp(base + offset, ivec2(0), last);
		vec2 bilinear = mix(vec2(1.0) - f, f, vec2(offset));

		// the depth the ray of this texel was stopped at
		float other = inverseDistance((vec2(texel) + 0.5) / u_LowSize);
		float difference = abs(full - other) / max(full, 0.000001);
		float weight = (bilinear.x * bilinear.y + 0.001) / (0.01 + difference);

		sum += texelFetch(u_Clouds, texel, 0) * weight;
		total += weight;
	}

	vec4 cloud = sum / total;
	if (cloud.a < 0.002) discard;

	// exposure + filmic tone mapping + gamma of the original compositor
	vec3 c = max(cloud.rgb / cloud.a, 0.0) * u_CloudExposure;
	c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
	c = pow(c, vec3(1.0 / 2.2)) * u_CloudColor;

	float a = clamp(cloud.a, 0.0, 1.0);
	gl_FragColor = vec4(c * a, a);
}

#elif defined(ENV_SUNMASK)

uniform float u_CloudThreshold;

void main()
{
	float open = 1.0 - smoothstep(0.0, u_CloudThreshold, texture2D(u_Clouds, var_Tex).a);
	gl_FragColor = vec4(open, open, open, 1.0);
}

#elif defined(ENV_SKYSHADOW)

uniform sampler2DShadow u_MiniShadow;
uniform mat4 u_MiniShadowMvp;
uniform float u_ShadowStrength;
uniform vec3 u_LightDir;
uniform vec3 u_Tint;
uniform vec3 u_MainOrigin;      // player
uniform float u_SkyScale;       // world units per mini world unit
uniform sampler2D u_CloudShadowMap;
uniform vec4 u_CloudShadowArea; // xy = center, z = 1 / near size, w = strength
uniform vec4 u_CloudShadowFar;  // xy = far center, z = 1 / far size (0 = none), w = texel
uniform vec4 u_CloudShadowSun;  // xyz = sun direction, w = height of the plane

float cloudShadow(vec3 pos)
{
	vec3 sun = u_CloudShadowSun.xyz;
	vec2 p = pos.xy + sun.xy * ((u_CloudShadowSun.w - pos.z) / max(sun.z, 0.05));
	vec2 uv = (p - u_CloudShadowArea.xy) * u_CloudShadowArea.z + 0.5;
	float half_ = 0.0;
	float fade = u_CloudShadowArea.w * smoothstep(0.02, 0.12, sun.z);

	if (max(abs(uv.x - 0.5), abs(uv.y - 0.5)) > 0.49)
	{
		if (u_CloudShadowFar.z <= 0.0) return 1.0;
		uv = (p - u_CloudShadowFar.xy) * u_CloudShadowFar.z + 0.5;
		half_ = 0.5;
		fade *= 1.0 - smoothstep(0.85, 1.0, max(abs(uv.x - 0.5), abs(uv.y - 0.5)) * 2.0);
	}
	uv.x = clamp(uv.x, u_CloudShadowFar.w, 1.0 - u_CloudShadowFar.w) * 0.5 + half_;
	return mix(1.0, textureLod(u_CloudShadowMap, uv, 0.0).r, fade);
}

void main()
{
	float d = sceneDepth(var_Tex);
	if (d >= 0.999999) discard;

	float z = linearDepth(d);
	vec3 pos = u_ViewOrigin + var_ViewDir * z;
	vec3 n = normalize(cross(dFdx(pos), dFdy(pos)));
	if (dot(n, var_ViewDir) > 0.0) n = -n;

	float facing = smoothstep(0.0, 0.3, dot(n, u_LightDir));
	float sun = 1.0;

	vec4 sp = u_MiniShadowMvp * vec4(pos + n * 1.5, 1.0);
	vec3 st = sp.xyz / sp.w * 0.5 + 0.5;
	if (u_ShadowStrength > 0.0 && all(greaterThan(st, vec3(0.0))) && all(lessThan(st, vec3(1.0))))
	{
		vec2 texel = 1.0 / vec2(textureSize(u_MiniShadow, 0));
		sun = 0.0;
		for (int i = 0; i < 4; i++)
		{
			vec2 o = (vec2(float(i & 1), float(i >> 1)) - 0.5) * texel * 1.5;
			sun += 0.25 * texture(u_MiniShadow, vec3(st.xy + o, st.z - 0.0015));
		}
	}

	float light = 1.0 - u_ShadowStrength * (1.0 - sun) * facing;

	// the mini world stands for places u_SkyScale times farther from its camera
	vec3 world = u_MainOrigin + (pos - u_ViewOrigin) * u_SkyScale;
	if (u_CloudShadowArea.w > 0.0)
		light *= 1.0 - (1.0 - cloudShadow(world)) * mix(0.6, 1.0, facing) * 0.6;

	gl_FragColor = vec4(u_Tint * light, 1.0);
}

#else

// ---------------------------------------------------------------- rain
uniform sampler2DShadow u_RainDepth;  // seen strictly from above
uniform mat4 u_RainMvp;
uniform float u_Wetness;

float hash12(vec2 p)
{
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

// 1 = open to the sky
float exposure(vec3 pos)
{
	vec4 rp = u_RainMvp * vec4(pos, 1.0);
	vec3 st = rp.xyz / rp.w * 0.5 + 0.5;
	float edge = max(abs(st.x - 0.5), abs(st.y - 0.5)) * 2.0;
	if (edge >= 1.0) return 0.0;

	vec2 texel = 1.0 / vec2(textureSize(u_RainDepth, 0));
	float open = 0.0;
	for (int i = 0; i < 4; i++)
	{
		vec2 o = (vec2(float(i & 1), float(i >> 1)) - 0.5) * texel * 2.0;
		open += 0.25 * texture(u_RainDepth, vec3(st.xy + o, st.z - 0.001));
	}
	return open * (1.0 - smoothstep(0.85, 1.0, edge));
}

#if defined(ENV_OVERLAY)

uniform float u_Strength;
uniform float u_Aspect;

void main()
{
	// no streaks when the player is under a roof
	float open = exposure(u_ViewOrigin);
	if (open <= 0.0) discard;

	float rain = 0.0;
	for (int layer = 0; layer < 3; layer++)
	{
		float l = float(layer);
		vec2 p = vec2((var_Tex.x * u_Aspect + var_Tex.y * 0.08) * (60.0 + l * 45.0), var_Tex.y * (2.0 + l * 1.3));
		float column = floor(p.x);
		float h = hash12(vec2(column, l));
		float y = fract(p.y + u_Time * (2.2 + l * 0.5 + h) + h * 17.0);
		float thin = 1.0 - smoothstep(0.0, 0.18, abs(fract(p.x) - 0.5));
		float streak = smoothstep(0.0, 0.05, y) * (1.0 - smoothstep(0.05, 0.3, y));
		rain += thin * streak * step(0.55, h) * (0.5 - l * 0.12);
	}

	gl_FragColor = vec4(vec3(0.72, 0.77, 0.85), clamp(rain * u_Strength * open, 0.0, 1.0));
}

#else

uniform float u_Puddles;
uniform float u_Darkening;
uniform float u_Reflection;
uniform float u_Ripples;
uniform samplerCube u_CubeMap;
uniform float u_HasCubeMap;
uniform vec3 u_SkyColor;

float valueNoise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), f.x),
	           mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), f.x), f.y);
}

// slope of expanding drop rings
vec2 ripples(vec2 p)
{
	vec2 slope = vec2(0.0);
	for (int i = 0; i < 2; i++)
	{
		vec2 q = p / 28.0 + float(i) * 0.53;
		vec2 cell = floor(q);
		float h = hash12(cell + float(i) * 7.0);
		float age = fract(u_Time * 1.3 + h);
		vec2 delta = fract(q) - 0.5 - (vec2(h, fract(h * 13.7)) - 0.5) * 0.4;
		float dist = length(delta);
		float ring = sin(clamp((dist - age * 0.45) * 40.0, -3.14159, 3.14159));
		slope += delta / max(dist, 0.01) * ring * (1.0 - age);
	}
	return slope;
}

void main()
{
	float d = sceneDepth(var_Tex);
	if (d >= 0.999999) discard;

	float z = linearDepth(d);
	if (z < 24.0) discard; // view weapon

	vec3 pos = u_ViewOrigin + var_ViewDir * z;
	vec3 n = normalize(cross(dFdx(pos), dFdy(pos)));
	if (dot(n, var_ViewDir) > 0.0) n = -n;

	float open = exposure(pos + n * 3.0);
	if (open <= 0.0) discard;

	float up = smoothstep(0.55, 0.92, n.z);
	float puddle = smoothstep(0.52, 0.66, valueNoise(pos.xy / 160.0) * 0.7 + valueNoise(pos.xy / 47.0) * 0.3) * up * u_Puddles;
	float wet = u_Wetness * open * mix(0.45, 1.0, up);

#if defined(ENV_WET)
	float keep = 1.0 - wet * u_Darkening * (1.0 + 0.3 * puddle);
	gl_FragColor = vec4(vec3(clamp(keep, 0.0, 1.0)), 1.0);
#else
	vec3 toEye = -normalize(var_ViewDir);
	if (up > 0.0 && u_Ripples > 0.0 && z < 900.0)
		n = normalize(n + vec3(ripples(pos.xy) * 0.18 * u_Ripples * up * (1.0 - z / 900.0), 0.0));

	float fresnel = 0.03 + 0.97 * pow(1.0 - clamp(dot(n, toEye), 0.0, 1.0), 5.0);
	vec3 reflected = u_SkyColor;
	// same lookup vector as lightall (the cubemap is stored mirrored)
	if (u_HasCubeMap > 0.5)
		reflected = textureLod(u_CubeMap, reflect(toEye, n), mix(4.0, 0.5, puddle)).rgb;

	float amount = wet * mix(0.3, 1.0, puddle) * (fresnel + 0.04 * puddle) * u_Reflection;
	gl_FragColor = vec4(reflected * amount, 1.0);
#endif
}

#endif
#endif
