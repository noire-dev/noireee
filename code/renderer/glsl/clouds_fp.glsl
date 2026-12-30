/*
 * Volumetric cloud raymarcher ported from "volumetric_cloud_atmosphere_scattering"
 * (CloudVolumeShader + atmosphere part of FinalCompositorShader).
 * MIT License, Copyright (c) 2026 Leonardo Soares Goncalves
 * https://github.com/leoawen/volumetric_cloud_atmosphere_scattering
 *
 * Variants (defines set by tr_glsl.c):
 *   (none)          - cloud map: one ray per texel of a hemi-octahedral sky map
 *   CLOUDS_SHADOW   - ground shadow map: transmittance towards the sun
 *   CLOUDS_SUNMASK  - screen pass that dims the sun-rays buffer behind clouds
 *
 * The marcher works in the original Y-up space; engine space is Z-up.
 */
#define PI 3.14159265359

varying vec2 var_Tex;
varying vec3 var_ViewDir;

// hemi-octahedral mapping of the upper sky (engine space, z = up)
vec2 cloudMapEncode(vec3 d)
{
	d.z = max(d.z, 0.0);
	vec2 p = d.xy / max(abs(d.x) + abs(d.y) + d.z, 0.00001);
	return vec2(p.x + p.y, p.x - p.y) * 0.5 + 0.5;
}

vec3 cloudMapDecode(vec2 uv)
{
	vec2 e = uv * 2.0 - 1.0;
	vec2 p = vec2(e.x + e.y, e.x - e.y) * 0.5;
	return normalize(vec3(p, 1.0 - abs(p.x) - abs(p.y)));
}

#if defined(CLOUDS_SUNMASK)

uniform sampler2D u_CloudMap;
uniform float u_CloudThreshold;

void main()
{
	vec3 dir = normalize(var_ViewDir);
	float a = texture2D(u_CloudMap, cloudMapEncode(dir)).a * smoothstep(-0.02, 0.01, dir.z);
	float open = 1.0 - smoothstep(0.0, u_CloudThreshold, a);
	gl_FragColor = vec4(open, open, open, 1.0);
}

#else

uniform sampler3D uTexture;
uniform sampler3D uDetailTexture;
uniform sampler2D tWeatherMap;
uniform sampler2D tBlueNoise;

uniform vec3 uWindOffset;
uniform vec3 uSunDirection;
uniform float uSunIntensity;
uniform vec3 uPlanetCenter;   // relative to the camera (camera is the origin)
uniform float uPlanetRadius;

uniform float uCloudBaseOffset;
uniform float uCloudHeight;
uniform float uDensityScale;
uniform float uAbsorp;
uniform float uThreshold;
uniform float uShadowOffset;
uniform float uEdgeSoftness;
uniform float uCloudScale;
uniform float uGlobalScaleFactor;

uniform float uDetailScale;
uniform float uErosionStrength;
uniform float uLodDistance;
uniform float uPopcornMode;
uniform float uDetailEnabled;

uniform float uBaseLodMinDist;
uniform float uBaseLodMaxDist;
uniform float uBaseLodMaxLevel;

uniform float uCoverage;
uniform float uCovBottomShape;
uniform float uCovBottomCurve;
uniform float uCovTopShape;
uniform float uCloudBottom;
uniform float uCloudTop;
uniform float uFadeCovBottom;
uniform float uFadeCovStart;
uniform float uFadeCovEnd;

uniform float uWeatherEnabled;
uniform vec2 uWeatherOffset;
uniform float uWeatherRepeat;
uniform float uWeatherPoleTilt;
uniform float uWeatherPoleMask;
uniform float uWeatherGEnabled;
uniform float uWeatherHeightMax;
uniform float uWeatherHeightCurve;

vec3 rotateX(vec3 v, float angle)
{
	float s = sin(angle);
	float c = cos(angle);
	return vec3(v.x, v.y * c - v.z * s, v.y * s + v.z * c);
}

float remap(float v, float minOld, float maxOld, float minNew, float maxNew)
{
	return minNew + (v - minOld) * (maxNew - minNew) / (maxOld - minOld);
}

vec2 hitSphere(vec3 orig, vec3 dir, vec3 center, float radius)
{
	vec3 oc = orig - center;
	float b = dot(oc, dir);
	float c = dot(oc, oc) - radius * radius;
	float h = b * b - c;
	if (h < 0.0) return vec2(-1.0);
	h = sqrt(h);
	return vec2(-b - h, -b + h);
}

// density 0..1 at point p; camDist drives the mip / detail LOD
float sampleCloud(vec3 p, float camDist)
{
	float distToCenter = length(p - uPlanetCenter);
	float altitude = distToCenter - uPlanetRadius;

	if (altitude < uCloudBaseOffset || altitude > (uCloudBaseOffset + uCloudHeight)) return 0.0;

	// 1. weather
	vec4 weatherData = vec4(1.0, 0.0, 0.0, 0.0);
	float polarMask = 1.0;

	if (uWeatherEnabled > 0.5)
	{
		vec3 dir = (p - uPlanetCenter) / distToCenter;
		vec3 dirRotated = rotateX(dir, uWeatherPoleTilt);
		float u = (atan(dirRotated.z, dirRotated.x) / (2.0 * 3.14159)) + 0.5;
		float v = (asin(clamp(dirRotated.y, -1.0, 1.0)) / 3.14159) + 0.5;
		vec2 finalUV = (vec2(u, v) * uWeatherRepeat) + uWeatherOffset;
		weatherData = textureLod(tWeatherMap, finalUV, 0.0);
		float poleProximity = abs(dirRotated.y);
		polarMask = 1.0 - smoothstep(1.0 - max(uWeatherPoleMask, 0.00001), 1.0, poleProximity);
	}

	float mapCoverage = smoothstep(0.2, 0.8, weatherData.r) * polarMask;
	if (mapCoverage <= 0.01) return 0.0;

	float heightModulator = pow(mapCoverage, uWeatherHeightCurve);
	float localCloudHeight = uWeatherHeightMax * heightModulator;
	float heightPercent = (altitude - uCloudBaseOffset) / localCloudHeight;
	if (heightPercent > 1.0) return 0.0;

	// 2. base shape
	vec3 noiseCoord = ((p - uPlanetCenter) * (uGlobalScaleFactor * uCloudScale)) + uWindOffset;

	float lodFactor = clamp((camDist - uBaseLodMinDist) / max(uBaseLodMaxDist - uBaseLodMinDist, 1.0), 0.0, 1.0);
	float targetLod = mix(0.0, uBaseLodMaxLevel, lodFactor);
	float baseDensity = textureLod(uTexture, noiseCoord, targetLod).r;

	// 3. vertical shaping and coverage
	float mapType = weatherData.g;
	float localShapeBase = uCovBottomShape;
	float localShapeTop = uCovTopShape;

	if (uWeatherGEnabled > 0.5)
	{
		localShapeTop = mix(uCovTopShape, min(1.0, uCovTopShape + (mapType * 0.8)), mapType);
		localShapeBase = mix(uCovBottomShape, uCovBottomShape + (mapType * 0.1), mapType);
	}

	float shapeBottom = pow(smoothstep(0.0, max(localShapeBase, 0.00001), heightPercent), uCovBottomCurve);
	float shapeTop = 1.0 - smoothstep(min(localShapeTop, 0.999), 1.0, heightPercent);

	float fadeIn = smoothstep(0.0, max(uFadeCovBottom, 0.00001), heightPercent);
	float fadeOut = 1.0 - smoothstep(uFadeCovStart, max(uFadeCovEnd, uFadeCovStart + 0.00001), heightPercent);
	float verticalFadeCov = fadeIn * fadeOut;

	float dynamicCoverage = (mapCoverage * uCoverage) * verticalFadeCov * shapeBottom * shapeTop;
	if (dynamicCoverage <= 0.0) return 0.0;

	float density = remap(baseDensity, 1.0 - dynamicCoverage, 1.0, 0.0, 1.0);
	if (density <= 0.0) return 0.0;

	// 4. detail erosion
	if (uDetailEnabled > 0.5)
	{
		float detailLod = clamp(camDist / max(uLodDistance, 1.0), 0.0, 1.0);

		if (detailLod < 1.0)
		{
			vec3 detailNoise = texture(uDetailTexture, noiseCoord * uDetailScale).rgb;
			float highFreqFBM = detailNoise.r * 0.625 + detailNoise.g * 0.25 + detailNoise.b * 0.125;
			float erosionPattern = (uPopcornMode > 0.5) ? (1.0 - highFreqFBM) : highFreqFBM;
			float currentStrength = uErosionStrength * (1.0 - detailLod);

			density = remap(density, erosionPattern * currentStrength, 1.0, 0.0, 1.0);
		}
	}

	float bottomFade = smoothstep(0.0, max(uCloudBottom, 0.00001), heightPercent);
	float topFade = 1.0 - smoothstep(min(uCloudTop, 0.999), 1.0, heightPercent);
	density *= bottomFade * topFade;

	return density;
}

#if defined(CLOUDS_SHADOW)

// ------------------------------------------------------------------
// ground shadow map
// ------------------------------------------------------------------
uniform vec4 u_ShadowArea;   // xy = engine-space center, z = size, w = meters per unit * shadow scale
uniform vec3 u_ShadowOrigin; // cloud space position of engine origin, relative to the camera
uniform float u_ShadowSteps;

void main()
{
	vec2 world = u_ShadowArea.xy + (var_Tex - 0.5) * u_ShadowArea.z;
	vec3 ro = u_ShadowOrigin + vec3(world.x, 0.0, world.y) * u_ShadowArea.w;
	vec3 rd = uSunDirection;

	vec2 hitBase = hitSphere(ro, rd, uPlanetCenter, uPlanetRadius + uCloudBaseOffset);
	vec2 hitTop = hitSphere(ro, rd, uPlanetCenter, uPlanetRadius + uCloudBaseOffset + min(uCloudHeight, uWeatherHeightMax));

	float t0 = max(hitBase.y, 0.0);
	float t1 = max(hitTop.y, t0);
	t1 = min(t1, t0 + uCloudHeight * 4.0);

	float optical = 0.0;
	float steps = max(u_ShadowSteps, 1.0);
	float jitter = texture(tBlueNoise, gl_FragCoord.xy / 256.0).r;
	float prev = 0.0;

	// denser sampling near the cloud base, where the clouds are thickest
	for (int i = 0; i < 128; i++)
	{
		if (float(i) >= steps) break;

		float next = (float(i) + 1.0) / steps;
		next *= next;
		float t = t0 + (t1 - t0) * mix(prev, next, jitter);
		float len = (t1 - t0) * (next - prev);
		prev = next;

		float dens = smoothstep(uThreshold, uThreshold + uEdgeSoftness, sampleCloud(ro + rd * t, 0.0));
		optical += dens * uDensityScale * len * 0.001;
		if (optical > 8.0) break;
	}

	float transmittance = exp(-optical);
	gl_FragColor = vec4(transmittance, transmittance, transmittance, 1.0);
}

#else

// ------------------------------------------------------------------
// cloud map (one ray per direction) with temporal reprojection
// ------------------------------------------------------------------
uniform vec3 uRayleighCoeff;
uniform vec3 uMieCoeff;
uniform vec3 uOzoneCoeff;
uniform float uAtmosphereRadius;
uniform float uRayleighScaleHeight;
uniform float uMieScaleHeight;
uniform float uHaze;

uniform float uSkylightAbsorption;
uniform float uPowderScale;
uniform float uPowderIntensity;
uniform float uPhaseIntensity;
uniform float uPhaseG;
uniform float uOpacityClamp;

uniform float uSteps;
uniform float uMaxIterations;
uniform float uInitialStep;
uniform float uStepGrowth;
uniform float uSpaceSkipRatio;
uniform float uMaxDistance;

uniform sampler2D tPreviousCloud;
uniform vec3 uCameraDelta;   // this camera position - previous camera position
uniform float uBlendFactor;
uniform float uGhostingSuppression;
uniform float uGhostingDistanceCutoff;
uniform vec2 uBlueNoiseOffset;

float hg(float g, float cosTheta)
{
	float g2 = g * g;
	return (1.0 - g2) / (4.0 * 3.14159 * pow(1.0 + g2 - 2.0 * g * cosTheta, 1.5));
}

float phaseFunction(float cosTheta)
{
	return mix(hg(uPhaseG, cosTheta), hg(-0.2, cosTheta), 0.5);
}

vec3 getSunColorAtPoint(vec3 pointPos, vec3 sunDir)
{
	vec2 planetHit = hitSphere(pointPos, sunDir, uPlanetCenter, uPlanetRadius * 0.995);
	if (planetHit.x > 0.0) return vec3(0.0);

	float altitude = length(pointPos - uPlanetCenter) - uPlanetRadius;
	vec3 up = normalize(pointPos - uPlanetCenter);
	float cosTheta = clamp(dot(up, sunDir), -1.0, 1.0);
	if (cosTheta < -0.1) return vec3(0.0);

	float airMass = 1.0 / (max(cosTheta, 0.05) + 0.15 * pow(93.885 - acos(max(cosTheta, 0.0)) * 57.29, -1.253));
	float density = exp(-altitude / uRayleighScaleHeight);
	vec3 scattering = (uRayleighCoeff * 1.5 + uMieCoeff * 0.5) * airMass * density;
	vec3 transmittance = exp(-scattering * 15000.0);

	return transmittance * uSunIntensity;
}

vec3 getLightTransmittance(vec3 position, vec3 lightDir)
{
	float altitude = length(position - uPlanetCenter) - uPlanetRadius;
	if (altitude > (uAtmosphereRadius - uPlanetRadius)) return vec3(1.0);

	vec2 planetIntersect = hitSphere(position, lightDir, uPlanetCenter, uPlanetRadius - 100.0);
	if (planetIntersect.x > 0.0) return vec3(0.0);

	float cosTheta = clamp(dot(normalize(position - uPlanetCenter), lightDir), -1.0, 1.0);
	float airMass = 1.0 / (max(cosTheta, 0.0) + 0.015 * pow(93.885 - acos(max(cosTheta, 0.0)) * 57.29, -1.253));

	float densR = exp(-max(0.0, altitude) / uRayleighScaleHeight);
	float densM = exp(-max(0.0, altitude) / uMieScaleHeight);
	float densO = max(0.0, 1.0 - abs(altitude - 25000.0) / 15000.0);

	vec3 opticalDepth = (uRayleighCoeff * densR * uRayleighScaleHeight +
	                     uMieCoeff * densM * uMieScaleHeight +
	                     uOzoneCoeff * densO * 15000.0) * airMass;

	return exp(-opticalDepth);
}

// aerial perspective between the camera and the cloud
vec3 getAtmosphere(vec3 rayStart, vec3 rayDir, float rayLength, out vec3 totalTransmittance)
{
	totalTransmittance = vec3(1.0);

	vec2 atmos = hitSphere(rayStart, rayDir, uPlanetCenter, uAtmosphereRadius);
	if (atmos.y < 0.0) return vec3(0.0);

	float tMin = max(0.0, atmos.x);
	float tMax = min(rayLength, atmos.y);

	vec2 planet = hitSphere(rayStart, rayDir, uPlanetCenter, uPlanetRadius);
	if (planet.x > 0.0 && planet.x < tMax) tMax = planet.x;
	if (tMax <= tMin) return vec3(0.0);

	const int NUM_STEPS = 16;
	float stepSize = (tMax - tMin) / float(NUM_STEPS);
	float t = tMin + stepSize * 0.5;
	vec3 totalScattering = vec3(0.0);

	float costh = dot(rayDir, uSunDirection);
	float phaseR = (3.0 / (16.0 * PI)) * (1.0 + costh * costh);
	float g = 0.85;
	float phaseM = (3.0 / (8.0 * PI)) * ((1.0 - g * g) * (1.0 + costh * costh)) / ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * costh, 1.5));

	for (int i = 0; i < NUM_STEPS; ++i)
	{
		vec3 p = rayStart + rayDir * t;
		float height = max(0.0, length(p - uPlanetCenter) - uPlanetRadius);

		float dR = exp(-height / uRayleighScaleHeight);
		float dM = exp(-height / uMieScaleHeight);
		float dO = max(0.0, 1.0 - abs(height - 25000.0) / 15000.0);

		vec3 sigmaExtinction = uRayleighCoeff * dR + uMieCoeff * dM * 1.1 + uOzoneCoeff * dO;
		vec3 sigmaScattering = uRayleighCoeff * dR * phaseR + uMieCoeff * dM * phaseM;

		vec3 sunTransmittance = getLightTransmittance(p, uSunDirection);
		totalScattering += sigmaScattering * sunTransmittance * totalTransmittance * stepSize;
		totalTransmittance *= exp(-sigmaExtinction * stepSize);
		t += stepSize;
	}
	return totalScattering * uSunIntensity;
}

void main()
{
	vec3 engineDir = cloudMapDecode(var_Tex);

	vec3 ro = vec3(0.0);
	vec3 rd = engineDir.xzy; // Z-up -> Y-up

	float rPlanet = uPlanetRadius;
	float rBase = uPlanetRadius + uCloudBaseOffset;
	float rTop = rBase + uCloudHeight;

	vec2 hitOuter = hitSphere(ro, rd, uPlanetCenter, rTop);
	vec2 hitInner = hitSphere(ro, rd, uPlanetCenter, rBase);
	vec2 hitSolid = hitSphere(ro, rd, uPlanetCenter, rPlanet);

	if (hitOuter.y < 0.0)
	{
		gl_FragColor = vec4(0.0);
		return;
	}

	float tNear = max(0.0, hitOuter.x);
	float tFar = hitOuter.y;
	float distCam = length(ro - uPlanetCenter);

	if (distCam < rBase)
	{
		if (hitInner.y > 0.0) tNear = max(tNear, hitInner.y);
	}
	if (hitSolid.x > 0.0) tFar = min(tFar, hitSolid.x);
	tFar = min(tFar, tNear + uMaxDistance);

	vec2 noiseUV = gl_FragCoord.xy / 256.0;
	float noiseSliding = textureLod(tBlueNoise, noiseUV + uBlueNoiseOffset, 0.0).r;
	float noiseStatic = textureLod(tBlueNoise, noiseUV, 0.0).r;

	float t = tNear;
	float currentStep = uInitialStep;
	vec4 cloudColor = vec4(0.0);

	float phaseVal = phaseFunction(dot(rd, uSunDirection));

	float hitSteps = 0.0;
	float weightedDepth = 0.0;
	float totalAlpha = 0.0;

	for (int i = 0; i < 1024; i++)
	{
		if (float(i) >= uMaxIterations) break;
		if (t >= tFar) break;

		if (cloudColor.a >= uOpacityClamp)
		{
			cloudColor.a = 1.0;
			break;
		}

		float activeNoise = (t < uGhostingDistanceCutoff) ? noiseStatic : noiseSliding;
		float sampleT = t + (currentStep * activeNoise);
		if (sampleT >= tFar) break;

		vec3 pos = ro + rd * sampleT;
		float rawDens = sampleCloud(pos, sampleT);
		float finalDens = smoothstep(uThreshold, uThreshold + uEdgeSoftness, rawDens);

		if (finalDens > 0.001)
		{
			// sun shadow inside the cloud + direct light
			float shadowOffset = max(currentStep, uShadowOffset);
			vec3 shadowPos = pos + uSunDirection * shadowOffset;
			float shadowDens = sampleCloud(shadowPos, length(shadowPos));

			float beerLaw = exp(-shadowDens * uAbsorp);
			float powderTerm = 1.0 - exp(-shadowDens * uPowderScale * 2.0);
			float illuminationDecay = beerLaw * mix(1.0, powderTerm * 2.0 + 1.0, uPowderIntensity);

			vec3 sunColorAtPoint = getSunColorAtPoint(pos, uSunDirection);
			vec3 directLight = sunColorAtPoint * illuminationDecay * phaseVal * uPhaseIntensity;

			// day / night
			vec3 pointUp = normalize(pos - uPlanetCenter);
			float sunElevation = dot(pointUp, uSunDirection);
			float dayNightFactor = smoothstep(-0.1, 0.1, sunElevation);

			// ambient
			float altFactor = clamp((length(pos - uPlanetCenter) - rBase) / uCloudHeight, 0.0, 1.0);
			vec3 ambientBase = mix(vec3(0.0, 0.05, 0.15), vec3(0.1, 0.2, 0.4), altFactor);
			vec3 nightAmbient = vec3(0.002, 0.002, 0.005);
			vec3 finalAmbientColor = mix(nightAmbient, ambientBase, dayNightFactor);

			float skyOcclusion = exp(-shadowDens * uSkylightAbsorption * 0.5);
			vec3 internalScattering = vec3(1.0 + finalDens * 0.5);
			vec3 ambientLight = finalAmbientColor * skyOcclusion * internalScattering * 0.8;

			vec3 totalLight = directLight + ambientLight;

			// accumulation
			float d = finalDens * uDensityScale * currentStep * 0.001;
			float stepAlpha = 1.0 - exp(-d);
			float stepContribution = stepAlpha * (1.0 - cloudColor.a);

			weightedDepth += sampleT * stepContribution;
			totalAlpha += stepContribution;

			cloudColor.rgb += totalLight * stepAlpha * (1.0 - cloudColor.a);
			cloudColor.a += stepAlpha * (1.0 - cloudColor.a);

			t += currentStep;
			hitSteps += 1.0;
			if (hitSteps >= uSteps) break;
		}
		else
		{
			t += currentStep * uSpaceSkipRatio;
		}

		currentStep *= uStepGrowth;
		currentStep = min(currentStep, 3000.0);
	}

	vec4 currentColor = cloudColor;
	float outputDepth = (totalAlpha > 0.01) ? (weightedDepth / totalAlpha) : tFar;

	// atmosphere over the cloud (compositor of the original)
	if (uHaze > 0.0 && currentColor.a > 0.01)
	{
		vec3 transmittance;
		vec3 fog = getAtmosphere(ro, rd, outputDepth, transmittance);
		currentColor.rgb = currentColor.rgb * mix(vec3(1.0), transmittance, uHaze) + fog * currentColor.a * uHaze;
	}

	// temporal reprojection
	vec3 prevRel = rd * outputDepth + uCameraDelta;
	vec3 prevDir = normalize(prevRel).xzy;

	if (uBlendFactor > 0.0 && prevDir.z > -0.01)
	{
		vec4 history = textureLod(tPreviousCloud, cloudMapEncode(prevDir), 0.0);
		float alphaDiff = abs(currentColor.a - history.a);
		float distFactor = smoothstep(uGhostingDistanceCutoff, uGhostingDistanceCutoff * 2.0, outputDepth);
		float effectiveSuppression = mix(0.0001, uGhostingSuppression, distFactor);
		float motionWeight = 1.0 - smoothstep(0.0, max(effectiveSuppression, 0.0001), alphaDiff);
		float finalBlend = min(uBlendFactor, 0.97) * motionWeight;

		currentColor = mix(currentColor, history, finalBlend);
	}

	gl_FragColor = currentColor;
}

#endif // CLOUDS_SHADOW
#endif // CLOUDS_SUNMASK
