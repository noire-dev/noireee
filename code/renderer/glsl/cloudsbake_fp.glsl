/*
 * Noise bakers ported from "volumetric_cloud_atmosphere_scattering"
 * (CloudGeneratorShader, DetailGeneratorShader, WeatherGeneratorShader).
 * MIT License, Copyright (c) 2026 Leonardo Soares Goncalves
 * https://github.com/leoawen/volumetric_cloud_atmosphere_scattering
 */
uniform int u_BakeMode; // 0 = base shape, 1 = detail, 2 = weather map
uniform float uSliceZ;

// base shape
uniform float uRepeat1;
uniform float uScale1;
uniform float uSeed1;
uniform float uRepeat2;
uniform float uScale2;
uniform float uSeed2;
uniform float uMixStrength;
uniform float uContrast;
uniform float uErosion;

// detail
uniform float uScaleR;
uniform float uScaleG;
uniform float uScaleB;
uniform float uSeed;

// weather
uniform float uWScaleR;
uniform float uSeedR;
uniform float uPersistR;
uniform vec2 uOffsetR;
uniform float uWScaleG;
uniform float uSeedG;
uniform float uPersistG;
uniform vec2 uOffsetG;

varying vec2 var_Tex;

// Random Hash 3D (-1..1)
vec3 hash33(vec3 p)
{
	p = vec3(dot(p, vec3(127.1, 311.7, 74.7)),
	         dot(p, vec3(269.5, 183.3, 246.1)),
	         dot(p, vec3(113.5, 271.9, 124.6)));
	return -1.0 + 2.0 * fract(sin(p) * 43758.5453123);
}

// Hash for Worley (0..1)
vec3 hash33_worley(vec3 p)
{
	p = vec3(dot(p, vec3(127.1, 311.7, 74.7)),
	         dot(p, vec3(269.5, 183.3, 246.1)),
	         dot(p, vec3(113.5, 271.9, 124.6)));
	return fract(sin(p) * 43758.5453123);
}

float periodicNoise(vec3 p, float period)
{
	vec3 pi = floor(p);
	vec3 pf = fract(p);
	vec3 w = pf * pf * (3.0 - 2.0 * pf);

	vec3 p0 = mod(pi, period);
	vec3 p1 = mod(pi + vec3(1.0), period);

	float n000 = dot(hash33(vec3(p0.x, p0.y, p0.z)), pf - vec3(0.0, 0.0, 0.0));
	float n100 = dot(hash33(vec3(p1.x, p0.y, p0.z)), pf - vec3(1.0, 0.0, 0.0));
	float n010 = dot(hash33(vec3(p0.x, p1.y, p0.z)), pf - vec3(0.0, 1.0, 0.0));
	float n110 = dot(hash33(vec3(p1.x, p1.y, p0.z)), pf - vec3(1.0, 1.0, 0.0));
	float n001 = dot(hash33(vec3(p0.x, p0.y, p1.z)), pf - vec3(0.0, 0.0, 1.0));
	float n101 = dot(hash33(vec3(p1.x, p0.y, p1.z)), pf - vec3(1.0, 0.0, 1.0));
	float n011 = dot(hash33(vec3(p0.x, p1.y, p1.z)), pf - vec3(0.0, 1.0, 1.0));
	float n111 = dot(hash33(vec3(p1.x, p1.y, p1.z)), pf - vec3(1.0, 1.0, 1.0));

	return mix(mix(mix(n000, n100, w.x), mix(n010, n110, w.x), w.y),
	           mix(mix(n001, n101, w.x), mix(n011, n111, w.x), w.y), w.z);
}

// ---------------- base shape: Perlin + Worley ----------------

float fbmPerlin(vec3 p, float repeat, float scale)
{
	float f = 0.0;
	float amp = 0.5;
	float currentPeriod = repeat * scale;
	vec3 currentPos = p * scale;

	for (int i = 0; i < 4; i++)
	{
		f += amp * periodicNoise(currentPos, currentPeriod);
		currentPos *= 2.0;
		currentPeriod *= 2.0;
		amp *= 0.5;
	}
	return f + 0.5;
}

float worleyNoiseBase(vec3 p, float period)
{
	vec3 id = floor(p);
	vec3 f = fract(p);
	float minDist = 1.0;

	for (int x = -1; x <= 1; x++)
	{
		for (int y = -1; y <= 1; y++)
		{
			for (int z = -1; z <= 1; z++)
			{
				vec3 neighbor = vec3(float(x), float(y), float(z));
				vec3 tileId = mod(id + neighbor, period);
				vec3 point = hash33_worley(tileId + vec3(uSeed2 * 10.0));

				vec3 diff = neighbor + point - f;
				minDist = min(minDist, length(diff));
			}
		}
	}
	return 1.0 - clamp(minDist, 0.0, 1.0);
}

float fbmWorley(vec3 p, float repeat, float scale)
{
	float f = 0.0;
	float amp = 0.5;
	float currentPeriod = repeat * scale;
	vec3 currentPos = p * scale;

	for (int i = 0; i < 3; i++)
	{
		f += amp * worleyNoiseBase(currentPos, currentPeriod);
		currentPos *= 2.0;
		currentPeriod *= 2.0;
		amp *= 0.5;
	}
	return f * 0.8;
}

vec4 bakeBase(vec2 uv)
{
	vec3 pos1 = vec3(uv.x, uSliceZ, uv.y) * uRepeat1;
	float baseCloud = fbmPerlin(pos1 + vec3(uSeed1 * 10.0), uRepeat1, uScale1);

	vec3 pos2 = vec3(uv.x, uSliceZ, uv.y) * uRepeat2;
	float structure = fbmWorley(pos2, uRepeat2, uScale2);

	float finalNoise = mix(baseCloud, structure, uMixStrength);
	float f = mix(finalNoise, finalNoise * finalNoise, uErosion);
	float cloudDensity = (uContrast * (f - 0.5)) + 0.5;
	float visible = clamp(cloudDensity, 0.0, 1.0);

	return vec4(visible, visible, visible, 1.0);
}

// ---------------- detail: 3 frequencies of Worley ----------------

float worleyNoiseDetail(vec3 uv, float freq)
{
	vec3 id = floor(uv);
	vec3 f = fract(uv);
	float minDist = 1.0;

	for (int x = -1; x <= 1; x++)
	{
		for (int y = -1; y <= 1; y++)
		{
			for (int z = -1; z <= 1; z++)
			{
				vec3 neighbor = vec3(float(x), float(y), float(z));
				vec3 tileId = mod(id + neighbor, freq);
				vec3 point = hash33_worley(tileId + vec3(uSeed));

				vec3 diff = neighbor + point - f;
				minDist = min(minDist, length(diff));
			}
		}
	}
	return 1.0 - clamp(minDist, 0.0, 1.0);
}

vec4 bakeDetail(vec2 uv)
{
	vec3 pos = vec3(uv.x, uSliceZ, uv.y);
	float r = worleyNoiseDetail(pos * uScaleR, uScaleR);
	float g = worleyNoiseDetail(pos * uScaleG, uScaleG);
	float b = worleyNoiseDetail(pos * uScaleB, uScaleB);
	return vec4(r, g, b, 1.0);
}

// ---------------- weather map ----------------

float fbmWeather(vec2 uv, float scale, float seed, float persistence, vec2 offset)
{
	float f = 0.0;
	float amp = 0.5;
	float currentScale = scale;
	vec3 pos = vec3(uv, seed);

	for (int i = 0; i < 4; i++)
	{
		vec3 samplePos = (pos + vec3(offset, 0.0)) * currentScale;
		f += amp * periodicNoise(samplePos, currentScale);
		currentScale *= 2.0;
		amp *= persistence;
	}
	return f + 0.5;
}

vec4 bakeWeather(vec2 uv)
{
	float cov = fbmWeather(uv, uWScaleR, uSeedR, uPersistR, uOffsetR);
	cov = smoothstep(0.2, 0.8, cov);
	float type = fbmWeather(uv, uWScaleG, uSeedG, uPersistG, uOffsetG);
	return vec4(cov, type, 0.0, 1.0);
}

void main()
{
	if (u_BakeMode == 0)
		gl_FragColor = bakeBase(var_Tex);
	else if (u_BakeMode == 1)
		gl_FragColor = bakeDetail(var_Tex);
	else
		gl_FragColor = bakeWeather(var_Tex);
}
