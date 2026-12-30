/*
===========================================================================
tr_clouds.c - volumetric clouds

Algorithm ported from "volumetric_cloud_atmosphere_scattering"
MIT License, Copyright (c) 2026 Leonardo Soares Goncalves
https://github.com/leoawen/volumetric_cloud_atmosphere_scattering

The original traces one ray per screen pixel. Here the same rays are traced
into a hemi-octahedral map of the sky (one ray per direction), because one
frame has many views (player, water, mirrors, portals, cubemaps). All of them
read the same map through the sky shader.

The map is built a tile per frame (r_cloudsUpdate^2 frames per refresh) into a
third texture, while the sky cross-fades the two finished ones. All parameters
are frozen for the whole refresh, so tiles never disagree with each other.

r_clouds*    - graphics settings (quality / performance)
r_skyClouds* - map settings (look, wind, weather)
===========================================================================
*/
#ifdef USE_INTERNAL_SDL_HEADERS
#include "SDL.h"
#else
#include <SDL.h>
#endif

#include "tr_local.h"
#include "tr_dsa.h"

void R_LoadImage(const char* name, byte** pic, int* width, int* height, GLenum* picFormat, int* numMips);  // tr_image.c

#define CLOUDS_UNIT_METERS 0.0254          // engine unit (inch) -> meters
#define CLOUDS_PLANET_RADIUS 6371000.0f
#define CLOUDS_ATMOSPHERE 100000.0f
#define CLOUDS_GLOBAL_SCALE 0.00001f       // globalScaleFactor of the original
#define CLOUDS_BASE_SCALE 1.1f             // cloudScale of the original
#define CLOUDS_WEATHER_SIZE 64

// id, cvar, default, shader uniform (NULL = used by the C code only)
#define CLOUD_CVARS(X) \
	/* ---------- graphics ---------- */ \
	X(DRAW, "r_drawClouds", "1", NULL) \
	X(RESOLUTION, "r_cloudsResolution", "1024", NULL) \
	X(UPDATE, "r_cloudsUpdate", "4", NULL) \
	X(STEPS, "r_cloudsSteps", "64", "uSteps") \
	X(MAXITER, "r_cloudsMaxIterations", "800", "uMaxIterations") \
	X(STEPSIZE, "r_cloudsStepSize", "500", "uInitialStep") \
	X(STEPGROWTH, "r_cloudsStepGrowth", "1.001", "uStepGrowth") \
	X(SPACESKIP, "r_cloudsSpaceSkip", "1.0", "uSpaceSkipRatio") \
	X(MAXDIST, "r_cloudsMaxDistance", "1000000", "uMaxDistance") \
	X(NOISERES, "r_cloudsNoiseResolution", "256", NULL) \
	X(DETAILRES, "r_cloudsDetailResolution", "32", NULL) \
	X(DETAIL, "r_cloudsDetail", "1", "uDetailEnabled") \
	X(DETAILDIST, "r_cloudsDetailDistance", "1000000", "uLodDistance") \
	X(MIPSTART, "r_cloudsMipStart", "0", "uBaseLodMinDist") \
	X(MIPEND, "r_cloudsMipEnd", "1000000", "uBaseLodMaxDist") \
	X(MIPLEVEL, "r_cloudsMipLevel", "4", "uBaseLodMaxLevel") \
	X(BLEND, "r_cloudsBlend", "0.3", NULL) \
	X(GHOSTING, "r_cloudsGhosting", "0.8", "uGhostingSuppression") \
	X(GHOSTDIST, "r_cloudsGhostingDistance", "100", "uGhostingDistanceCutoff") \
	X(REFLECTIONS, "r_cloudsReflections", "1", NULL) \
	X(CUBEMAPS, "r_cloudsCubemaps", "1", NULL) \
	X(SUNRAYS, "r_cloudsSunRays", "1", NULL) \
	X(SUNRAYSLIMIT, "r_cloudsSunRaysThreshold", "0.9", NULL) \
	X(SHADOWS, "r_cloudsShadows", "1", NULL) \
	X(SHADOWRES, "r_cloudsShadowResolution", "256", NULL) \
	X(SHADOWDIST, "r_cloudsShadowDistance", "32768", NULL) \
	X(SHADOWUPDATE, "r_cloudsShadowUpdate", "4", NULL) \
	X(SHADOWSTEPS, "r_cloudsShadowSteps", "32", NULL) \
	/* ---------- map ---------- */ \
	X(ENABLE, "r_skyClouds", "1", NULL) \
	X(SPEEDX, "r_skyCloudsSpeedX", "-0.002", NULL) \
	X(SPEEDY, "r_skyCloudsSpeedY", "-0.001", NULL) \
	X(SPEEDZ, "r_skyCloudsSpeedZ", "0.002", NULL) \
	X(OFFSETX, "r_skyCloudsOffsetX", "0", NULL) \
	X(OFFSETY, "r_skyCloudsOffsetY", "0", NULL) \
	X(DENSITY, "r_skyCloudsDensity", "1.0", "uDensityScale") \
	X(COLOR, "r_skyCloudsColor", "1 1 1", NULL) \
	X(SIZE, "r_skyCloudsScale", "1.0", NULL) \
	X(HEIGHT, "r_skyCloudsHeight", "3000", "uCloudBaseOffset") \
	X(THICKNESS, "r_skyCloudsThickness", "20000", "uCloudHeight") \
	X(COVERAGE, "r_skyCloudsCoverage", "1.0", "uCoverage") \
	X(THRESHOLD, "r_skyCloudsThreshold", "0.0", "uThreshold") \
	X(SOFTNESS, "r_skyCloudsSoftness", "0.2", "uEdgeSoftness") \
	X(EROSION, "r_skyCloudsErosion", "0.3", "uErosionStrength") \
	X(DETAILSCALE, "r_skyCloudsDetailScale", "10", "uDetailScale") \
	X(POPCORN, "r_skyCloudsPopcorn", "1", "uPopcornMode") \
	X(ABSORPTION, "r_skyCloudsAbsorption", "20", "uAbsorp") \
	X(SKYABSORPTION, "r_skyCloudsSkyAbsorption", "0", "uSkylightAbsorption") \
	X(POWDERSCALE, "r_skyCloudsPowderScale", "1.0", "uPowderScale") \
	X(POWDER, "r_skyCloudsPowder", "1.0", "uPowderIntensity") \
	X(PHASEG, "r_skyCloudsPhaseG", "0.6", "uPhaseG") \
	X(PHASE, "r_skyCloudsPhaseIntensity", "3.0", "uPhaseIntensity") \
	X(LIGHTSTEP, "r_skyCloudsLightDistance", "500", "uShadowOffset") \
	X(OPACITYCLAMP, "r_skyCloudsOpacityClamp", "0.99", "uOpacityClamp") \
	X(SUNINTENSITY, "r_skyCloudsSunIntensity", "20", "uSunIntensity") \
	X(EXPOSURE, "r_skyCloudsExposure", "0.6", NULL) \
	X(HAZE, "r_skyCloudsHaze", "1.0", "uHaze") \
	X(HORIZONFADE, "r_skyCloudsHorizonFade", "0.02", NULL) \
	X(SHADOWSTRENGTH, "r_skyCloudsShadowStrength", "0.8", NULL) \
	X(SHADOWSCALE, "r_skyCloudsShadowScale", "50", NULL) \
	/* vertical profile */ \
	X(SHAPEBASE, "r_skyCloudsShapeBase", "0.2", "uCovBottomShape") \
	X(SHAPEBASECURVE, "r_skyCloudsShapeBaseCurve", "0.1", "uCovBottomCurve") \
	X(SHAPETOP, "r_skyCloudsShapeTop", "1.0", "uCovTopShape") \
	X(FADEBASE, "r_skyCloudsFadeBase", "0.12", "uCloudBottom") \
	X(FADETOP, "r_skyCloudsFadeTop", "0.9", "uCloudTop") \
	X(COVFADEBASE, "r_skyCloudsCoverageFadeBase", "0.0", "uFadeCovBottom") \
	X(COVFADESTART, "r_skyCloudsCoverageFadeStart", "0.06", "uFadeCovStart") \
	X(COVFADEEND, "r_skyCloudsCoverageFadeEnd", "1.0", "uFadeCovEnd") \
	/* weather */ \
	X(WEATHER, "r_skyCloudsWeather", "1", "uWeatherEnabled") \
	X(WEATHERREPEAT, "r_skyCloudsWeatherRepeat", "19", "uWeatherRepeat") \
	X(WEATHERTILT, "r_skyCloudsWeatherTilt", "60", NULL) \
	X(WEATHERPOLE, "r_skyCloudsWeatherPoleMask", "0.1", "uWeatherPoleMask") \
	X(WEATHERHEIGHT, "r_skyCloudsWeatherHeightMax", "30000", "uWeatherHeightMax") \
	X(WEATHERCURVE, "r_skyCloudsWeatherHeightCurve", "0.01", "uWeatherHeightCurve") \
	X(WEATHERSPEEDX, "r_skyCloudsWeatherSpeedX", "-0.0001", NULL) \
	X(WEATHERSPEEDY, "r_skyCloudsWeatherSpeedY", "0", NULL) \
	X(WEATHERTYPE, "r_skyCloudsWeatherType", "0", "uWeatherGEnabled") \
	/* weather map bake (WEATHERSEED .. TYPEOFFSET must stay together) */ \
	X(WEATHERSEED, "r_skyCloudsWeatherSeed", "0.3", NULL) \
	X(WEATHERSCALE, "r_skyCloudsWeatherScale", "11", NULL) \
	X(WEATHERPERSIST, "r_skyCloudsWeatherPersistence", "0", NULL) \
	X(TYPESEED, "r_skyCloudsTypeSeed", "0", NULL) \
	X(TYPESCALE, "r_skyCloudsTypeScale", "2", NULL) \
	X(TYPEPERSIST, "r_skyCloudsTypePersistence", "0.5", NULL) \
	X(TYPEOFFSET, "r_skyCloudsTypeOffset", "10", NULL) \
	/* 3D noise bake (NOISEREPEAT1 .. DETAILSEED must stay together) */ \
	X(NOISEREPEAT1, "r_skyCloudsNoiseRepeat1", "2", NULL) \
	X(NOISESCALE1, "r_skyCloudsNoiseScale1", "1", NULL) \
	X(NOISESEED1, "r_skyCloudsNoiseSeed1", "0", NULL) \
	X(NOISEREPEAT2, "r_skyCloudsNoiseRepeat2", "8", NULL) \
	X(NOISESCALE2, "r_skyCloudsNoiseScale2", "1", NULL) \
	X(NOISESEED2, "r_skyCloudsNoiseSeed2", "0.1", NULL) \
	X(NOISEMIX, "r_skyCloudsNoiseMix", "0.3", NULL) \
	X(NOISEEROSION, "r_skyCloudsNoiseErosion", "0.3", NULL) \
	X(NOISECONTRAST, "r_skyCloudsNoiseContrast", "1.8", NULL) \
	X(DETAILFREQ1, "r_skyCloudsDetailFreq1", "2", NULL) \
	X(DETAILFREQ2, "r_skyCloudsDetailFreq2", "4", NULL) \
	X(DETAILFREQ3, "r_skyCloudsDetailFreq3", "8", NULL) \
	X(DETAILSEED, "r_skyCloudsDetailSeed", "0.2", NULL)

#define X_ENUM(id, name, def, uniform) CV_##id,
typedef enum { CLOUD_CVARS(X_ENUM) CV_COUNT } cloudCvar_t;
#undef X_ENUM

typedef struct {
	const char* name;
	const char* def;
	const char* uniform;
} cloudCvarInfo_t;

#define X_INFO(id, name, def, uniform) {name, def, uniform},
static const cloudCvarInfo_t s_info[CV_COUNT] = {CLOUD_CVARS(X_INFO)};
#undef X_INFO

static cvar_t* s_cv[CV_COUNT];

typedef void(APIENTRY* copyTexSubImage3D_t)(GLenum, GLint, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei);

typedef struct {
	double camera[3];  // cloud space meters (Y up)
} cloudSnapshot_t;

static struct {
	GLuint fbo;
	GLuint noiseTex, detailTex, weatherTex, blueTex, shadowTex;
	GLuint map[3];

	int noiseRes, detailRes, mapRes, shadowRes, grid;
	int noiseKey, weatherKey;

	// which of map[] is which
	int prev, cur, build;
	int tile;
	int generation;  // finished refreshes
	float blend;
	cloudSnapshot_t snapCur, snapBuild;

	int updateFrame;
	int skyFrame;
	int lastTime;
	double wind[3];
	double weather[2];

	bool shadowValid;
	float shadowArea[4];
	float shadowSun[4];

	copyTexSubImage3D_t copyTexSubImage3D;

	GLuint skyProgram;
	GLint skyLoc[7];
} s_cl;

static float CloudsValue(cloudCvar_t id) { return s_cv[id]->value; }

void R_CloudsRegisterCvars(void) {
	int i;

	for(i = 0; i < CV_COUNT; i++) s_cv[i] = ri.Cvar_Get(s_info[i].name, s_info[i].def, CVAR_ARCHIVE);
}

void R_ResetCloudsState(void) {
	Com_Memset(&s_cl, 0, sizeof(s_cl));
	s_cl.prev = 0;
	s_cl.cur = 1;
	s_cl.build = 2;
	s_cl.updateFrame = -1;
	s_cl.noiseKey = -1;
	s_cl.weatherKey = -1;
	s_cl.lastTime = -1;
}

static void CloudsDeleteTexture(GLuint* texture) {
	if(!*texture) return;
	qglDeleteTextures(1, texture);
	*texture = 0;
}

void R_ShutdownClouds(void) {
	int i;

	CloudsDeleteTexture(&s_cl.noiseTex);
	CloudsDeleteTexture(&s_cl.detailTex);
	CloudsDeleteTexture(&s_cl.weatherTex);
	CloudsDeleteTexture(&s_cl.blueTex);
	CloudsDeleteTexture(&s_cl.shadowTex);
	for(i = 0; i < 3; i++) CloudsDeleteTexture(&s_cl.map[i]);
	if(s_cl.fbo) qglDeleteFramebuffers(1, &s_cl.fbo);

	// texture names may be reused by GL: forget the cached bindings
	GL_BindNullTextures();
	R_ResetCloudsState();
}

static bool CloudsSupported(void) {
	if(!glRefConfig.framebufferObject || !tr.cloudsShader.program) return false;
	return glRefConfig.glslMajorVersion > 1 || glRefConfig.glslMinorVersion >= 30;
}

static bool CloudsEnabled(void) { return CloudsSupported() && s_cv[CV_DRAW]->integer && s_cv[CV_ENABLE]->integer; }

int R_CloudsGeneration(void) { return CloudsEnabled() ? s_cl.generation : 0; }

int R_CloudsCubemapMode(void) { return CloudsEnabled() ? s_cv[CV_CUBEMAPS]->integer : 0; }

// ---------------------------------------------------------------------------
// GL helpers
// ---------------------------------------------------------------------------

static GLint CloudsLoc(const shaderProgram_t* p, const char* name) { return qglGetUniformLocation(p->program, name); }

static void CloudsInt(const shaderProgram_t* p, const char* name, int v) {
	GLint loc = CloudsLoc(p, name);
	if(loc != -1) qglProgramUniform1iEXT(p->program, loc, v);
}

static void CloudsFloat(const shaderProgram_t* p, const char* name, float v) {
	GLint loc = CloudsLoc(p, name);
	if(loc != -1) qglProgramUniform1fEXT(p->program, loc, v);
}

static void CloudsVec2(const shaderProgram_t* p, const char* name, float x, float y) {
	GLint loc = CloudsLoc(p, name);
	if(loc != -1) qglProgramUniform2fEXT(p->program, loc, x, y);
}

static void CloudsVec3(const shaderProgram_t* p, const char* name, float x, float y, float z) {
	GLint loc = CloudsLoc(p, name);
	if(loc != -1) qglProgramUniform3fEXT(p->program, loc, x, y, z);
}

static void CloudsVec4(const shaderProgram_t* p, const char* name, const float* v) {
	GLint loc = CloudsLoc(p, name);
	if(loc != -1) qglProgramUniform4fEXT(p->program, loc, v[0], v[1], v[2], v[3]);
}

static GLuint CloudsCreateTexture2D(int width, int height, GLint internalFormat, GLenum format, GLenum type, const void* data, GLint filter, GLint wrap) {
	GLuint texture;

	qglGenTextures(1, &texture);
	GL_BindForUpload(GL_TEXTURE0, GL_TEXTURE_2D, texture);
	qglTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format, type, data);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);

	return texture;
}

static void CloudsTarget(GLuint texture) {
	if(!s_cl.fbo) qglGenFramebuffers(1, &s_cl.fbo);
	GL_BindFramebuffer(GL_FRAMEBUFFER, s_cl.fbo);
	qglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
}

static void CloudsClearTarget(GLuint texture, int width, int height, float value) {
	CloudsTarget(texture);
	qglViewport(0, 0, width, height);
	qglScissor(0, 0, width, height);
	qglClearColor(value, value, value, value);
	qglClear(GL_COLOR_BUFFER_BIT);
	qglClearColor(0.0f, 0.0f, 0.0f, 1.0f);
}

static void CloudsQuad(void) {
	vec4_t verts[4];
	vec2_t texCoords[4];

	VectorSet4(verts[0], -1, 1, 0, 1);
	VectorSet4(verts[1], 1, 1, 0, 1);
	VectorSet4(verts[2], 1, -1, 0, 1);
	VectorSet4(verts[3], -1, -1, 0, 1);

	VectorSet2(texCoords[0], 0, 1);
	VectorSet2(texCoords[1], 1, 1);
	VectorSet2(texCoords[2], 1, 0);
	VectorSet2(texCoords[3], 0, 0);

	RB_InstantQuad2(verts, texCoords);
}

// ---------------------------------------------------------------------------
// noise baking (once per map / when a generation cvar changes)
// ---------------------------------------------------------------------------

static GLuint CloudsBakeVolume(int mode, int resolution, GLint internalFormat, GLenum format) {
	const shaderProgram_t* p = &tr.cloudsBakeShader;
	GLuint volume, slice;
	int z;

	slice = CloudsCreateTexture2D(resolution, resolution, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, NULL, GL_NEAREST, GL_CLAMP_TO_EDGE);

	qglGenTextures(1, &volume);
	GL_BindForUpload(GL_TEXTURE0, GL_TEXTURE_3D, volume);
	qglTexImage3D(GL_TEXTURE_3D, 0, internalFormat, resolution, resolution, resolution, 0, format, GL_UNSIGNED_BYTE, NULL);
	qglTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	qglTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	qglTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	qglTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	qglTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);

	CloudsTarget(slice);
	qglViewport(0, 0, resolution, resolution);
	qglScissor(0, 0, resolution, resolution);
	GLSL_BindProgram(&tr.cloudsBakeShader);
	CloudsInt(p, "u_BakeMode", mode);

	for(z = 0; z < resolution; z++) {
		CloudsFloat(p, "uSliceZ", (float)z / resolution);
		CloudsQuad();
		GL_BindForUpload(GL_TEXTURE0, GL_TEXTURE_3D, volume);
		s_cl.copyTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, z, 0, 0, resolution, resolution);
	}

	GL_BindForUpload(GL_TEXTURE0, GL_TEXTURE_3D, volume);
	qglGenerateMipmap(GL_TEXTURE_3D);

	qglDeleteTextures(1, &slice);
	GL_BindNullTextures();

	return volume;
}

static void CloudsUpdateNoise(void) {
	const shaderProgram_t* p = &tr.cloudsBakeShader;
	int noiseRes = (int)Com_Clamp(32, 256, s_cv[CV_NOISERES]->integer);
	int detailRes = (int)Com_Clamp(8, 128, s_cv[CV_DETAILRES]->integer);
	int key = 0, i, start;

	for(i = CV_NOISEREPEAT1; i <= CV_DETAILSEED; i++) key += s_cv[i]->modificationCount;

	if(s_cl.noiseTex && key == s_cl.noiseKey && noiseRes == s_cl.noiseRes && detailRes == s_cl.detailRes) return;

	start = ri.Milliseconds();
	CloudsDeleteTexture(&s_cl.noiseTex);
	CloudsDeleteTexture(&s_cl.detailTex);
	GL_BindNullTextures();

	CloudsFloat(p, "uRepeat1", CloudsValue(CV_NOISEREPEAT1));
	CloudsFloat(p, "uScale1", CloudsValue(CV_NOISESCALE1));
	CloudsFloat(p, "uSeed1", CloudsValue(CV_NOISESEED1));
	CloudsFloat(p, "uRepeat2", CloudsValue(CV_NOISEREPEAT2));
	CloudsFloat(p, "uScale2", CloudsValue(CV_NOISESCALE2));
	CloudsFloat(p, "uSeed2", CloudsValue(CV_NOISESEED2));
	CloudsFloat(p, "uMixStrength", CloudsValue(CV_NOISEMIX));
	CloudsFloat(p, "uErosion", CloudsValue(CV_NOISEEROSION));
	CloudsFloat(p, "uContrast", CloudsValue(CV_NOISECONTRAST));
	CloudsFloat(p, "uScaleR", CloudsValue(CV_DETAILFREQ1));
	CloudsFloat(p, "uScaleG", CloudsValue(CV_DETAILFREQ2));
	CloudsFloat(p, "uScaleB", CloudsValue(CV_DETAILFREQ3));
	CloudsFloat(p, "uSeed", CloudsValue(CV_DETAILSEED));

	s_cl.noiseTex = CloudsBakeVolume(0, noiseRes, GL_R8, GL_RED);
	s_cl.detailTex = CloudsBakeVolume(1, detailRes, GL_RGBA8, GL_RGBA);

	s_cl.noiseRes = noiseRes;
	s_cl.detailRes = detailRes;
	s_cl.noiseKey = key;

	ri.Printf(PRINT_DEVELOPER, "clouds: baked %d^3 + %d^3 noise in %d msec\n", noiseRes, detailRes, ri.Milliseconds() - start);
}

static void CloudsUpdateWeather(void) {
	const shaderProgram_t* p = &tr.cloudsBakeShader;
	int key = 0, i;

	for(i = CV_WEATHERSEED; i <= CV_TYPEOFFSET; i++) key += s_cv[i]->modificationCount;

	if(s_cl.weatherTex && key == s_cl.weatherKey) return;

	if(!s_cl.weatherTex) s_cl.weatherTex = CloudsCreateTexture2D(CLOUDS_WEATHER_SIZE, CLOUDS_WEATHER_SIZE, GL_RGBA16F, GL_RGBA, GL_FLOAT, NULL, GL_LINEAR, GL_REPEAT);

	CloudsTarget(s_cl.weatherTex);
	qglViewport(0, 0, CLOUDS_WEATHER_SIZE, CLOUDS_WEATHER_SIZE);
	qglScissor(0, 0, CLOUDS_WEATHER_SIZE, CLOUDS_WEATHER_SIZE);
	GLSL_BindProgram(&tr.cloudsBakeShader);
	CloudsInt(p, "u_BakeMode", 2);
	CloudsFloat(p, "uWScaleR", CloudsValue(CV_WEATHERSCALE));
	CloudsFloat(p, "uSeedR", CloudsValue(CV_WEATHERSEED));
	CloudsFloat(p, "uPersistR", CloudsValue(CV_WEATHERPERSIST));
	CloudsVec2(p, "uOffsetR", 0, 0);
	CloudsFloat(p, "uWScaleG", CloudsValue(CV_TYPESCALE));
	CloudsFloat(p, "uSeedG", CloudsValue(CV_TYPESEED));
	CloudsFloat(p, "uPersistG", CloudsValue(CV_TYPEPERSIST));
	CloudsVec2(p, "uOffsetG", CloudsValue(CV_TYPEOFFSET), 0);
	CloudsQuad();

	s_cl.weatherKey = key;
}

static void CloudsCreateBlueNoise(void) {
	byte* pic = NULL;
	int width = 0, height = 0, x, y;
	GLenum picFormat = GL_RGBA8;
	int numMips = 0;

	R_LoadImage("textures/clouds/bluenoise.png", &pic, &width, &height, &picFormat, &numMips);

	if(pic && picFormat == GL_RGBA8 && width > 0 && height > 0) {
		s_cl.blueTex = CloudsCreateTexture2D(width, height, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, pic, GL_NEAREST, GL_REPEAT);
		ri.Free(pic);
		return;
	}

	if(pic) ri.Free(pic);
	ri.Printf(PRINT_WARNING, "clouds: textures/clouds/bluenoise.png not found, using interleaved gradient noise\n");

	pic = ri.Malloc(256 * 256 * 4);
	for(y = 0; y < 256; y++) {
		for(x = 0; x < 256; x++) {
			float f = 0.06711056f * x + 0.00583715f * y;
			f = 52.9829189f * (f - floor(f));
			f -= floor(f);
			pic[(y * 256 + x) * 4 + 0] = pic[(y * 256 + x) * 4 + 1] = pic[(y * 256 + x) * 4 + 2] = (byte)(f * 255.0f);
			pic[(y * 256 + x) * 4 + 3] = 255;
		}
	}
	s_cl.blueTex = CloudsCreateTexture2D(256, 256, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, pic, GL_NEAREST, GL_REPEAT);
	ri.Free(pic);
}

// ---------------------------------------------------------------------------
// per frame
// ---------------------------------------------------------------------------

static void CloudsAdvanceTime(void) {
	int time = backEnd.refdef.time;
	float dt = 0.0f;
	int i;

	if(s_cl.lastTime >= 0) dt = Com_Clamp(0.0f, 0.5f, (time - s_cl.lastTime) * 0.001f);
	s_cl.lastTime = time;

	// speed > 0 moves the clouds towards +axis, so the noise offset goes the other way
	for(i = 0; i < 3; i++) s_cl.wind[i] = fmod(s_cl.wind[i] - CloudsValue((cloudCvar_t)(CV_SPEEDX + i)) * dt, 1000.0);

	s_cl.weather[0] = fmod(s_cl.weather[0] + CloudsValue(CV_WEATHERSPEEDX) * dt, 1.0);
	s_cl.weather[1] = fmod(s_cl.weather[1] + CloudsValue(CV_WEATHERSPEEDY) * dt, 1.0);
}

static void CloudsCameraPosition(double camera[3]) {
	double altitude = 10.0 + backEnd.refdef.vieworg[2] * CLOUDS_UNIT_METERS;

	camera[0] = backEnd.refdef.vieworg[0] * CLOUDS_UNIT_METERS;
	camera[1] = altitude < 2.0 ? 2.0 : altitude;
	camera[2] = backEnd.refdef.vieworg[1] * CLOUDS_UNIT_METERS;
}

// everything sampleCloud() needs; used by both the sky map and the shadow map
static void CloudsSetCommon(const shaderProgram_t* p, const double camera[3]) {
	float cloudScale = CLOUDS_BASE_SCALE / MAX(CloudsValue(CV_SIZE), 0.01f);
	float noiseScale = CLOUDS_GLOBAL_SCALE * cloudScale;
	vec3_t sun;
	int i;

	for(i = 0; i < CV_COUNT; i++) {
		if(s_info[i].uniform) CloudsFloat(p, s_info[i].uniform, s_cv[i]->value);
	}

	CloudsInt(p, "uTexture", 0);
	CloudsInt(p, "uDetailTexture", 1);
	CloudsInt(p, "tWeatherMap", 2);
	CloudsInt(p, "tBlueNoise", 3);
	CloudsInt(p, "tPreviousCloud", 4);

	CloudsFloat(p, "uCloudScale", cloudScale);
	CloudsFloat(p, "uGlobalScaleFactor", CLOUDS_GLOBAL_SCALE);
	// the map offset is given in meters and is Z-up, the noise is Y-up
	CloudsVec3(p, "uWindOffset",
	           s_cl.wind[0] - CloudsValue(CV_OFFSETX) * noiseScale,
	           s_cl.wind[2],
	           s_cl.wind[1] - CloudsValue(CV_OFFSETY) * noiseScale);

	VectorCopy(backEnd.refdef.sunDir, sun);
	VectorNormalize(sun);
	CloudsVec3(p, "uSunDirection", sun[0], sun[2], sun[1]);

	CloudsVec3(p, "uPlanetCenter", -camera[0], -camera[1] - CLOUDS_PLANET_RADIUS, -camera[2]);
	CloudsFloat(p, "uPlanetRadius", CLOUDS_PLANET_RADIUS);

	CloudsVec2(p, "uWeatherOffset", s_cl.weather[0], s_cl.weather[1]);
	CloudsFloat(p, "uWeatherPoleTilt", DEG2RAD(CloudsValue(CV_WEATHERTILT)));
}

static void CloudsBindVolumes(void) {
	GL_BindMultiTexture(GL_TEXTURE0, GL_TEXTURE_3D, s_cl.noiseTex);
	GL_BindMultiTexture(GL_TEXTURE1, GL_TEXTURE_3D, s_cl.detailTex);
	GL_BindMultiTexture(GL_TEXTURE2, GL_TEXTURE_2D, s_cl.weatherTex);
	GL_BindMultiTexture(GL_TEXTURE3, GL_TEXTURE_2D, s_cl.blueTex);
}

static void CloudsBeginRefresh(void) {
	const shaderProgram_t* p = &tr.cloudsShader;
	float golden = 0.61803398875f;
	int n = s_cl.generation + 1;
	double delta[3];
	int i;

	CloudsCameraPosition(s_cl.snapBuild.camera);
	CloudsSetCommon(p, s_cl.snapBuild.camera);

	for(i = 0; i < 3; i++) delta[i] = s_cl.generation ? s_cl.snapBuild.camera[i] - s_cl.snapCur.camera[i] : 0.0;
	CloudsVec3(p, "uCameraDelta", delta[0], delta[1], delta[2]);

	CloudsFloat(p, "uAtmosphereRadius", CLOUDS_PLANET_RADIUS + CLOUDS_ATMOSPHERE);
	CloudsVec3(p, "uRayleighCoeff", 5.802e-6f, 13.558e-6f, 33.100e-6f);
	CloudsVec3(p, "uMieCoeff", 3.996e-6f, 3.996e-6f, 3.996e-6f);
	CloudsVec3(p, "uOzoneCoeff", 0.650e-6f, 1.881e-6f, 0.085e-6f);
	CloudsFloat(p, "uRayleighScaleHeight", 8000.0f);
	CloudsFloat(p, "uMieScaleHeight", 1200.0f);

	CloudsVec2(p, "uBlueNoiseOffset", fmod(n * golden, 1.0f), fmod(n * golden * 0.754877666f, 1.0f));
	CloudsFloat(p, "uBlendFactor", s_cl.generation ? Com_Clamp(0.0f, 0.97f, CloudsValue(CV_BLEND)) : 0.0f);
}

// renders one tile of the map under construction, rotates the maps after the last one
static void CloudsRenderTile(void) {
	int grid = s_cl.grid;
	int x, y, x0, y0, x1, y1;

	if(s_cl.tile == 0) CloudsBeginRefresh();

	x = s_cl.tile % grid;
	y = s_cl.tile / grid;
	x0 = x * s_cl.mapRes / grid;
	y0 = y * s_cl.mapRes / grid;
	x1 = (x + 1) * s_cl.mapRes / grid;
	y1 = (y + 1) * s_cl.mapRes / grid;

	CloudsTarget(s_cl.map[s_cl.build]);
	// full viewport, so gl_FragCoord and texture coordinates do not depend on the tile
	qglViewport(0, 0, s_cl.mapRes, s_cl.mapRes);
	qglScissor(x0, y0, x1 - x0, y1 - y0);

	GLSL_BindProgram(&tr.cloudsShader);
	CloudsBindVolumes();
	GL_BindMultiTexture(GL_TEXTURE4, GL_TEXTURE_2D, s_cl.map[s_cl.cur]);
	CloudsQuad();

	s_cl.tile++;
	if(s_cl.tile >= grid * grid) {
		int old = s_cl.prev;

		s_cl.prev = s_cl.cur;
		s_cl.cur = s_cl.build;
		s_cl.build = old;
		s_cl.snapCur = s_cl.snapBuild;
		s_cl.tile = 0;
		s_cl.generation++;
	}
}

static void CloudsUpdateSkyMap(void) {
	int resolution = (int)Com_Clamp(128, MIN(4096, glConfig.maxTextureSize), s_cv[CV_RESOLUTION]->integer);
	int grid = (int)Com_Clamp(1, 16, s_cv[CV_UPDATE]->integer);
	int i;

	if(resolution != s_cl.mapRes) {
		for(i = 0; i < 3; i++) CloudsDeleteTexture(&s_cl.map[i]);
		GL_BindNullTextures();
		for(i = 0; i < 3; i++) {
			s_cl.map[i] = CloudsCreateTexture2D(resolution, resolution, GL_RGBA16F, GL_RGBA, GL_FLOAT, NULL, GL_LINEAR, GL_CLAMP_TO_EDGE);
			CloudsClearTarget(s_cl.map[i], resolution, resolution, 0.0f);
		}
		s_cl.mapRes = resolution;
		s_cl.generation = 0;
		s_cl.tile = 0;
	}

	if(grid != s_cl.grid) {
		s_cl.grid = grid;
		s_cl.tile = 0;
	}

	if(!s_cl.generation) {
		// first use: one complete map right away, no black sky while it fills
		do CloudsRenderTile(); while(s_cl.tile);
	} else if(tr.frameCount - s_cl.skyFrame <= 2) {
		// no sky on screen (indoors) - no work
		CloudsRenderTile();
	}

	if(s_cl.generation < 2 || s_cl.grid == 1)
		s_cl.blend = 1.0f;
	else
		s_cl.blend = (float)s_cl.tile / (s_cl.grid * s_cl.grid);
}

static void CloudsUpdateShadowMap(void) {
	const shaderProgram_t* p = &tr.cloudsShadowShader;
	int resolution = (int)Com_Clamp(64, 2048, s_cv[CV_SHADOWRES]->integer);
	int interval = MAX(1, s_cv[CV_SHADOWUPDATE]->integer);
	float size, texel, area[4];
	double camera[3];

	if(!s_cv[CV_SHADOWS]->integer || !r_shadows->integer) {
		s_cl.shadowValid = false;
		return;
	}

	if(resolution != s_cl.shadowRes) {
		CloudsDeleteTexture(&s_cl.shadowTex);
		GL_BindNullTextures();
		s_cl.shadowTex = CloudsCreateTexture2D(resolution, resolution, GL_R8, GL_RED, GL_UNSIGNED_BYTE, NULL, GL_LINEAR, GL_CLAMP_TO_EDGE);
		s_cl.shadowRes = resolution;
		s_cl.shadowValid = false;
	}

	if(s_cl.shadowValid && (tr.frameCount % interval)) return;

	size = MAX(1024.0f, CloudsValue(CV_SHADOWDIST));
	texel = size / resolution;

	// snapped to texels, so the shadows do not crawl when the camera moves
	area[0] = floor(backEnd.refdef.vieworg[0] / texel) * texel;
	area[1] = floor(backEnd.refdef.vieworg[1] / texel) * texel;
	area[2] = size;
	area[3] = CLOUDS_UNIT_METERS * MAX(0.0f, CloudsValue(CV_SHADOWSCALE));

	CloudsCameraPosition(camera);
	CloudsSetCommon(p, camera);
	CloudsVec4(p, "u_ShadowArea", area);
	CloudsVec3(p, "u_ShadowOrigin", -camera[0], 0.0f, -camera[2]);
	CloudsFloat(p, "u_ShadowSteps", Com_Clamp(4, 128, CloudsValue(CV_SHADOWSTEPS)));

	CloudsTarget(s_cl.shadowTex);
	qglViewport(0, 0, resolution, resolution);
	qglScissor(0, 0, resolution, resolution);
	GLSL_BindProgram(&tr.cloudsShadowShader);
	CloudsBindVolumes();
	CloudsQuad();

	s_cl.shadowArea[0] = area[0];
	s_cl.shadowArea[1] = area[1];
	s_cl.shadowArea[2] = 1.0f / size;
	VectorCopy(backEnd.refdef.sunDir, s_cl.shadowSun);
	VectorNormalize(s_cl.shadowSun);
	s_cl.shadowSun[3] = backEnd.refdef.vieworg[2];
	s_cl.shadowValid = true;
}

/*
Called for every 3D view, does its work on the first world view of the frame.
The caller sets its own framebuffer, viewport and scissor afterwards.
*/
void RB_CloudsUpdate(void) {
	GLuint oldFbo;

	if(!CloudsEnabled() || !tr.world || (backEnd.refdef.rdflags & RDF_NOWORLDMODEL)) return;
	if(s_cl.updateFrame == tr.frameCount) return;
	s_cl.updateFrame = tr.frameCount;

	if(!s_cl.copyTexSubImage3D) {
		s_cl.copyTexSubImage3D = (copyTexSubImage3D_t)SDL_GL_GetProcAddress("glCopyTexSubImage3D");
		if(!s_cl.copyTexSubImage3D) return;
	}

	oldFbo = glState.currentFBO ? glState.currentFBO->frameBuffer : 0;

	GL_State(GLS_DEPTHTEST_DISABLE);
	GL_Cull(CT_TWO_SIDED);

	if(!s_cl.blueTex) CloudsCreateBlueNoise();
	CloudsUpdateNoise();
	CloudsUpdateWeather();
	CloudsAdvanceTime();
	CloudsUpdateSkyMap();
	CloudsUpdateShadowMap();

	GL_BindFramebuffer(GL_FRAMEBUFFER, oldFbo);
	GL_State(GLS_DEFAULT);
}

// ---------------------------------------------------------------------------
// consumers
// ---------------------------------------------------------------------------

/* Binds the cloud maps to the procedural sky program (which must be linked). */
void RB_CloudsBindSky(void) {
	static const char* names[7] = {"u_CloudMapPrev", "u_CloudMap", "u_CloudBlend", "u_CloudsEnabled", "u_CloudColor", "u_CloudExposure", "u_CloudHorizonFade"};
	GLuint program = tr.proceduralSkyShader.program;
	bool show = CloudsEnabled() && s_cl.generation > 0;
	int flags = backEnd.viewParms.flags;
	float color[3] = {1.0f, 1.0f, 1.0f};
	int i;

	if(s_cl.skyProgram != program) {
		s_cl.skyProgram = program;
		for(i = 0; i < 7; i++) s_cl.skyLoc[i] = qglGetUniformLocation(program, names[i]);
	}

	s_cl.skyFrame = tr.frameCount;

	if(show) {
		if(flags & VPF_CUBEMAP)
			show = s_cv[CV_CUBEMAPS]->integer != 0;
		else if((flags & VPF_WATERREFLECTION) || backEnd.viewParms.isReflected)
			show = s_cv[CV_REFLECTIONS]->integer != 0;
	}

	qglProgramUniform1iEXT(program, s_cl.skyLoc[3], show ? 1 : 0);
	if(!show) return;

	sscanf(s_cv[CV_COLOR]->string, "%f %f %f", &color[0], &color[1], &color[2]);

	GL_BindMultiTexture(GL_TEXTURE0, GL_TEXTURE_2D, s_cl.map[s_cl.generation < 2 ? s_cl.cur : s_cl.prev]);
	GL_BindMultiTexture(GL_TEXTURE1, GL_TEXTURE_2D, s_cl.map[s_cl.cur]);

	qglProgramUniform1iEXT(program, s_cl.skyLoc[0], 0);
	qglProgramUniform1iEXT(program, s_cl.skyLoc[1], 1);
	qglProgramUniform1fEXT(program, s_cl.skyLoc[2], s_cl.blend);
	qglProgramUniform3fEXT(program, s_cl.skyLoc[4], color[0], color[1], color[2]);
	qglProgramUniform1fEXT(program, s_cl.skyLoc[5], MAX(0.0f, CloudsValue(CV_EXPOSURE)));
	qglProgramUniform1fEXT(program, s_cl.skyLoc[6], CloudsValue(CV_HORIZONFADE));
}

/* Cloud shadows are multiplied into the sun shadow mask. */
void RB_CloudsBindShadow(const shaderProgram_t* program) {
	float area[4] = {0.0f, 0.0f, 0.0f, 0.0f};

	if(CloudsEnabled() && s_cv[CV_SHADOWS]->integer && s_cl.shadowValid) {
		VectorCopy4(s_cl.shadowArea, area);
		area[3] = Com_Clamp(0.0f, 1.0f, CloudsValue(CV_SHADOWSTRENGTH));

		GL_BindMultiTexture(GL_TEXTURE0 + TB_NORMALMAP, GL_TEXTURE_2D, s_cl.shadowTex);
		CloudsInt(program, "u_CloudShadowMap", TB_NORMALMAP);
		CloudsVec4(program, "u_CloudShadowSun", s_cl.shadowSun);
	}

	CloudsVec4(program, "u_CloudShadowArea", area);
}

/* Clouds in front of the sun also cut off the sun rays. */
void RB_CloudsMaskSunRays(void) {
	const shaderProgram_t* p = &tr.cloudsSunMaskShader;
	const viewParms_t* view = &backEnd.viewParms;
	vec3_t left, up;

	if(!CloudsEnabled() || !s_cv[CV_SUNRAYS]->integer || !s_cl.generation || !backEnd.skyRenderedThisView) return;
	if(view->isPortal || (view->flags & (VPF_CUBEMAP | VPF_WATERREFLECTION))) return;

	VectorScale(view->or.axis[1], tan(view->fovX * M_PI / 360.0f), left);
	VectorScale(view->or.axis[2], tan(view->fovY * M_PI / 360.0f), up);

	GL_State(GLS_DEPTHTEST_DISABLE | GLS_SRCBLEND_ZERO | GLS_DSTBLEND_SRC_COLOR);
	GL_Cull(CT_TWO_SIDED);
	GLSL_BindProgram(&tr.cloudsSunMaskShader);
	GL_BindMultiTexture(GL_TEXTURE0, GL_TEXTURE_2D, s_cl.map[s_cl.cur]);

	CloudsInt(p, "u_CloudMap", 0);
	CloudsFloat(p, "u_CloudThreshold", MAX(0.01f, CloudsValue(CV_SUNRAYSLIMIT)));
	CloudsVec3(p, "u_ViewForward", view->or.axis[0][0], view->or.axis[0][1], view->or.axis[0][2]);
	CloudsVec3(p, "u_ViewLeft", left[0], left[1], left[2]);
	CloudsVec3(p, "u_ViewUp", up[0], up[1], up[2]);

	CloudsQuad();
	GL_State(GLS_DEFAULT);
}
