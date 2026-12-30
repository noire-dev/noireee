/*
===========================================================================
tr_env.c - environment: day cycle, weather, rain, 3D skybox shadows

Front end (R_Env*): once per world scene computes tr.env from the cvars and
renders the two orthographic depth maps (rain from above, mini world from the
sun). Back end (RB_Env*): screen space passes that use the view depth.

The game only has to set cvars: r_dayCycleTime and r_weather.
===========================================================================
*/
#ifdef USE_INTERNAL_SDL_HEADERS
#include "SDL.h"
#else
#include <SDL.h>
#endif

#include "tr_local.h"
#include "tr_dsa.h"

fxDepth_t fxDepth;

// ---------------------------------------------------------------------------
// cvars
// ---------------------------------------------------------------------------

#define ENV_CVARS(X) \
	/* day cycle */ \
	X(DAYCYCLE, "r_dayCycle", "0") \
	X(DAYSPEED, "r_dayCycleSpeed", "1") \
	X(DAYTIME, "r_dayCycleTime", "12") \
	X(SUNRISE, "r_daySunrise", "6") \
	X(SUNSET, "r_daySunset", "19.5") \
	X(SUNELEVATION, "r_daySunElevation", "62") \
	X(SUNAZIMUTH, "r_daySunAzimuth", "0") \
	X(SHADOWSTEP, "r_dayShadowStep", "0.5") \
	X(WORLDTINT, "r_dayWorldTint", "1") \
	X(T_NIGHTEND, "r_dayTimeNightEnd", "4.5") \
	X(T_MORNING, "r_dayTimeMorning", "6.5") \
	X(T_DAYSTART, "r_dayTimeDayStart", "9") \
	X(T_DAYEND, "r_dayTimeDayEnd", "16.5") \
	X(T_EVENING, "r_dayTimeEvening", "18.75") \
	X(T_NIGHTSTART, "r_dayTimeNightStart", "20.5") \
	/* sky */ \
	X(GROUNDCOLOR, "r_skyGroundColor", "0.45 0.42 0.38") \
	X(HORIZONHAZE, "r_skyHorizonHaze", "0.35") \
	X(SUNSETGLOW, "r_skySunsetGlow", "1") \
	X(HALOSTRENGTH, "r_skyHaloStrength", "0.8") \
	X(HALOSIZE, "r_skyHaloSize", "1") \
	X(MOONSIZE, "r_skyMoonSize", "1.2") \
	X(STARS, "r_skyStars", "1") \
	X(STARSDAY, "r_skyStarsDay", "0") \
	X(STARSDENSITY, "r_skyStarsDensity", "0.12") \
	X(STARSSIZE, "r_skyStarsSize", "1") \
	X(STARSBRIGHTNESS, "r_skyStarsBrightness", "1") \
	X(STARSTWINKLE, "r_skyStarsTwinkle", "0.35") \
	X(STARSCOLOR, "r_skyStarsColor", "1 1 1") \
	X(STARSSPEED, "r_skyStarsSpeed", "0.002") \
	X(SUNRAYSCOLOR, "r_sunRaysColorize", "1") \
	/* weather */ \
	X(WEATHER, "r_weather", "1") \
	X(TRANSITION, "r_weatherTransition", "12") \
	X(LIGHTNINGPOWER, "r_weatherLightningIntensity", "4") \
	/* rain */ \
	X(PARTICLES, "r_rainParticles", "6000") \
	X(RADIUS, "r_rainRadius", "700") \
	X(HEIGHT, "r_rainHeight", "600") \
	X(FALLSPEED, "r_rainSpeed", "950") \
	X(LENGTH, "r_rainLength", "28") \
	X(WIDTH, "r_rainWidth", "0.35") \
	X(OPACITY, "r_rainOpacity", "0.45") \
	X(WINDX, "r_rainWindX", "60") \
	X(WINDY, "r_rainWindY", "25") \
	X(OVERLAY, "r_rainOverlay", "0.6") \
	X(WETNESS, "r_rainWetness", "1") \
	X(PUDDLES, "r_rainPuddles", "0.8") \
	X(DARKENING, "r_rainDarkening", "0.3") \
	X(REFLECTIONS, "r_rainReflections", "1") \
	X(RIPPLES, "r_rainRipples", "1") \
	X(MAPSIZE, "r_rainMapSize", "4096") \
	/* 3D skybox */ \
	X(SKYSHADOW, "r_shadowSkybox", "1") \
	X(SKYSHADOWSTRENGTH, "r_shadowSkyboxStrength", "0.55")

#define X_ENUM(id, name, def) EV_##id,
typedef enum { ENV_CVARS(X_ENUM) EV_COUNT } envCvar_t;
#undef X_ENUM

#define X_NAME(id, name, def) {name, def},
static const struct {
	const char* name;
	const char* def;
} s_info[EV_COUNT] = {ENV_CVARS(X_NAME)};
#undef X_NAME

static cvar_t* s_cv[EV_COUNT];

// ---- four times of day -----------------------------------------------------
enum { DAY_MORNING, DAY_DAY, DAY_EVENING, DAY_NIGHT, DAY_KEYS };
enum { DP_SKYTOP, DP_HORIZON, DP_SUNCOLOR, DP_CLOUDCOLOR, DP_WORLDCOLOR, DP_COLORS, DP_SUNINTENSITY = DP_COLORS, DP_SKYBRIGHTNESS, DP_CLOUDBRIGHTNESS, DP_HALO, DP_COUNT };

static const char* s_dayNames[DAY_KEYS] = {"Morning", "Day", "Evening", "Night"};
static const char* s_dayParams[DP_COUNT] = {"SkyTop", "SkyHorizon", "SunColor", "CloudColor", "WorldColor", "SunIntensity", "SkyBrightness", "CloudBrightness", "Halo"};
static const char* s_dayDefaults[DAY_KEYS][DP_COUNT] = {
    {"0.24 0.42 0.72", "0.96 0.72 0.56", "1.0 0.72 0.45", "1.0 0.88 0.82", "0.92 0.84 0.80", "0.7", "1.0", "0.9", "1.2"},
    {"0.16 0.37 0.76", "0.66 0.80 0.94", "1.0 0.96 0.88", "1 1 1", "1 1 1", "1.0", "1.0", "1.0", "0.7"},
    {"0.20 0.24 0.52", "0.98 0.54 0.30", "1.0 0.50 0.22", "1.0 0.74 0.62", "0.90 0.71 0.62", "0.6", "1.0", "0.85", "1.5"},
    {"0.010 0.018 0.048", "0.060 0.095 0.175", "0.55 0.65 0.90", "0.45 0.54 0.80", "0.42 0.50 0.72", "0.2", "1.0", "0.8", "0.35"},
};

// ---- weather ---------------------------------------------------------------
enum { WEATHER_CLEAR, WEATHER_NORMAL, WEATHER_OVERCAST, WEATHER_STORM, WEATHER_RAIN, WEATHER_TYPES };
enum { WP_COVERAGE, WP_FILL, WP_DENSITY, WP_SIZE, WP_SUN, WP_GREY, WP_WIND, WP_CLOUDBRIGHTNESS, WP_CIRRUS, WP_RAIN, WP_LIGHTNING, WP_SHADOWSOFT, WP_COUNT };

static const char* s_weatherNames[WEATHER_TYPES] = {"Clear", "Normal", "Overcast", "Storm", "Rain"};
static const char* s_weatherParams[WP_COUNT] = {"Coverage", "Fill", "Density", "Size", "Sun", "Grey", "Wind", "CloudBrightness", "Cirrus", "Rain", "Lightning", "ShadowSoft"};
static const char* s_weatherDefaults[WEATHER_TYPES][WP_COUNT] = {
    {"0", "0", "1", "1", "1.1", "0", "1", "1", "0.8", "0", "0", "0"},
    {"1", "0", "1", "1", "1", "0", "1", "1", "1", "0", "0", "0"},
    {"1.1", "0.75", "1.4", "1.2", "0.35", "0.8", "1.4", "0.75", "0", "0", "0", "0.75"},
    {"1.25", "0.9", "2.2", "1.35", "0.2", "0.9", "2.8", "0.45", "0", "1", "7", "0.85"},
    {"1.15", "0.85", "1.6", "1.25", "0.3", "0.85", "1.6", "0.65", "0", "0.7", "0", "0.8"},
};

typedef struct {
	cvar_t* cv;
	int parsed;  // modificationCount + 1
	vec3_t value;
} colorCvar_t;

static colorCvar_t s_day[DAY_KEYS][DP_COUNT];
static cvar_t* s_weather[WEATHER_TYPES][WP_COUNT];
static colorCvar_t s_skyTop, s_skyBottom, s_sunColor, s_ground, s_starsColor;

static struct {
	float time;
	int timeSeen;  // modificationCount of r_dayCycleTime
	int lastMs;
	double seconds;
	float weather[WP_COUNT];
	bool weatherReady;
	double nextStrike, strikeStart;
	vec3_t flashDir;

	int rainCell[3];
	int rainSize;
	vec3_t skyShadowDir;
	const world_t* world;

	GLuint depthFbo;
	GLuint sceneDepth, skyDepth;
	int depthWidth, depthHeight;
	GLuint emptyVao;
} s_env;

static float EnvValue(envCvar_t id) { return s_cv[id]->value; }

static const float* EnvColor(colorCvar_t* c) {
	if(c->parsed != c->cv->modificationCount + 1) {
		float v[3] = {0, 0, 0};
		int n = sscanf(c->cv->string, "%f %f %f", &v[0], &v[1], &v[2]);
		if(n == 1) v[1] = v[2] = v[0];
		VectorCopy(v, c->value);
		c->parsed = c->cv->modificationCount + 1;
	}
	return c->value;
}

static void EnvColorCvar(colorCvar_t* c, cvar_t* cv) {
	c->cv = cv;
	c->parsed = 0;
}

void R_EnvRegisterCvars(void) {
	int i, j;

	for(i = 0; i < EV_COUNT; i++) s_cv[i] = ri.Cvar_Get(s_info[i].name, s_info[i].def, CVAR_ARCHIVE);

	for(i = 0; i < DAY_KEYS; i++) {
		for(j = 0; j < DP_COUNT; j++) EnvColorCvar(&s_day[i][j], ri.Cvar_Get(va("r_day%s%s", s_dayNames[i], s_dayParams[j]), s_dayDefaults[i][j], CVAR_ARCHIVE));
	}
	for(i = 0; i < WEATHER_TYPES; i++) {
		for(j = 0; j < WP_COUNT; j++) s_weather[i][j] = ri.Cvar_Get(va("r_weather%s%s", s_weatherNames[i], s_weatherParams[j]), s_weatherDefaults[i][j], CVAR_ARCHIVE);
	}

	EnvColorCvar(&s_skyTop, r_skyTopColor);
	EnvColorCvar(&s_skyBottom, r_skyBottomColor);
	EnvColorCvar(&s_sunColor, r_sunColor);
	EnvColorCvar(&s_ground, s_cv[EV_GROUNDCOLOR]);
	EnvColorCvar(&s_starsColor, s_cv[EV_STARSCOLOR]);
}

// ---------------------------------------------------------------------------
// uniforms by name, with cached locations (also used by tr_clouds.c)
// ---------------------------------------------------------------------------

#define FX_LOCATIONS 2048
static struct {
	GLuint program;
	const char* name;  // string literals / static tables only: compared by pointer
	GLint location;
} s_locations[FX_LOCATIONS];

GLint R_FxLoc(const shaderProgram_t* p, const char* name) {
	unsigned int slot = (unsigned int)(((intptr_t)name >> 2) * 31 + p->program * 1031);
	int i;

	for(i = 0; i < FX_LOCATIONS; i++, slot++) {
		unsigned int s = slot % FX_LOCATIONS;

		if(!s_locations[s].name) {
			s_locations[s].program = p->program;
			s_locations[s].name = name;
			s_locations[s].location = qglGetUniformLocation(p->program, name);
			return s_locations[s].location;
		}
		if(s_locations[s].name == name && s_locations[s].program == p->program) return s_locations[s].location;
	}
	return qglGetUniformLocation(p->program, name);
}

void R_FxInt(const shaderProgram_t* p, const char* name, int v) {
	GLint loc = R_FxLoc(p, name);
	if(loc != -1) qglProgramUniform1iEXT(p->program, loc, v);
}

void R_FxFloat(const shaderProgram_t* p, const char* name, float v) {
	GLint loc = R_FxLoc(p, name);
	if(loc != -1) qglProgramUniform1fEXT(p->program, loc, v);
}

void R_FxVec2(const shaderProgram_t* p, const char* name, float x, float y) {
	GLint loc = R_FxLoc(p, name);
	if(loc != -1) qglProgramUniform2fEXT(p->program, loc, x, y);
}

void R_FxVec3(const shaderProgram_t* p, const char* name, float x, float y, float z) {
	GLint loc = R_FxLoc(p, name);
	if(loc != -1) qglProgramUniform3fEXT(p->program, loc, x, y, z);
}

void R_FxVec4(const shaderProgram_t* p, const char* name, float x, float y, float z, float w) {
	GLint loc = R_FxLoc(p, name);
	if(loc != -1) qglProgramUniform4fEXT(p->program, loc, x, y, z, w);
}

static void R_FxMat4(const shaderProgram_t* p, const char* name, const float* m) {
	GLint loc = R_FxLoc(p, name);
	if(loc != -1) qglProgramUniformMatrix4fvEXT(p->program, loc, 1, GL_FALSE, m);
}

// ---------------------------------------------------------------------------
// front end: time of day, weather, lightning
// ---------------------------------------------------------------------------

static float EnvSmooth(float a, float b, float x) {
	float t = Com_Clamp(0.0f, 1.0f, (x - a) / (b - a));
	return t * t * (3.0f - 2.0f * t);
}

static float EnvRandom(void) { return (rand() & 0x7fff) / 32767.0f; }

static void EnvDirection(float elevation, float azimuth, vec3_t out) {
	out[0] = cos(DEG2RAD(elevation)) * cos(DEG2RAD(azimuth));
	out[1] = cos(DEG2RAD(elevation)) * sin(DEG2RAD(azimuth));
	out[2] = sin(DEG2RAD(elevation));
}

// which two of the four times of day are mixed right now
static void EnvDayKeys(float time, int* from, int* to, float* mix) {
	float t[8];
	static const int key[8] = {DAY_NIGHT, DAY_NIGHT, DAY_MORNING, DAY_DAY, DAY_DAY, DAY_EVENING, DAY_NIGHT, DAY_NIGHT};
	int i;

	t[0] = 0.0f;
	for(i = 1; i < 7; i++) t[i] = MAX(t[i - 1], Com_Clamp(0.0f, 24.0f, EnvValue((envCvar_t)(EV_T_NIGHTEND + i - 1))));
	t[7] = 24.0f;

	for(i = 0; i < 6; i++) {
		if(time < t[i + 1]) break;
	}
	*from = key[i];
	*to = key[i + 1];
	*mix = (t[i + 1] > t[i]) ? EnvSmooth(t[i], t[i + 1], time) : 1.0f;
}

static void EnvBlendColor(int from, int to, float mix, int param, vec3_t out) {
	const float* a = EnvColor(&s_day[from][param]);
	const float* b = EnvColor(&s_day[to][param]);
	int i;

	for(i = 0; i < 3; i++) out[i] = a[i] + (b[i] - a[i]) * mix;
}

static float EnvBlend(int from, int to, float mix, int param) {
	float a = s_day[from][param].cv->value;
	float b = s_day[to][param].cv->value;

	return a + (b - a) * mix;
}

static void EnvAdvanceWeather(float dt) {
	int type = (int)Com_Clamp(0, WEATHER_TYPES - 1, s_cv[EV_WEATHER]->integer);
	float transition = MAX(0.0f, EnvValue(EV_TRANSITION));
	float k = (!s_env.weatherReady || transition <= 0.0f) ? 1.0f : Com_Clamp(0.0f, 1.0f, dt * 3.0f / transition);
	int i;

	for(i = 0; i < WP_COUNT; i++) s_env.weather[i] += (s_weather[type][i]->value - s_env.weather[i]) * k;
	s_env.weatherReady = true;
}

// random strikes, "weather[WP_LIGHTNING]" of them per minute, each a double flicker
static float EnvLightning(void) {
	float rate = s_env.weather[WP_LIGHTNING];
	double age;

	if(rate < 0.05f) {
		s_env.nextStrike = 0.0;
		s_env.strikeStart = -100.0;
		return 0.0f;
	}

	if(s_env.nextStrike <= 0.0 || s_env.nextStrike - s_env.seconds > 240.0) {
		s_env.nextStrike = s_env.seconds + 2.0 + EnvRandom() * 60.0f / rate;
	} else if(s_env.seconds >= s_env.nextStrike) {
		s_env.strikeStart = s_env.seconds;
		s_env.nextStrike = s_env.seconds + MAX(1.0f, -log(1.0f - 0.97f * EnvRandom()) * 60.0f / rate);
		EnvDirection(10.0f + 30.0f * EnvRandom(), 360.0f * EnvRandom(), s_env.flashDir);
	}

	age = s_env.seconds - s_env.strikeStart;
	if(age < 0.0 || age > 1.0) return 0.0f;
	return (float)(exp(-age / 0.07) + 0.7 * exp(-fabs(age - 0.19) / 0.05));
}

/*
Called for every world scene, after R_UpdateSkySun() and before RE_BeginScene():
fills tr.env and replaces the sun of the map with the sun of the current time.
*/
void R_EnvUpdate(const refdef_t* fd) {
	envState_t* env = &tr.env;
	float dt = 0.0f, grey, sunScale, mapSun, lightFade = 1.0f;
	float tint[3] = {1.0f, 1.0f, 1.0f};
	int i;

	if(s_env.world != tr.world) {
		// new map: the depth maps must be rendered again
		s_env.world = tr.world;
		env->rainValid = false;
		env->skyShadowValid = false;
		s_env.weatherReady = false;
		s_env.lastMs = fd->time;
	}

	dt = Com_Clamp(0.0f, 0.5f, (fd->time - s_env.lastMs) * 0.001f);
	s_env.lastMs = fd->time;
	s_env.seconds += dt;
	env->seconds = (float)fmod(s_env.seconds, 3600.0);

	EnvAdvanceWeather(dt);
	env->coverage = s_env.weather[WP_COVERAGE];
	env->coverageFill = s_env.weather[WP_FILL];
	env->density = s_env.weather[WP_DENSITY];
	env->cloudScale = MAX(0.05f, s_env.weather[WP_SIZE]);
	env->wind = s_env.weather[WP_WIND];
	env->overcast = Com_Clamp(0.0f, 1.0f, s_env.weather[WP_GREY]);
	env->cirrus = s_env.weather[WP_CIRRUS];
	env->rain = Com_Clamp(0.0f, 1.0f, s_env.weather[WP_RAIN]);
	env->flash = EnvLightning();
	VectorCopy(s_env.flashDir, env->flashDir);
	grey = env->overcast;

	env->dayCycle = s_cv[EV_DAYCYCLE]->integer != 0;

	if(env->dayCycle) {
		float sunrise = Com_Clamp(0.0f, 23.0f, EnvValue(EV_SUNRISE));
		float sunset = Com_Clamp(sunrise + 0.5f, 24.0f, EnvValue(EV_SUNSET));
		float maxElevation = Com_Clamp(5.0f, 89.0f, EnvValue(EV_SUNELEVATION));
		float speed = EnvValue(EV_DAYSPEED);
		float phase, elevation, azimuth, mix, step, amount;
		vec3_t color, world;
		int from, to;

		// the game (or the console) may set the time at any moment
		if(s_env.timeSeen != s_cv[EV_DAYTIME]->modificationCount + 1) {
			s_env.time = fmod(EnvValue(EV_DAYTIME), 24.0f);
			if(s_env.time < 0.0f) s_env.time += 24.0f;
			s_env.timeSeen = s_cv[EV_DAYTIME]->modificationCount + 1;
		}
		if(speed != 0.0f) {
			float diff;

			// speed = game minutes per real second
			s_env.time = fmod(s_env.time + dt * speed / 60.0f + 24.0f, 24.0f);
			diff = fabs(s_env.time - EnvValue(EV_DAYTIME));
			if(diff >= 0.05f && diff < 23.9f) {
				ri.Cvar_Set("r_dayCycleTime", va("%.3f", s_env.time));
				s_env.timeSeen = s_cv[EV_DAYTIME]->modificationCount + 1;
			}
		}

		if(s_env.time >= sunrise && s_env.time <= sunset) {
			phase = (s_env.time - sunrise) / (sunset - sunrise);
			elevation = maxElevation * sin(M_PI * phase);
			azimuth = EnvValue(EV_SUNAZIMUTH) + 180.0f * phase;
		} else {
			phase = fmod(s_env.time - sunset + 24.0f, 24.0f) / MAX(0.1f, 24.0f - (sunset - sunrise));
			elevation = -0.65f * maxElevation * sin(M_PI * phase);
			azimuth = EnvValue(EV_SUNAZIMUTH) + 180.0f + 180.0f * phase;
		}
		EnvDirection(elevation, azimuth, env->sunDir);
		VectorScale(env->sunDir, -1.0f, env->moonDir);

		env->sunVisibility = EnvSmooth(-0.05f, 0.03f, env->sunDir[2]);
		env->night = 1.0f - EnvSmooth(-0.16f, 0.04f, env->sunDir[2]);

		EnvDayKeys(s_env.time, &from, &to, &mix);
		EnvBlendColor(from, to, mix, DP_SKYTOP, env->skyTop);
		EnvBlendColor(from, to, mix, DP_HORIZON, env->skyHorizon);
		EnvBlendColor(from, to, mix, DP_SUNCOLOR, env->sunColor);
		EnvBlendColor(from, to, mix, DP_CLOUDCOLOR, env->cloudColor);
		EnvBlendColor(from, to, mix, DP_WORLDCOLOR, world);
		env->skyBrightness = r_skyBrightness->value * EnvBlend(from, to, mix, DP_SKYBRIGHTNESS);
		env->cloudBrightness = EnvBlend(from, to, mix, DP_CLOUDBRIGHTNESS);
		env->halo = EnvBlend(from, to, mix, DP_HALO);

		amount = Com_Clamp(0.0f, 1.0f, EnvValue(EV_WORLDTINT));
		for(i = 0; i < 3; i++) tint[i] = 1.0f + (world[i] - 1.0f) * amount;

		// the light comes from the sun by day and from the moon by night; both fade
		// out near the horizon so the switch is not visible
		lightFade = EnvSmooth(0.0f, 0.1f, fabs(env->sunDir[2]));
		elevation = fabs(elevation);
		if(env->sunDir[2] < 0.0f) azimuth += 180.0f;
		elevation = MAX(elevation, 4.0f);

		// quantized: the cascades are only redrawn when the light moved a step
		step = Com_Clamp(0.05f, 10.0f, EnvValue(EV_SHADOWSTEP));
		EnvDirection(floor(elevation / step + 0.5f) * step, floor(azimuth / step + 0.5f) * step, env->lightDir);

		// sun light of the map, recoloured
		mapSun = MAX(tr.sunLight[0], MAX(tr.sunLight[1], tr.sunLight[2]));
		if(mapSun <= 0.0f) mapSun = 200.0f;
		VectorCopy(env->sunColor, color);
		sunScale = EnvBlend(from, to, mix, DP_SUNINTENSITY) * lightFade;
		VectorScale(color, mapSun * sunScale, tr.sunLight);

		VectorCopy(env->sunDir, tr.sunDirection);
	} else {
		VectorCopy(tr.sunDirection, env->sunDir);
		VectorScale(tr.sunDirection, -1.0f, env->moonDir);
		VectorCopy(tr.sunDirection, env->lightDir);
		env->sunVisibility = 1.0f;
		env->night = 0.0f;
		VectorCopy(EnvColor(&s_skyTop), env->skyTop);
		VectorCopy(EnvColor(&s_skyBottom), env->skyHorizon);
		VectorCopy(EnvColor(&s_sunColor), env->sunColor);
		VectorSet(env->cloudColor, 1.0f, 1.0f, 1.0f);
		env->skyBrightness = r_skyBrightness->value;
		env->cloudBrightness = 1.0f;
		env->halo = EnvValue(EV_HALOSTRENGTH);
	}

	VectorCopy(EnvColor(&s_ground), env->skyGround);

	// weather on top of the time of day
	env->cloudBrightness *= s_env.weather[WP_CLOUDBRIGHTNESS];
	VectorScale(tr.sunLight, s_env.weather[WP_SUN], tr.sunLight);
	tint[0] *= 1.0f - 0.18f * grey;
	tint[1] *= 1.0f - 0.15f * grey;
	tint[2] *= 1.0f - 0.10f * grey;

	if(env->flash > 0.0f) {
		float power = env->flash * EnvValue(EV_LIGHTNINGPOWER);

		for(i = 0; i < 3; i++) {
			static const float white[3] = {0.85f, 0.9f, 1.0f};
			tr.sunLight[i] = tr.sunLight[i] * (1.0f + power) + white[i] * power * 40.0f;
			tint[i] += env->flash * 0.9f;
		}
	}
	VectorCopy(tint, env->worldTint);

	// how much light stays inside sun shadows: no shadows under a closed sky
	{
		float soft = MAX(Com_Clamp(0.0f, 1.0f, s_env.weather[WP_SHADOWSOFT]), MAX(env->night * 0.5f, 1.0f - lightFade));
		env->shadowFloor = r_sunAmbientScale->value + (1.0f - r_sunAmbientScale->value) * soft;
	}

	VectorCopy(fd->vieworg, env->mainOrigin);
}

/* Right after RE_BeginScene(): shadows use the quantized light direction. */
void R_EnvApplyRefdef(void) {
	if(tr.refdef.rdflags & (RDF_NOWORLDMODEL | RDF_SUNLIGHT)) return;

	VectorCopy(tr.env.lightDir, tr.refdef.sunDir);
	if(r_shadows->integer) tr.refdef.sunAmbCol[0] = tr.refdef.sunAmbCol[1] = tr.refdef.sunAmbCol[2] = tr.env.shadowFloor;
}

/*
Depth maps that the back end needs. Both are static geometry seen from a fixed
direction, so they are only rendered when something changes.
*/
void R_EnvRenderDepthViews(void) {
	vec3_t mins, maxs, up = {0.0f, 0.0f, 1.0f};
	int i, a;

	if(!glRefConfig.framebufferObject || !tr.world) return;

	// rain: the world strictly from above, around the player
	if(tr.env.rain > 0.01f && tr.rainDepthFbo) {
		int size = (int)Com_Clamp(1024, 65536, s_cv[EV_MAPSIZE]->integer);
		float cell = size / 8.0f;
		int c[3];

		c[0] = (int)floor(tr.refdef.vieworg[0] / cell);
		c[1] = (int)floor(tr.refdef.vieworg[1] / cell);
		c[2] = 0;

		if(!tr.env.rainValid || size != s_env.rainSize || c[0] != s_env.rainCell[0] || c[1] != s_env.rainCell[1]) {
			for(i = 0; i < 2; i++) {
				mins[i] = (c[i] + 0.5f) * cell - size * 0.5f;
				maxs[i] = (c[i] + 0.5f) * cell + size * 0.5f;
			}
			mins[2] = tr.world->bmodels[0].bounds[0][2];
			maxs[2] = tr.world->bmodels[0].bounds[1][2];

			R_RenderDepthView(tr.rainDepthFbo, up, mins, maxs, 0, tr.env.rainMvp);

			VectorCopy(c, s_env.rainCell);
			s_env.rainSize = size;
			tr.env.rainValid = true;
		}
	}

	// 3D skybox: the mini world seen from the light
	if(s_cv[EV_SKYSHADOW]->integer && tr.skyShadowFbo && tr.world->hasSkybox && r_3dsky->integer && tr.world->numSkyAreas > 0) {
		if(!tr.env.skyShadowValid || !VectorCompare(s_env.skyShadowDir, tr.env.lightDir)) {
			ClearBounds(mins, maxs);
			for(a = 0; a < tr.world->numSkyAreas; a++) {
				AddPointToBounds(tr.world->skyAreas[a].bounds[0], mins, maxs);
				AddPointToBounds(tr.world->skyAreas[a].bounds[1], mins, maxs);
			}

			R_RenderDepthView(tr.skyShadowFbo, tr.env.lightDir, mins, maxs, VPF_SKYSHADOW, tr.env.skyShadowMvp);

			VectorCopy(tr.env.lightDir, s_env.skyShadowDir);
			tr.env.skyShadowValid = true;
		}
	} else {
		tr.env.skyShadowValid = false;
	}
}

// ---------------------------------------------------------------------------
// back end
// ---------------------------------------------------------------------------

/* the view the player looks through */
bool RB_FxPlayerView(void) {
	const int other = VPF_SKYBOX3D | VPF_CUBEMAP | VPF_WATERREFLECTION | VPF_DEPTHSHADOW | VPF_SHADOWMAPS | VPF_DLIGHTSHADOW;

	return glRefConfig.framebufferObject && tr.world && !(backEnd.refdef.rdflags & RDF_NOWORLDMODEL) && !(backEnd.viewParms.flags & other) && !backEnd.viewParms.isPortal &&
	       !backEnd.viewParms.isReflected;
}

/* the 3D skybox pass of that view */
bool RB_FxSkyView(void) {
	const int other = VPF_CUBEMAP | VPF_WATERREFLECTION | VPF_DEPTHSHADOW | VPF_SHADOWMAPS | VPF_DLIGHTSHADOW;

	return glRefConfig.framebufferObject && tr.world && (backEnd.viewParms.flags & VPF_SKYBOX3D) && !(backEnd.viewParms.flags & other) && !backEnd.viewParms.isPortal &&
	       !backEnd.viewParms.isReflected;
}

void RB_FxQuad(void) {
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

// view ray basis: var_ViewDir has a forward component of exactly 1
void RB_FxViewVectors(const shaderProgram_t* p) {
	const viewParms_t* view = &backEnd.viewParms;
	vec3_t left, up;

	VectorScale(view->or.axis[1], tan(view->fovX * M_PI / 360.0f), left);
	VectorScale(view->or.axis[2], tan(view->fovY * M_PI / 360.0f), up);

	R_FxVec3(p, "u_ViewForward", view->or.axis[0][0], view->or.axis[0][1], view->or.axis[0][2]);
	R_FxVec3(p, "u_ViewLeft", left[0], left[1], left[2]);
	R_FxVec3(p, "u_ViewUp", up[0], up[1], up[2]);
}

static GLuint EnvDepthTexture(int width, int height) {
	GLuint texture;

	qglGenTextures(1, &texture);
	GL_BindForUpload(GL_TEXTURE0, GL_TEXTURE_2D, texture);
	qglTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	return texture;
}

// copies the depth of the current view into a texture that can be sampled
static void EnvCopyDepth(bool sky) {
	const viewParms_t* view = &backEnd.viewParms;
	GLuint source = glState.currentFBO ? glState.currentFBO->frameBuffer : 0;
	int width = tr.renderDepthImage ? tr.renderDepthImage->width : glConfig.vidWidth;
	int height = tr.renderDepthImage ? tr.renderDepthImage->height : glConfig.vidHeight;
	int x = view->viewportX, y = view->viewportY, w = view->viewportWidth, h = view->viewportHeight;
	GLuint texture;

	if(width != s_env.depthWidth || height != s_env.depthHeight || !s_env.sceneDepth) {
		if(s_env.sceneDepth) qglDeleteTextures(1, &s_env.sceneDepth);
		if(s_env.skyDepth) qglDeleteTextures(1, &s_env.skyDepth);
		GL_BindNullTextures();
		s_env.sceneDepth = EnvDepthTexture(width, height);
		s_env.skyDepth = EnvDepthTexture(width, height);
		s_env.depthWidth = width;
		s_env.depthHeight = height;
		fxDepth.skyValid = false;
	}
	texture = sky ? s_env.skyDepth : s_env.sceneDepth;

	if(tr.msaaResolveFbo) {
		// multisampled: only a blit can resolve it
		if(!s_env.depthFbo) {
			qglGenFramebuffers(1, &s_env.depthFbo);
			GL_BindFramebuffer(GL_FRAMEBUFFER, s_env.depthFbo);
			qglDrawBuffer(GL_NONE);
			{
				// depth only: older GL calls the FBO incomplete while a read buffer is set
				void(APIENTRY * readBuffer)(GLenum) = (void(APIENTRY*)(GLenum))SDL_GL_GetProcAddress("glReadBuffer");
				if(readBuffer) readBuffer(GL_NONE);
			}
		}
		GL_BindFramebuffer(GL_FRAMEBUFFER, s_env.depthFbo);
		qglFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texture, 0);
		GL_BindFramebuffer(GL_READ_FRAMEBUFFER, source);
		qglBlitFramebuffer(x, y, x + w, y + h, x, y, x + w, y + h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
		GL_BindFramebuffer(GL_FRAMEBUFFER, source);
	} else {
		GL_BindFramebuffer(GL_READ_FRAMEBUFFER, source);
		qglCopyTextureSubImage2DEXT(texture, GL_TEXTURE_2D, 0, x, y, x, y, w, h);
	}

	fxDepth.scene = s_env.sceneDepth;
	fxDepth.sky = s_env.skyDepth;
	fxDepth.rect[0] = x / (float)width;
	fxDepth.rect[1] = y / (float)height;
	fxDepth.rect[2] = w / (float)width;
	fxDepth.rect[3] = h / (float)height;
}

// depth related uniforms shared by the screen passes
void RB_FxDepthUniforms(const shaderProgram_t* p) {
	R_FxInt(p, "u_SceneDepth", 0);
	R_FxVec4(p, "u_DepthRect", fxDepth.rect[0], fxDepth.rect[1], fxDepth.rect[2], fxDepth.rect[3]);
	R_FxVec2(p, "u_Proj", fxDepth.proj[0], fxDepth.proj[1]);
	GL_BindMultiTexture(GL_TEXTURE0, GL_TEXTURE_2D, fxDepth.scene);
}

/*
End of the 3D skybox pass: keep its depth for the clouds, then darken the mini
world where the sun or a cloud does not reach it. One pass for both shadows.
*/
void RB_EnvSkyView(void) {
	const shaderProgram_t* p = &tr.envSkyShadowShader;
	bool sunShadow, tinted;
	float scale;
	int i;

	if(!RB_FxSkyView() || !p->program) return;

	EnvCopyDepth(true);
	fxDepth.skyProj[0] = backEnd.viewParms.projectionMatrix[10];
	fxDepth.skyProj[1] = backEnd.viewParms.projectionMatrix[14];
	// inside a func_sky area the mini world is seen 1:1
	scale = R_PointInSkyArea(tr.world, tr.env.mainOrigin) ? 1.0f : MAX(1.0f, tr.world->skyboxScale);
	fxDepth.skyProj[2] = scale;
	fxDepth.skyValid = true;

	sunShadow = s_cv[EV_SKYSHADOW]->integer && tr.env.skyShadowValid;
	tinted = false;
	for(i = 0; i < 3; i++) tinted = tinted || fabs(tr.env.worldTint[i] - 1.0f) > 0.002f;
	if(!sunShadow && !tinted && !RB_CloudsCastShadows()) return;

	GL_State(GLS_DEPTHTEST_DISABLE | GLS_SRCBLEND_ZERO | GLS_DSTBLEND_SRC_COLOR);
	GL_Cull(CT_TWO_SIDED);
	GLSL_BindProgram(&tr.envSkyShadowShader);

	RB_FxViewVectors(p);
	fxDepth.proj[0] = fxDepth.skyProj[0];
	fxDepth.proj[1] = fxDepth.skyProj[1];
	RB_FxDepthUniforms(p);
	// this view reads the depth that was copied into the sky texture
	GL_BindMultiTexture(GL_TEXTURE0, GL_TEXTURE_2D, fxDepth.sky);

	R_FxVec3(p, "u_ViewOrigin", backEnd.viewParms.or.origin[0], backEnd.viewParms.or.origin[1], backEnd.viewParms.or.origin[2]);
	R_FxVec3(p, "u_MainOrigin", tr.env.mainOrigin[0], tr.env.mainOrigin[1], tr.env.mainOrigin[2]);
	R_FxFloat(p, "u_SkyScale", scale);
	R_FxVec3(p, "u_LightDir", tr.env.lightDir[0], tr.env.lightDir[1], tr.env.lightDir[2]);
	R_FxVec3(p, "u_Tint", tr.env.worldTint[0], tr.env.worldTint[1], tr.env.worldTint[2]);

	R_FxInt(p, "u_MiniShadow", 1);
	R_FxFloat(p, "u_ShadowStrength", sunShadow ? Com_Clamp(0.0f, 1.0f, EnvValue(EV_SKYSHADOWSTRENGTH)) * (1.0f - tr.env.overcast) * (1.0f - 0.6f * tr.env.night) : 0.0f);
	if(tr.skyShadowDepthImage) GL_BindToTMU(tr.skyShadowDepthImage, 1);
	R_FxMat4(p, "u_MiniShadowMvp", tr.env.skyShadowMvp);

	RB_CloudsBindShadow(p);
	RB_FxQuad();

	GL_State(GLS_DEFAULT);
}

static bool EnvRaining(void) { return tr.env.rain > 0.01f && tr.env.rainValid && tr.rainDepthImage; }

static void EnvRainUniforms(const shaderProgram_t* p) {
	R_FxInt(p, "u_RainDepth", 1);
	GL_BindToTMU(tr.rainDepthImage, 1);
	R_FxMat4(p, "u_RainMvp", tr.env.rainMvp);
	R_FxVec3(p, "u_ViewOrigin", backEnd.viewParms.or.origin[0], backEnd.viewParms.or.origin[1], backEnd.viewParms.or.origin[2]);
	R_FxFloat(p, "u_Time", tr.env.seconds);
}

static void EnvWetPass(const shaderProgram_t* p, unsigned long blend) {
	bool cube = tr.cubemap && tr.cubemap->image;

	GL_State(GLS_DEPTHTEST_DISABLE | blend);
	GLSL_BindProgram((shaderProgram_t*)p);
	RB_FxViewVectors(p);
	RB_FxDepthUniforms(p);
	EnvRainUniforms(p);

	R_FxFloat(p, "u_Wetness", tr.env.rain * Com_Clamp(0.0f, 1.0f, EnvValue(EV_WETNESS)));
	R_FxFloat(p, "u_Puddles", Com_Clamp(0.0f, 1.0f, EnvValue(EV_PUDDLES)));
	R_FxFloat(p, "u_Darkening", Com_Clamp(0.0f, 0.8f, EnvValue(EV_DARKENING)));
	R_FxFloat(p, "u_Reflection", MAX(0.0f, EnvValue(EV_REFLECTIONS)));
	R_FxFloat(p, "u_Ripples", MAX(0.0f, EnvValue(EV_RIPPLES)));
	R_FxVec3(p, "u_SkyColor", tr.env.skyHorizon[0] * 0.8f, tr.env.skyHorizon[1] * 0.8f, tr.env.skyHorizon[2] * 0.85f);
	R_FxInt(p, "u_CubeMap", 2);
	R_FxFloat(p, "u_HasCubeMap", cube ? 1.0f : 0.0f);
	if(cube) GL_BindMultiTexture(GL_TEXTURE2, GL_TEXTURE_CUBE_MAP, tr.cubemap->image->texnum);

	RB_FxQuad();
}

/*
Player view, after the opaque surfaces and before the transparent ones:
wet surfaces first, then the clouds that are in front of the geometry.
*/
void RB_EnvMidView(void) {
	bool wet, clouds;

	if(!RB_FxPlayerView()) return;

	wet = EnvRaining() && tr.envWetShader.program && EnvValue(EV_WETNESS) > 0.0f;
	clouds = RB_CloudsWanted();
	if(!wet && !clouds) return;

	EnvCopyDepth(false);
	fxDepth.proj[0] = backEnd.viewParms.projectionMatrix[10];
	fxDepth.proj[1] = backEnd.viewParms.projectionMatrix[14];
	fxDepth.skyProj[3] = fxDepth.skyValid ? 1.0f : 0.0f;

	GL_Cull(CT_TWO_SIDED);
	if(wet) {
		EnvWetPass(&tr.envWetShader, GLS_SRCBLEND_ZERO | GLS_DSTBLEND_SRC_COLOR);
		if(EnvValue(EV_REFLECTIONS) > 0.0f) EnvWetPass(&tr.envWetAddShader, GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE);
	}
	if(clouds) RB_CloudsScreen();

	GL_State(GLS_DEFAULT);
}

/* Player view, after everything else: the falling rain. */
void RB_EnvLateView(void) {
	int count;

	if(!RB_FxPlayerView()) return;
	fxDepth.skyValid = false;  // the next frame's skybox pass writes it again

	if(!EnvRaining()) return;

	count = (int)(Com_Clamp(0, 100000, s_cv[EV_PARTICLES]->integer) * tr.env.rain);
	if(count > 0 && tr.envRainShader.program) {
		const shaderProgram_t* p = &tr.envRainShader;
		mat4_t viewProjection;

		Mat4Multiply(backEnd.viewParms.projectionMatrix, backEnd.viewParms.world.modelMatrix, viewProjection);

		GL_State(GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA);
		GL_Cull(CT_TWO_SIDED);
		GLSL_BindProgram(&tr.envRainShader);
		EnvRainUniforms(p);
		R_FxMat4(p, "u_ViewProjection", viewProjection);
		R_FxVec4(p, "u_RainBox", MAX(64.0f, EnvValue(EV_RADIUS)), MAX(64.0f, EnvValue(EV_HEIGHT)), EnvValue(EV_FALLSPEED), EnvValue(EV_LENGTH));
		R_FxVec2(p, "u_RainWind", EnvValue(EV_WINDX), EnvValue(EV_WINDY));
		R_FxVec2(p, "u_RainSize", EnvValue(EV_WIDTH), EnvValue(EV_OPACITY));

		R_BindNullVao();
		if(!s_env.emptyVao) qglGenVertexArrays(1, &s_env.emptyVao);
		qglBindVertexArray(s_env.emptyVao);
		qglDrawArrays(GL_TRIANGLES, 0, count * 6);
		qglBindVertexArray(0);
	}

	if(EnvValue(EV_OVERLAY) > 0.0f && tr.envOverlayShader.program) {
		const shaderProgram_t* p = &tr.envOverlayShader;

		GL_State(GLS_DEPTHTEST_DISABLE | GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA);
		GL_Cull(CT_TWO_SIDED);
		GLSL_BindProgram(&tr.envOverlayShader);
		RB_FxViewVectors(p);
		EnvRainUniforms(p);
		R_FxFloat(p, "u_Strength", EnvValue(EV_OVERLAY) * tr.env.rain);
		R_FxFloat(p, "u_Aspect", backEnd.viewParms.viewportWidth / (float)MAX(1, backEnd.viewParms.viewportHeight));
		RB_FxQuad();
	}

	GL_State(GLS_DEFAULT);
}

// ---------------------------------------------------------------------------
// consumers
// ---------------------------------------------------------------------------

/* u_EnvTint of lightall: tints baked and entity light, not dlights or glows */
void R_EnvWorldTint(vec4_t out) {
	int i;

	VectorSet4(out, 1.0f, 1.0f, 1.0f, 0.0f);
	// the mini world gets its tint from the screen pass instead
	if((backEnd.refdef.rdflags & RDF_NOWORLDMODEL) || RB_FxSkyView()) return;

	for(i = 0; i < 3; i++) {
		if(fabs(tr.env.worldTint[i] - 1.0f) > 0.002f) out[3] = 1.0f;
		out[i] = tr.env.worldTint[i] * tr.env.worldTint[i];  // lightall adds up in linear space
	}
}

void RB_EnvSkyUniforms(const shaderProgram_t* p) {
	const envState_t* env = &tr.env;
	const float* stars = EnvColor(&s_starsColor);
	float starsVisible = 0.0f;
	float angle = env->seconds * EnvValue(EV_STARSSPEED);

	if(s_cv[EV_STARS]->integer) {
		float day = Com_Clamp(0.0f, 1.0f, EnvValue(EV_STARSDAY));
		starsVisible = day + (1.0f - day) * env->night;
	}
	if(env->dayCycle) angle += s_env.time * (M_PI / 12.0f);

	R_FxVec3(p, "u_SkyTopColor", env->skyTop[0], env->skyTop[1], env->skyTop[2]);
	R_FxVec3(p, "u_SkyBottomColor", env->skyHorizon[0], env->skyHorizon[1], env->skyHorizon[2]);
	R_FxVec3(p, "u_SkyGroundColor", env->skyGround[0], env->skyGround[1], env->skyGround[2]);
	R_FxFloat(p, "u_SkyFadeBias", r_skyFadeBias->value);
	R_FxFloat(p, "u_SkyBrightness", MAX(0.0f, env->skyBrightness));
	R_FxFloat(p, "u_SkyHaze", Com_Clamp(0.0f, 1.0f, EnvValue(EV_HORIZONHAZE)));
	R_FxFloat(p, "u_SunsetGlow", MAX(0.0f, EnvValue(EV_SUNSETGLOW)));

	R_FxVec3(p, "u_SunDirection", tr.sunDirection[0], tr.sunDirection[1], tr.sunDirection[2]);
	R_FxVec3(p, "u_SunColor", env->sunColor[0], env->sunColor[1], env->sunColor[2]);
	R_FxFloat(p, "u_SunSize", MAX(0.0f, r_sunSize->value));
	R_FxFloat(p, "u_SunVisibility", env->sunVisibility);
	R_FxFloat(p, "u_HaloStrength", MAX(0.0f, env->halo));
	R_FxFloat(p, "u_HaloSize", EnvValue(EV_HALOSIZE));
	R_FxVec3(p, "u_MoonDirection", env->moonDir[0], env->moonDir[1], env->moonDir[2]);
	R_FxFloat(p, "u_MoonSize", EnvValue(EV_MOONSIZE));
	R_FxFloat(p, "u_Night", env->night);

	R_FxFloat(p, "u_Overcast", env->overcast);
	R_FxFloat(p, "u_Flash", env->flash * 0.5f);

	R_FxFloat(p, "u_StarsVisibility", starsVisible);
	R_FxFloat(p, "u_StarsDensity", Com_Clamp(0.0f, 1.0f, EnvValue(EV_STARSDENSITY)));
	R_FxFloat(p, "u_StarsSize", MAX(0.0f, EnvValue(EV_STARSSIZE)));
	R_FxFloat(p, "u_StarsBrightness", MAX(0.0f, EnvValue(EV_STARSBRIGHTNESS)));
	R_FxFloat(p, "u_StarsTwinkle", Com_Clamp(0.0f, 1.0f, EnvValue(EV_STARSTWINKLE)));
	R_FxVec3(p, "u_StarsColor", stars[0], stars[1], stars[2]);
	R_FxFloat(p, "u_StarsAngle", angle);
	R_FxFloat(p, "u_Time", env->seconds);
}

/* Color of the sun rays; false = no rays at all (night, closed sky). */
bool R_EnvSunRaysColor(vec4_t color) {
	float amount = tr.env.sunVisibility * (1.0f - tr.env.overcast);
	float max;
	int i;

	if(amount < 0.02f) return false;

	max = MAX(0.001f, MAX(tr.env.sunColor[0], MAX(tr.env.sunColor[1], tr.env.sunColor[2])));
	for(i = 0; i < 3; i++) color[i] = (s_cv[EV_SUNRAYSCOLOR]->integer ? tr.env.sunColor[i] / max : 1.0f) * amount;
	color[3] = 1.0f;
	return true;
}

void R_EnvInit(void) {
	Com_Memset(&s_env, 0, sizeof(s_env));
	Com_Memset(s_locations, 0, sizeof(s_locations));
	Com_Memset(&fxDepth, 0, sizeof(fxDepth));
	s_env.strikeStart = -100.0;
}

void R_EnvShutdown(void) {
	if(s_env.sceneDepth) qglDeleteTextures(1, &s_env.sceneDepth);
	if(s_env.skyDepth) qglDeleteTextures(1, &s_env.skyDepth);
	if(s_env.depthFbo) qglDeleteFramebuffers(1, &s_env.depthFbo);
	if(s_env.emptyVao) qglDeleteVertexArrays(1, &s_env.emptyVao);
	GL_BindNullTextures();
	R_EnvInit();
}
