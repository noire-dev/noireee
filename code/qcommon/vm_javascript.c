// Copyright (C) 2027 Noire's Mod [noire.dev] — GPLv2

#include "vm_javascript.h"
#include "q_shared.h"

js_args_t vmargs;
js_result_t vmresult;
js_args_t jsargs;
js_result_t jsresult;

void JS_StackClean(void) { memset(&jsargs, 0, sizeof(jsargs)); }
void JS_Function(int func_id) {
	memset(&jsresult, 0, sizeof(jsresult));
	JSCall(func_id, &jsargs, &jsresult);
}

static int api_foundEntry = false;
static int api_valueIndex = 0;
static int api_counter = 0;

void JSE_IntRead(int number) {
	api_foundEntry = true;
	if(vmargs.t[api_valueIndex] != JS_TYPE_NONE) trap_Print("JSE_IntRead: read only from JS");
	vmresult.t = JS_TYPE_INT;
	vmresult.v.i = number;
}

void JSE_Int(int* number) {
	api_foundEntry = true;
	if(vmargs.t[api_valueIndex] != JS_TYPE_NONE) *number = vmargs.v[api_valueIndex].i;
	vmresult.t = JS_TYPE_INT;
	vmresult.v.i = *number;
}

void JSE_Float(float* number) {
	api_foundEntry = true;
	if(vmargs.t[api_valueIndex] != JS_TYPE_NONE) *number = vmargs.v[api_valueIndex].f;
	vmresult.t = JS_TYPE_FLOAT;
	vmresult.v.f = *number;
}

void JSE_String(char* string, size_t maxSize) {
	api_foundEntry = true;
	if(vmargs.t[api_valueIndex] != JS_TYPE_NONE) Q_strncpyz(string, vmargs.v[api_valueIndex].s, maxSize);
	vmresult.t = JS_TYPE_STRING;
	Q_strncpyz(vmresult.v.s, string, MAX_JS_STRINGSIZE);
}

void JSE_Bool(bool* value) {
	api_foundEntry = true;
	if(vmargs.t[api_valueIndex] != JS_TYPE_NONE) *value = (vmargs.v[api_valueIndex].i != 0);
	vmresult.t = JS_TYPE_INT;
	vmresult.v.i = *value;
}

void JSE_Vector3(vec3_t value) {
	api_foundEntry = true;
	if(vmargs.t[api_valueIndex] != JS_TYPE_NONE && vmargs.t[api_valueIndex] == JS_TYPE_VECTOR3) VectorCopy(vmargs.v[api_valueIndex].vector, value);
	VectorCopy(value, vmresult.v.vector);
	vmresult.v.vector[3] = 0.0f;
	vmresult.t = JS_TYPE_VECTOR3;
}

void JSE_Vector4(float value[4]) {
	api_foundEntry = true;
	if(vmargs.t[api_valueIndex] != JS_TYPE_NONE && vmargs.t[api_valueIndex] == JS_TYPE_VECTOR4) memcpy(value, vmargs.v[api_valueIndex].vector, sizeof(float) * 4);
	memcpy(vmresult.v.vector, value, sizeof(float) * 4);
	vmresult.t = JS_TYPE_VECTOR4;
}

#define API_FIELD(expression)      \
	if(fieldID == api_counter++) { \
		expression;                \
		return;                    \
	}

static bool JS_VMArgIsVector3(int index) { return index >= 0 && index < MAX_JS_ARGS && vmargs.t[index] == JS_TYPE_VECTOR3; }

static bool JS_VMArgIsVector4(int index) { return index >= 0 && index < MAX_JS_ARGS && vmargs.t[index] == JS_TYPE_VECTOR4; }

static void JS_VMReturnBool(bool value) {
	vmresult.t = JS_TYPE_INT;
	vmresult.v.i = value ? 1 : 0;
}

void JS_SystemInit(int vmIndex) {
	if(vmIndex == VM_GAME) trap_Print("JS_SystemInit for game\n");
	if(vmIndex == VM_CGAME) trap_Print("JS_SystemInit for cgame\n");
	if(vmIndex == VM_UI) trap_Print("JS_SystemInit for ui\n");

	// Weapons first, so js/items/*.js can link pickups to weapon.xxx ids
	JS_WeaponInit(vmIndex);
	JS_ItemInit(vmIndex);
}

static void API_Item(int itemID, int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 2;
	api_counter = 0;

	bounds(itemID, MAX_ITEMS, "API_Item - itemID");

	API_FIELD(JSE_String(jsd_item[itemID].classname, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_String(jsd_item[itemID].pickup_sound, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_String(jsd_item[itemID].pickup_name, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_String(jsd_item[itemID].model, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_String(jsd_item[itemID].icon, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_Int(&jsd_item[itemID].quantity))
	API_FIELD(JSE_Int((int*)&jsd_item[itemID].giType))
	API_FIELD(JSE_Int(&jsd_item[itemID].giTag))
	API_FIELD(JSE_String(jsd_item[itemID].precaches, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_String(jsd_item[itemID].sounds, MAX_JS_STRINGSIZE))

	API_FIELD(JSE_Int(&jsd_itemCount))
}

static void API_Weapon(int weaponID, int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 2;
	api_counter = 0;

	bounds(weaponID, MAX_WEAPONS, "API_Weapon - weaponID");

	API_FIELD(JSE_Int((int*)&jsd_weapon[weaponID].wType))
	API_FIELD(JSE_Int((int*)&jsd_weapon[weaponID].wAnimType))
	API_FIELD(JSE_Int((int*)&jsd_weapon[weaponID].animType))
	API_FIELD(JSE_String(jsd_weapon[weaponID].classname, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].delay))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].count))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].damage))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].splashDamage))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].splashRadius))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].range))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].speed))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].speedRandom))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].spread))
	API_FIELD(JSE_Int(&jsd_weapon[weaponID].timeout))
	API_FIELD(JSE_Bool(&jsd_weapon[weaponID].gravity))
	API_FIELD(JSE_Bool(&jsd_weapon[weaponID].bounce))
	API_FIELD(JSE_Float(&jsd_weapon[weaponID].bounceModifier))
	API_FIELD(JSE_Float(&jsd_weapon[weaponID].zOffset))

	API_FIELD(JSE_Int(&jsd_weaponCount))
}

#ifdef GAME
static void GAPI_EntityDelete(gentity_t* entity) {
	if(!entity) return;

	if(entity->client) {
		// bots (npc) can be removed, real players can't
		if(entity->r.svFlags & SVF_BOT) trap_DropClient(entity->s.number, "NPC removed");
		return;
	}

	G_FreeEntity(entity);
}

static float GAPI_PlayerCrosshairPoint(gentity_t* player, float distance, int xyz) {
	vec3_t end, start, forward, up, right;
	trace_t tr;

	bounds(xyz, 3, "GAPI_PlayerCrosshairPoint - xyz");

	// Set Aiming Directions
	AngleVectors(player->client->ps.viewangles, forward, right, up);
	CalcMuzzlePoint(player, forward, right, up, start);
	VectorMA(start, distance, forward, end);

	// Trace Position
	trap_Trace(&tr, start, NULL, NULL, end, player->s.number, MASK_SELECT);

	return tr.endpos[xyz];
}

static bool GAPI_SetEntityModel(gentity_t* entity, char* modelName) {
	char modelPath[MAX_QPATH];
	char* extension;
	int modelIndex;

	if(!entity || !modelName || !modelName[0]) return false;

	Q_strncpyz(modelPath, modelName, sizeof(modelPath));
	extension = strrchr(modelPath, '.');
	if(!extension) {
		if(strlen(modelPath) + 5 >= sizeof(modelPath)) return false;
		Q_strcat(modelPath, sizeof(modelPath), ".iqm");
		extension = strrchr(modelPath, '.');
	}
	if(!extension || Q_stricmp(extension, ".iqm")) return false;

	modelIndex = G_ModelIndex(modelPath);
	if(modelIndex <= 0 || !trap_Phys_CreateShape(modelIndex, modelPath, true)) return false;

	entity->s.modelindex = modelIndex;
	CopyAlloc(entity->model, modelPath);
	extension = strrchr(entity->model, '.');
	if(extension) *extension = '\0';
	return true;
}

static void GAPI_SetEntityPosition(gentity_t* entity, float x, float y, float z) {
	if(!entity) {
		Com_Printf("GAPI_SetEntityPosition: entity is NULL\n");
		return;
	}

	entity->s.origin[0] = x;
	entity->s.origin[1] = y;
	entity->s.origin[2] = z;
}

static void GAPI_SetEntityAngles(gentity_t* entity, float x, float y, float z) {
	if(!entity) {
		Com_Printf("GAPI_SetEntityAngles: entity is NULL\n");
		return;
	}

	entity->s.angles[0] = x;
	entity->s.angles[1] = y;
	entity->s.angles[2] = z;
}

static void GAPI_UpdatePhysicsEntityBounds(gentity_t* entity) {
	vec3_t origin, worldMins, worldMaxs;
	if(!entity || !entity->inuse || entity->s.eType != ET_PHYSICS) return;
	trap_Phys_GetPosition(entity->s.number, &origin[0], &origin[1], &origin[2]);
	trap_Phys_GetAABB(entity->s.number, worldMins, worldMaxs);
	VectorSubtract(worldMins, origin, entity->r.mins);
	VectorSubtract(worldMaxs, origin, entity->r.maxs);
}

static int GAPI_PropSpawn(const char* modelName, const vec3_t origin, const vec3_t angles, const char* materialName, float massOverride, int healthOverride, bool breakable, const char* materialPreset) {
	gentity_t* entity;
	int materialID;
	float mass;
	int health;
	if(!modelName || !modelName[0]) return -1;
	if(massOverride != -1.0f && (!isfinite(massOverride) || massOverride < 0.0f || massOverride > 1000000.0f)) return -1;
	if(healthOverride != (-2147483647) && healthOverride < -1) return -1;

	entity = G_Spawn();
	entity->s.eType = ET_PHYSICS;
	entity->s.pos.trType = TR_INTERPOLATE;
	entity->s.apos.trType = TR_INTERPOLATE;
	entity->takedamage = true;
	entity->physicsIsProp = true;
	entity->physicsBreakable = breakable;
	G_SetPropMaterial(entity, materialName && materialName[0] ? materialName : "concrete");
	Q_strncpyz(entity->physicsMaterialPreset, materialPreset && materialPreset[0] ? materialPreset : (materialName && materialName[0] ? materialName : "concrete"), sizeof(entity->physicsMaterialPreset));
	materialID = (int)entity->physicsPropMaterial;
	mass = (massOverride >= 0.0f) ? massOverride : G_PropMaterialDefaultMass(materialID);
	health = (healthOverride != (-2147483647)) ? healthOverride : G_PropMaterialDefaultHealth(materialID);
	entity->physicsMass = mass;
	entity->health = health;
	entity->takedamage = breakable && health != -1;
	entity->die = G_PropDie;

	if(!GAPI_SetEntityModel(entity, (char*)modelName)) {
		G_FreeEntity(entity);
		return -1;
	}
	VectorCopy(origin, entity->s.origin);
	VectorCopy(angles, entity->s.angles);
	VectorCopy(origin, entity->s.pos.trBase);
	VectorCopy(angles, entity->s.apos.trBase);
	VectorCopy(origin, entity->r.currentOrigin);
	VectorCopy(angles, entity->r.currentAngles);
	trap_Phys_CreateModel(entity->s.number, entity->s.modelindex, entity->s.origin[0], entity->s.origin[1], entity->s.origin[2], entity->physicsMass);
	trap_Phys_SetAngles(entity->s.number, entity->s.angles[0], entity->s.angles[1], entity->s.angles[2]);
	if(mass > 0.0f) trap_Phys_UnfreezeObject(entity->s.number);
	GAPI_UpdatePhysicsEntityBounds(entity);
	trap_LinkEntity(entity);
	return entity->s.number;
}

static void GAPI_PhysGetVector(int entityID, float* x, float* y, float* z, int which) {
	*x = *y = *z = 0.0f;
	switch(which) {
		case 0: trap_Phys_GetPosition(entityID, x, y, z); break;
		case 1: trap_Phys_GetAngles(entityID, x, y, z); break;
		case 2: trap_Phys_GetLinearVelocity(entityID, x, y, z); break;
		default: trap_Phys_GetAngularVelocity(entityID, x, y, z); break;
	}
}

static void GAPI_PhysSetVector(int entityID, const vec3_t value, int which) {
	gentity_t* entity = (entityID >= 0 && entityID < MAX_GENTITIES) ? &g_entities[entityID] : NULL;
	switch(which) {
		case 0:
			trap_Phys_SetPosition(entityID, value[0], value[1], value[2]);
			if(entity && entity->inuse && entity->s.eType == ET_PHYSICS) {
				VectorCopy(value, entity->s.origin);
				VectorCopy(value, entity->s.pos.trBase);
				VectorCopy(value, entity->r.currentOrigin);
				GAPI_UpdatePhysicsEntityBounds(entity);
				trap_LinkEntity(entity);
			}
			break;
		case 1:
			trap_Phys_SetAngles(entityID, value[0], value[1], value[2]);
			if(entity && entity->inuse && entity->s.eType == ET_PHYSICS) {
				VectorCopy(value, entity->s.angles);
				VectorCopy(value, entity->s.apos.trBase);
				VectorCopy(value, entity->r.currentAngles);
				GAPI_UpdatePhysicsEntityBounds(entity);
				trap_LinkEntity(entity);
			}
			break;
		case 2: trap_Phys_SetLinearVelocity(entityID, value[0], value[1], value[2]); break;
		default: trap_Phys_SetAngularVelocity(entityID, value[0], value[1], value[2]); break;
	}
}

static int GAPI_EntitySpawn(float x, float y, float z, float ax, float ay, float az, char* modelName, const char* materialName) {
	gentity_t* entity;
	entity = G_Spawn();
	entity->s.eType = ET_PHYSICS;
	entity->takedamage = true;
	entity->s.pos.trType = TR_INTERPOLATE;
	entity->physicsMass = 0.0f;
	if(!GAPI_SetEntityModel(entity, modelName)) {
		G_FreeEntity(entity);
		return -1;
	}
	G_SetPhysicsMaterial(entity, materialName && materialName[0] ? materialName : "body");
	GAPI_SetEntityPosition(entity, x, y, z);
	GAPI_SetEntityAngles(entity, ax, ay, az);
	trap_Phys_CreateModel(entity->s.number, entity->s.modelindex, entity->s.origin[0], entity->s.origin[1], entity->s.origin[2], entity->physicsMass);
	trap_Phys_SetAngles(entity->s.number, entity->s.angles[0], entity->s.angles[1], entity->s.angles[2]);
	trap_Phys_UnfreezeObject(entity->s.number);

	return entity->s.number;
}

/*
================
GAPI_NPCSpawn

Spawns an npc (bot) and teleports it to the given position.
Everything is addressed by entity number: for clients the entity
number is the same as the client number.
Returns the npc entity number or -1 on failure.
================
*/
static int GAPI_NPCSpawn(char* npcName, char* npcModel, float skill, float x, float y, float z, float yaw) {
	int clientNum;
	char userinfo[MAX_INFO_STRING];
	gentity_t* entity;
	vec3_t angles;

	if(!trap_Cvar_VariableIntegerValue("bot_enable")) {
		trap_Print("GAPI_NPCSpawn: bot_enable is 0, run 'bot_enable 1' and restart the map\n");
		return -1;
	}

	if(!npcName || !npcName[0]) npcName = "NPC";
	if(!npcModel || !npcModel[0]) npcModel = "npc/default";

	// have the server allocate a client slot
	clientNum = trap_BotAllocateClient();
	if(clientNum == -1) {
		trap_Print("GAPI_NPCSpawn: no free client slots, raise sv_maxclients\n");
		return -1;
	}

	// create the npc's userinfo
	userinfo[0] = '\0';
	Info_SetValueForKey(userinfo, "name", npcName);
	Info_SetValueForKey(userinfo, "model", npcModel);
	Info_SetValueForKey(userinfo, "rate", "25000");
	Info_SetValueForKey(userinfo, "snaps", "20");
	Info_SetValueForKey(userinfo, "skill", va("%.2f", skill));
	trap_SetUserinfo(clientNum, userinfo);

	// have it connect to the game as a normal client
	if(ClientConnect(clientNum, true, true)) {
		trap_Print("GAPI_NPCSpawn: ClientConnect failed\n");
		return -1;
	}

	ClientBegin(clientNum);

	// teleport the npc to the requested position
	entity = &g_entities[clientNum];

	trap_UnlinkEntity(entity);

	entity->client->ps.origin[0] = x;
	entity->client->ps.origin[1] = y;
	entity->client->ps.origin[2] = z;

	VectorSet(angles, 0, yaw, 0);
	SetClientViewAngle(entity, angles);

	VectorCopy(entity->client->ps.origin, entity->r.currentOrigin);
	G_SetOrigin(entity, entity->client->ps.origin);

	trap_LinkEntity(entity);

	return clientNum;
}

/*
================
Entity API

All entity / player / npc functions take an entity number
(g_entities index), so one call works for players, npcs and props.
================
*/

#endif

#ifdef CGAME
static void API_HUD(int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 1;
	api_counter = 0;

	API_FIELD(JSE_Float(&hud.counterW))
	API_FIELD(JSE_Float(&hud.counterH))
	API_FIELD(JSE_Float(&hud.counterCorner))
	API_FIELD(JSE_Int(&hud.counterColor))
	API_FIELD(JSE_Float(&hud.counterTextX))
	API_FIELD(JSE_Float(&hud.counterTextY))
	API_FIELD(JSE_Float(&hud.counterTextScale))
	API_FIELD(JSE_Int(&hud.counterTextColor))
	API_FIELD(JSE_Int(&hud.counterTextStyle))
	API_FIELD(JSE_Float(&hud.counterValueX))
	API_FIELD(JSE_Float(&hud.counterValueY))
	API_FIELD(JSE_Float(&hud.counterValueScale))
	API_FIELD(JSE_Int(&hud.counterValueColor))
	API_FIELD(JSE_Int(&hud.counterValueStyle))
}
static void API_ClientPlayer(int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 1;
	api_counter = 0;

	API_FIELD(bounds(i1, MAX_STATS, "API_ClientPlayer -> stats"); JSE_Int(&cg.predictedPlayerState.stats[i1]))
	API_FIELD(JSE_Int(&cg.predictedPlayerState.clientNum))
	API_FIELD(JSE_Vector3(cg.predictedPlayerState.viewangles))
}

static void API_WeaponFX(int weaponID, int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 2;
	api_counter = 0;

	bounds(weaponID, MAX_WEAPONS, "API_WeaponFX - weaponID");
	weaponFx_t* fx = &jsd_weaponFx[weaponID];

	API_FIELD(JSE_Int(&fx->weaponSection))
	API_FIELD(JSE_Int(&fx->sectionOrder))
	API_FIELD(JSE_Bool(&fx->colorizeItemIcon))

	API_FIELD(bounds(i1, 3, "API_WeaponFX -> hitLightColor"); JSE_Float(&fx->hitLightColor[i1]))
	API_FIELD(JSE_Float(&fx->hitLightRadius))
	API_FIELD(JSE_Int(&fx->hitLightTime))
	API_FIELD(bounds(i1, 4, "API_WeaponFX -> hitParticleColor"); JSE_Float(&fx->hitParticleColor[i1]))
	API_FIELD(JSE_Int(&fx->hitParticleCount))
	API_FIELD(JSE_Float(&fx->hitParticleSpeed))
	API_FIELD(JSE_Int(&fx->hitParticleFlags))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> hitParticleGravity"); JSE_Float(&fx->hitParticleGravity[i1]))
	API_FIELD(JSE_Float(&fx->hitParticleSize))
	API_FIELD(JSE_Float(&fx->hitParticleLifetime))
	API_FIELD(JSE_String(fx->hitParticleShader, MAX_QPATH))

	API_FIELD(JSE_Bool(&fx->continuousFire))
	API_FIELD(JSE_Bool(&fx->suppressRepeatFire))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> fireLightColor"); JSE_Float(&fx->fireLightColor[i1]))
	API_FIELD(JSE_Float(&fx->fireLightRadius))
	API_FIELD(JSE_Int(&fx->fireLightTime))
	API_FIELD(bounds(i1, 4, "API_WeaponFX -> fireParticleColor"); JSE_Float(&fx->fireParticleColor[i1]))
	API_FIELD(JSE_Int(&fx->fireParticleCount))
	API_FIELD(JSE_Float(&fx->fireParticleSpeed))
	API_FIELD(JSE_Int(&fx->fireParticleFlags))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> fireParticleGravity"); JSE_Float(&fx->fireParticleGravity[i1]))
	API_FIELD(JSE_Float(&fx->fireParticleSize))
	API_FIELD(JSE_Float(&fx->fireParticleLifetime))
	API_FIELD(JSE_String(fx->fireParticleShader, MAX_QPATH))

	API_FIELD(bounds(i1, 4, "API_WeaponFX -> trailColor"); JSE_Float(&fx->trailColor[i1]))
	API_FIELD(JSE_Int(&fx->trailCount))
	API_FIELD(JSE_Float(&fx->trailSpeed))
	API_FIELD(JSE_Int(&fx->trailFlags))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> trailGravity"); JSE_Float(&fx->trailGravity[i1]))
	API_FIELD(JSE_Float(&fx->trailSize))
	API_FIELD(JSE_Float(&fx->trailLifetime))
	API_FIELD(JSE_String(fx->trailShader, MAX_QPATH))
	API_FIELD(JSE_Int(&fx->trailInterval))

	API_FIELD(bounds(i1, 3, "API_WeaponFX -> missileLightColor"); JSE_Float(&fx->missileLightColor[i1]))
	API_FIELD(JSE_Float(&fx->missileLightRadius))

	API_FIELD(JSE_Float(&fx->tracerChance))
	API_FIELD(JSE_Float(&fx->tracerLength))
	API_FIELD(JSE_String(fx->tracerParticleShader, MAX_QPATH))
	API_FIELD(bounds(i1, 4, "API_WeaponFX -> tracerParticleColor"); JSE_Float(&fx->tracerParticleColor[i1]))
	API_FIELD(JSE_Int(&fx->tracerParticleCount))
	API_FIELD(JSE_Float(&fx->tracerParticleSpeed))
	API_FIELD(JSE_Int(&fx->tracerParticleFlags))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> tracerParticleGravity"); JSE_Float(&fx->tracerParticleGravity[i1]))
	API_FIELD(JSE_Float(&fx->tracerParticleSize))
	API_FIELD(JSE_Float(&fx->tracerParticleLifetime))
	API_FIELD(JSE_String(fx->tracerSound, MAX_QPATH))

	API_FIELD(JSE_Bool(&fx->isBeam))
	API_FIELD(JSE_String(fx->beamShader, MAX_QPATH))
	API_FIELD(bounds(i1, 4, "API_WeaponFX -> beamColor"); JSE_Float(&fx->beamColor[i1]))
	API_FIELD(JSE_Bool(&fx->beamColorizeByClient))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> beamStartOffset"); JSE_Float(&fx->beamStartOffset[i1]))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> beamEndOffset"); JSE_Float(&fx->beamEndOffset[i1]))

	API_FIELD(JSE_String(fx->readySound, MAX_QPATH))
	API_FIELD(bounds(i1, 4, "API_WeaponFX -> fireSound"); JSE_String(fx->fireSound[i1], MAX_QPATH))
	API_FIELD(JSE_String(fx->continuousFireSound, MAX_QPATH))
	API_FIELD(JSE_String(fx->missileFlySound, MAX_QPATH))
	API_FIELD(JSE_String(fx->missileBounceSound, MAX_QPATH))
	API_FIELD(JSE_String(fx->missileExplodeSound, MAX_QPATH))

	API_FIELD(JSE_String(fx->missileModel, MAX_QPATH))
	API_FIELD(JSE_String(fx->missileSprite, MAX_QPATH))
	API_FIELD(JSE_Int(&fx->missileRenderfx))

	API_FIELD(JSE_Int(&fx->modelColorSource))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> modelColor"); JSE_Float(&fx->modelColor[i1]))
	API_FIELD(JSE_Bool(&fx->explodeOnFleshHit))

	API_FIELD(JSE_String(fx->flashModel, MAX_QPATH))
	API_FIELD(JSE_String(fx->muzzleBone, MAX_QPATH))

	API_FIELD(JSE_String(fx->brassModel, MAX_QPATH))
	API_FIELD(JSE_Int(&fx->brassCount))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> brassOffset"); JSE_Float(&fx->brassOffset[i1]))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> brassVelocity"); JSE_Float(&fx->brassVelocity[i1]))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> brassVelocitySpread"); JSE_Float(&fx->brassVelocitySpread[i1]))
	API_FIELD(JSE_Float(&fx->brassBounceFactor))
	API_FIELD(JSE_Int(&fx->brassLifetimeMult))
	API_FIELD(bounds(i1, 3, "API_WeaponFX -> brassSpinDelta"); JSE_Float(&fx->brassSpinDelta[i1]))
}
#endif

#ifndef GAME
static void API_CGUI(int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 1;
	api_counter = 0;

	API_FIELD(JSE_Int(&cgui.whiteShader))
	API_FIELD(JSE_Int(&cgui.corner))
	API_FIELD(JSE_Float(&cgui.scale))
	API_FIELD(JSE_Float(&cgui.wideoffset))
	API_FIELD(bounds(i1, CGUI_COLORCOUNT, "API_CGUI -> colors"); bounds(i2, 4, "API_CGUI -> colors"); JSE_Float(&cgui.colors[i1][i2]))
	API_FIELD(bounds(i1, MAX_KEYS, "API_CGUI -> binds"); JSE_String(cgui.binds[i1], MAX_JS_STRINGSIZE))
}

static void API_GLConfig(int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 1;
	api_counter = 0;

	API_FIELD(JSE_Int(&glconfig.vidWidth))
	API_FIELD(JSE_Int(&glconfig.vidHeight))
	API_FIELD(JSE_Int((int*)&glconfig.isFullscreen))
}
#endif

#ifdef UI
static void API_ListSyncSelection(int windowID, int listID) {
	uiList_s* list = &shell.window[windowID].lists[listID];
	int i;
	for(i = 0; i < WINDOW_MAX_ELEMENTS; i++) {
		element_s* element = &shell.window[windowID].element[i];
		if(!element->created || element->type != ETYPE_LIST || element->listID != listID) continue;
		element->value = list->selectedItem >= 0 ? list->selectedItem : 0;
		if(list->selectedItem >= 0 && list->selectedItem < list->count)
			StringCopy(element->field, list->entry[list->selectedItem].name, MAX_JS_STRINGSIZE);
		else
			element->field[0] = '\0';
	}
}

static void API_ListSetSelection(int windowID, int listID, int selectedIndex) {
	uiList_s* list = &shell.window[windowID].lists[listID];
	int i;
	if(selectedIndex < 0 || selectedIndex >= list->count || list->entry[selectedIndex].isHidden) selectedIndex = -1;
	for(i = 0; i < list->count; i++) list->entry[i].selected = (i == selectedIndex);
	list->selectedItem = selectedIndex;
	API_ListSyncSelection(windowID, listID);
}

static void API_Shell(int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 1;
	api_counter = 0;

	API_FIELD(JSE_Int(&shell.cursorX))
	API_FIELD(JSE_Int(&shell.cursorY))
	API_FIELD(JSE_Bool(&shell.cursorIsDragging))
	API_FIELD(JSE_Bool(&shell.cursorIsMovingDesktop))
	API_FIELD(JSE_Bool(&shell.rendered))
	API_FIELD(JSE_Int((int*)&shell.debug))
	API_FIELD(JSE_Bool(&shell.onMap))
	API_FIELD(JSE_Int(&shell.focusedWindow))
	API_FIELD(JSE_Int(&shell.activeWindow))
	API_FIELD(bounds(i1, SHELL_MAX_WINDOWS, "API_Shell -> zOrder"); JSE_Int(&shell.zOrder[i1]))
	API_FIELD(JSE_Float(&shell.scale))
	API_FIELD(JSE_Int(&shell.windowCorner))
	API_FIELD(JSE_Bool(&shell.windowOutline))
	API_FIELD(JSE_Bool(&shell.windowColoredOutline))
}

static void API_Window(int windowID, int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 2;
	api_counter = 0;

	bounds(windowID, SHELL_MAX_WINDOWS, "API_Window - windowID");

	API_FIELD(JSE_Bool(&shell.window[windowID].created))
	API_FIELD(JSE_Bool(&shell.window[windowID].minimized))
	API_FIELD(JSE_Bool(&shell.window[windowID].pinned))
	API_FIELD(JSE_Bool(&shell.window[windowID].linked))
	API_FIELD(JSE_Bool(&shell.window[windowID].keyboardCapture))
	API_FIELD(JSE_Int(&shell.window[windowID].id))
	API_FIELD(JSE_String(shell.window[windowID].nameID, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_String(shell.window[windowID].name, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_String(shell.window[windowID].icon, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_Int(&shell.window[windowID].style))
	API_FIELD(JSE_Float(&shell.window[windowID].baseW))
	API_FIELD(JSE_Float(&shell.window[windowID].baseH))
	API_FIELD(JSE_Float(&shell.window[windowID].x))
	API_FIELD(JSE_Float(&shell.window[windowID].y))
	API_FIELD(JSE_Float(&shell.window[windowID].w))
	API_FIELD(JSE_Float(&shell.window[windowID].h))
	API_FIELD(JSE_Int(&shell.window[windowID].colorText))
	API_FIELD(JSE_Int(&shell.window[windowID].colorTitle))
	API_FIELD(JSE_Int(&shell.window[windowID].colorBackground))
	API_FIELD(JSE_Float(&shell.window[windowID].scaleFactor))
	API_FIELD(JSE_Int(&shell.window[windowID].focusedElement))
	API_FIELD(JSE_Int(&shell.window[windowID].keyCapture))
	API_FIELD(JSE_Float(&shell.window[windowID].worldX))
	API_FIELD(JSE_Float(&shell.window[windowID].worldY))
	API_FIELD(JSE_Float(&shell.window[windowID].worldZ))
	API_FIELD(JSE_Float(&shell.window[windowID].worldScale))
	API_FIELD(JSE_Bool(&shell.window[windowID].worldDisable))
	API_FIELD(JSE_Float(&shell.window[windowID].worldCursorScale))
	API_FIELD(JSE_Float(&shell.window[windowID].worldMoveDist))
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> lists"); api_foundEntry = true; if(vmargs.t[api_valueIndex] != JS_TYPE_NONE) UI_ListSetCount(windowID, i1, vmargs.v[api_valueIndex].i); vmresult.t = JS_TYPE_INT; vmresult.v.i = shell.window[windowID].lists[i1].count)
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_String(shell.window[windowID].lists[i1].entry[i2].name, MAX_JS_STRINGSIZE))
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_Int(&shell.window[windowID].lists[i1].entry[i2].type))
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_Int(&shell.window[windowID].lists[i1].entry[i2].fileType))
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_String(shell.window[windowID].lists[i1].entry[i2].path, MAX_JS_STRINGSIZE))
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_String(shell.window[windowID].lists[i1].entry[i2].iconPath, MAX_JS_STRINGSIZE))
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_String(shell.window[windowID].lists[i1].entry[i2].extension, LIST_MAX_EXTENSION))
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_Int(&shell.window[windowID].lists[i1].entry[i2].previewType))
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_Int(&shell.window[windowID].lists[i1].entry[i2].previewHandle))
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); {
		uiList_s* list = &shell.window[windowID].lists[i1];
		bool wasHidden = list->entry[i2].isHidden;
		JSE_Bool(&list->entry[i2].isHidden);
		if(vmargs.t[api_valueIndex] != JS_TYPE_NONE && i2 < list->count && wasHidden != list->entry[i2].isHidden) {
			if(list->entry[i2].isHidden) {
				if(list->visibleCount > 0) list->visibleCount--;
				list->hiddenCount++;
			} else {
				if(list->hiddenCount > 0) list->hiddenCount--;
				list->visibleCount++;
			}
		}
		if(vmargs.t[api_valueIndex] != JS_TYPE_NONE && list->entry[i2].isHidden && list->selectedItem == i2) API_ListSetSelection(windowID, i1, -1);
	})
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_Bool(&shell.window[windowID].lists[i1].entry[i2].selected); if(vmargs.t[api_valueIndex] != JS_TYPE_NONE) {
		uiList_s* list = &shell.window[windowID].lists[i1];
		if(i2 >= list->count) {
			list->entry[i2].selected = false;
		} else if(list->entry[i2].selected) {
			API_ListSetSelection(windowID, i1, i2);
		} else if(list->selectedItem == i2) {
			API_ListSetSelection(windowID, i1, -1);
		}
	})
	API_FIELD(uiList_s * list; bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list selectedItem"); list = &shell.window[windowID].lists[i1]; api_foundEntry = true; if(vmargs.t[api_valueIndex] != JS_TYPE_NONE) {
		int selectedIndex = vmargs.v[api_valueIndex].i;
		API_ListSetSelection(windowID, i1, selectedIndex);
	} vmresult.t = JS_TYPE_INT;
	          vmresult.v.i = list->selectedItem;)
	API_FIELD(bounds(i1, WINDOW_MAX_LISTS, "API_Window -> list entry listID"); bounds(i2, LIST_MAX_ENTRIES, "API_Window -> list entry index"); JSE_Int(&shell.window[windowID].lists[i1].entry[i2].colorText))
}

static void API_Element(int windowID, int elementID, int fieldID, int i1, int i2, int i3, int i4) {
	api_foundEntry = false;
	api_valueIndex = 3;
	api_counter = 0;

	bounds(windowID, SHELL_MAX_WINDOWS, "API_Element - windowID");
	bounds(elementID, WINDOW_MAX_ELEMENTS, "API_Element - elementID");

	API_FIELD(JSE_Int(&((window_s*)shell.window[windowID].element[elementID].parentWindow)->id))
	API_FIELD(JSE_Bool(&shell.window[windowID].element[elementID].created))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].type))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].id))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].baseX))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].baseY))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].baseW))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].baseH))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].x))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].y))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].w))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].h))
	API_FIELD(JSE_String(shell.window[windowID].element[elementID].text, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].style))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].hoverStyle))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].hoverColor))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].selectColor))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].hoverTextColor))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].selectTextColor))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].selectedAccentColor))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].baseScale))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].scale))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].colorText))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].colorBackground))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].baseCorner))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].corner))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].baseMargin))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].margin))
	API_FIELD(JSE_String(shell.window[windowID].element[elementID].cvar, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].value))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].valueMod))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].min))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].max))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].mode))
	API_FIELD(JSE_String(shell.window[windowID].element[elementID].bind, MAX_JS_STRINGSIZE))
	API_FIELD(bounds(i1, ELEMENT_OPTIONSCOUNT, "API_Element -> options"); JSE_String(shell.window[windowID].element[elementID].options[i1], ELEMENT_OPTIONLENGTH))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].optionsCount))
	API_FIELD(JSE_String(shell.window[windowID].element[elementID].field, MAX_JS_STRINGSIZE))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].fieldPosition))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].listStyle))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].scroll))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].itemW))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].itemH))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].col))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].row))
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].textY))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].listID))
	API_FIELD(JSE_Int(&shell.window[windowID].element[elementID].selectedStyle))
	API_FIELD(int oldPreviewType = shell.window[windowID].element[elementID].previewType; JSE_Int(&shell.window[windowID].element[elementID].previewType); if(oldPreviewType != shell.window[windowID].element[elementID].previewType) UI_ListRefreshPreview(windowID, elementID);)
	API_FIELD(JSE_Float(&shell.window[windowID].element[elementID].baseScrollBarGutter))
}
#endif

void VMCall(int func_id) {
	switch(func_id) {
		case VM_APIITEM: API_Item(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[3].i, vmargs.v[4].i, vmargs.v[5].i, vmargs.v[6].i); break;
		case VM_CMD: trap_SendConsoleCommand(vmargs.v[0].i, vmargs.v[1].s); break;
		case VM_APIWEAPON: API_Weapon(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[3].i, vmargs.v[4].i, vmargs.v[5].i, vmargs.v[6].i); break;
#ifdef GAME
		case VM_GAPIENTITYDELETE: GAPI_EntityDelete(&g_entities[vmargs.v[0].i]); break;
		case VM_GAPIENTITYSPAWN:
			vmresult.v.i = GAPI_EntitySpawn(vmargs.v[0].f, vmargs.v[1].f, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].s, vmargs.t[7] == JS_TYPE_STRING ? vmargs.v[7].s : "body");
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_GAPIPROPSPAWN: {
			vec3_t origin, angles;
			bool massValid = vmargs.t[4] == JS_TYPE_NONE || vmargs.t[4] == JS_TYPE_INT || vmargs.t[4] == JS_TYPE_FLOAT;
			bool healthValid = vmargs.t[5] == JS_TYPE_NONE || vmargs.t[5] == JS_TYPE_INT;
			bool breakableValid = vmargs.t[6] == JS_TYPE_NONE || vmargs.t[6] == JS_TYPE_INT;
			bool presetValid = vmargs.t[7] == JS_TYPE_NONE || vmargs.t[7] == JS_TYPE_STRING;
			if(vmargs.t[0] != JS_TYPE_STRING || !JS_VMArgIsVector3(1) || !JS_VMArgIsVector3(2) || !massValid || !healthValid || !breakableValid || !presetValid) {
				vmresult.t = JS_TYPE_INT;
				vmresult.v.i = -1;
				break;
			}
			VectorCopy(vmargs.v[1].vector, origin);
			VectorCopy(vmargs.v[2].vector, angles);
			vmresult.v.i = GAPI_PropSpawn(vmargs.v[0].s, origin, angles, vmargs.t[3] == JS_TYPE_STRING ? vmargs.v[3].s : "concrete", vmargs.t[4] == JS_TYPE_NONE ? -1.0f : vmargs.v[4].f, vmargs.t[5] == JS_TYPE_NONE ? (-2147483647) : vmargs.v[5].i, vmargs.t[6] == JS_TYPE_NONE ? true : (vmargs.v[6].i != 0), vmargs.t[7] == JS_TYPE_STRING ? vmargs.v[7].s : NULL);
			vmresult.t = JS_TYPE_INT;
			break;
		}
		case VM_GAPIPHYSGETPOSITION:
		case VM_GAPIPHYSGETANGLES:
		case VM_GAPIPHYSGETLINEARVELOCITY:
		case VM_GAPIPHYSGETANGULARVELOCITY: {
			vec3_t out;
			int which = func_id == VM_GAPIPHYSGETPOSITION ? 0 : (func_id == VM_GAPIPHYSGETANGLES ? 1 : (func_id == VM_GAPIPHYSGETLINEARVELOCITY ? 2 : 3));
			GAPI_PhysGetVector(vmargs.v[0].i, &out[0], &out[1], &out[2], which);
			VectorCopy(out, vmresult.v.vector);
			vmresult.v.vector[3] = 0.0f;
			vmresult.t = JS_TYPE_VECTOR3;
			break;
		}
		case VM_GAPIPHYSSETPOSITION:
		case VM_GAPIPHYSSETANGLES:
		case VM_GAPIPHYSSETLINEARVELOCITY:
		case VM_GAPIPHYSSETANGULARVELOCITY: {
			vec3_t value;
			int which = func_id == VM_GAPIPHYSSETPOSITION ? 0 : (func_id == VM_GAPIPHYSSETANGLES ? 1 : (func_id == VM_GAPIPHYSSETLINEARVELOCITY ? 2 : 3));
			if(!JS_VMArgIsVector3(1)) {
				JS_VMReturnBool(false);
				break;
			}
			VectorCopy(vmargs.v[1].vector, value);
			GAPI_PhysSetVector(vmargs.v[0].i, value, which);
			JS_VMReturnBool(true);
			break;
		}
		case VM_GAPIPHYSCENTRALFORCE:
			if(!JS_VMArgIsVector3(1)) {
				JS_VMReturnBool(false);
				break;
			}
			trap_Phys_ApplyCentralForce(vmargs.v[0].i, vmargs.v[1].vector[0], vmargs.v[1].vector[1], vmargs.v[1].vector[2]);
			JS_VMReturnBool(true);
			break;
		case VM_GAPIPHYSFORCEATPOSITION:
			if(!JS_VMArgIsVector3(1) || !JS_VMArgIsVector3(2)) {
				JS_VMReturnBool(false);
				break;
			}
			trap_Phys_ApplyForceAtPosition(vmargs.v[0].i, vmargs.v[1].vector[0], vmargs.v[1].vector[1], vmargs.v[1].vector[2], vmargs.v[2].vector[0], vmargs.v[2].vector[1], vmargs.v[2].vector[2]);
			JS_VMReturnBool(true);
			break;
		case VM_GAPIPHYSTORQUE:
			if(!JS_VMArgIsVector3(1)) {
				JS_VMReturnBool(false);
				break;
			}
			trap_Phys_ApplyTorque(vmargs.v[0].i, vmargs.v[1].vector[0], vmargs.v[1].vector[1], vmargs.v[1].vector[2]);
			JS_VMReturnBool(true);
			break;
		case VM_GAPIPHYSFREEZE:
			trap_Phys_FreezeObject(vmargs.v[0].i);
			vmresult.t = JS_TYPE_INT;
			vmresult.v.i = 1;
			break;
		case VM_GAPIPHYSUNFREEZE:
			trap_Phys_UnfreezeObject(vmargs.v[0].i);
			vmresult.t = JS_TYPE_INT;
			vmresult.v.i = 1;
			break;
		case VM_GAPIPHYSISSLEEPING:
			vmresult.t = JS_TYPE_INT;
			vmresult.v.i = trap_Phys_IsSleeping(vmargs.v[0].i);
			break;
		case VM_GAPIPHYSGETAABBMINS:
		case VM_GAPIPHYSGETAABBMAXS: {
			vec3_t mins, maxs;
			trap_Phys_GetAABB(vmargs.v[0].i, mins, maxs);
			VectorCopy(func_id == VM_GAPIPHYSGETAABBMINS ? mins : maxs, vmresult.v.vector);
			vmresult.v.vector[3] = 0.0f;
			vmresult.t = JS_TYPE_VECTOR3;
			break;
		}
		case VM_GAPIPHYSWELD:
			if(!JS_VMArgIsVector3(2)) {
				JS_VMReturnBool(false);
				break;
			}
			trap_Phys_Weld(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].vector[0], vmargs.v[2].vector[1], vmargs.v[2].vector[2]);
			JS_VMReturnBool(true);
			break;
		case VM_GAPIPHYSSETMASS: {
			int id = vmargs.v[0].i;
			float mass = vmargs.v[1].f;
			bool ok = (vmargs.t[1] == JS_TYPE_INT || vmargs.t[1] == JS_TYPE_FLOAT) && id >= 0 && id < MAX_GENTITIES && g_entities[id].inuse && g_entities[id].s.eType == ET_PHYSICS && mass >= 0.0f && mass <= 1000000.0f;
			if(ok) {
				g_entities[id].physicsMass = mass;
				trap_Phys_SetMass(id, mass);
			}
			vmresult.t = JS_TYPE_INT;
			vmresult.v.i = ok ? 1 : 0;
			break;
		}
		case VM_GAPIENTITYSETHEALTH: {
			int id = vmargs.v[0].i;
			int health = vmargs.v[1].i;
			bool ok = (vmargs.t[1] == JS_TYPE_INT) && id >= 0 && id < MAX_GENTITIES && g_entities[id].inuse && health >= -1;
			if(ok) {
				g_entities[id].health = health;
				if(g_entities[id].physicsIsProp && g_entities[id].physicsBreakable) g_entities[id].takedamage = (health != -1);
			}
			vmresult.t = JS_TYPE_INT;
			vmresult.v.i = ok ? 1 : 0;
			break;
		}
		case VM_GAPIPHYSCREATESHAPE:
			vmresult.t = JS_TYPE_INT;
			vmresult.v.i = trap_Phys_CreateShape(vmargs.v[0].i, vmargs.v[1].s, vmargs.t[2] == JS_TYPE_NONE ? true : (vmargs.v[2].i != 0));
			break;
		case VM_GAPIPHYSDELETEOBJECT:
			trap_Phys_DeleteObject(vmargs.v[0].i);
			vmresult.t = JS_TYPE_INT;
			vmresult.v.i = 1;
			break;
		case VM_GAPIPHYSCREATEMODEL: {
			int id = vmargs.v[0].i, modelIndex = vmargs.v[1].i;
			vec3_t origin;
			if(!JS_VMArgIsVector3(2)) {
				JS_VMReturnBool(false);
				break;
			}
			VectorCopy(vmargs.v[2].vector, origin);
			trap_Phys_CreateModel(id, modelIndex, origin[0], origin[1], origin[2], vmargs.v[3].f);
			JS_VMReturnBool(true);
			break;
		}
		case VM_GAPIPHYSCREATECAPSULE: {
			physCapsuleDef_t def;
			if(!JS_VMArgIsVector3(3) || !JS_VMArgIsVector3(4) || !JS_VMArgIsVector4(5)) {
				JS_VMReturnBool(false);
				break;
			}
			memset(&def, 0, sizeof(def));
			def.radius = vmargs.v[1].f;
			def.cylinderLength = vmargs.v[2].f;
			memcpy(def.axis, vmargs.v[3].vector, sizeof(float) * 3);
			memcpy(def.center, vmargs.v[4].vector, sizeof(float) * 3);
			memcpy(def.quat, vmargs.v[5].vector, sizeof(float) * 4);
			def.mass = vmargs.v[6].f;
			def.linearDamping = vmargs.v[7].f;
			def.angularDamping = vmargs.v[8].f;
			trap_Phys_CreateCapsule(vmargs.v[0].i, &def);
			JS_VMReturnBool(true);
			break;
		}
		case VM_GAPIPHYSCREATECONETWIST: {
			physConeTwistDef_t def;
			if(!JS_VMArgIsVector3(2) || !JS_VMArgIsVector3(3)) {
				JS_VMReturnBool(false);
				break;
			}
			memset(&def, 0, sizeof(def));
			def.entityA = vmargs.v[0].i;
			def.entityB = vmargs.v[1].i;
			memcpy(def.pivot, vmargs.v[2].vector, sizeof(float) * 3);
			memcpy(def.axis, vmargs.v[3].vector, sizeof(float) * 3);
			def.swing1 = vmargs.v[4].f;
			def.swing2 = vmargs.v[5].f;
			def.twist = vmargs.v[6].f;
			trap_Phys_CreateConeTwist(&def);
			JS_VMReturnBool(true);
			break;
		}
		case VM_GAPIPHYSIGNORECOLLISIONGROUP: {
			int ids[MAX_JS_ARGS];
			int count = 0;
			for(int i = 0; i < MAX_JS_ARGS && vmargs.t[i] != JS_TYPE_NONE; ++i) {
				if(vmargs.t[i] == JS_TYPE_INT) ids[count++] = vmargs.v[i].i;
			}
			trap_Phys_IgnoreCollisionGroup(ids, count);
			vmresult.t = JS_TYPE_INT;
			vmresult.v.i = 1;
			break;
		}
		case VM_GAPIPHYSGETWATERSAMPLE: {
			float points[225 * 4];
			vec3_t localMins, localMaxs;
			int index = vmargs.v[1].i;
			trap_Phys_GetWaterSamples(vmargs.v[0].i, points, localMins, localMaxs);
			if(index < 0 || index >= 225) index = 0;
			memcpy(vmresult.v.vector, &points[index * 4], sizeof(float) * 4);
			vmresult.t = JS_TYPE_VECTOR4;
			break;
		}

		case VM_GAPIPLAYERCROSHAIRPOINT: {
			int clientNum = vmargs.v[0].i;
			vmresult.v.f = (clientNum >= 0 && clientNum < level.maxclients && g_entities[clientNum].client) ? GAPI_PlayerCrosshairPoint(&g_entities[clientNum], vmargs.v[1].f, vmargs.v[2].i) : 0.0f;
			vmresult.t = JS_TYPE_FLOAT;
			break;
		}
		case VM_GAPINPCSPAWN:
			vmresult.v.i = GAPI_NPCSpawn(vmargs.v[0].s, vmargs.v[1].s, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].f);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_GAPISPAWNINT: {
			int out = 0;
			G_SpawnInt(vmargs.v[0].s, vmargs.v[1].s, &out);
			vmresult.v.i = out;
			vmresult.t = JS_TYPE_INT;
			break;
		}
		case VM_GAPISPAWNFLOAT: {
			float out = 0.0f;
			G_SpawnFloat(vmargs.v[0].s, vmargs.v[1].s, &out);
			vmresult.v.f = out;
			vmresult.t = JS_TYPE_FLOAT;
			break;
		}
		case VM_GAPISPAWNSTRING: {
			char* out = NULL;
			G_SpawnString(vmargs.v[0].s, vmargs.v[1].s, &out);
			StringCopy(vmresult.v.s, out ? out : "", MAX_JS_STRINGSIZE);
			vmresult.t = JS_TYPE_STRING;
			break;
		}
		case VM_GAPISPAWNVECTOR: {
			vec3_t out;
			G_SpawnVector(vmargs.v[0].s, vmargs.v[1].s, out);
			vmresult.v.vector[0] = out[0];
			vmresult.v.vector[1] = out[1];
			vmresult.v.vector[2] = out[2];
			vmresult.v.vector[3] = 0.0f;
			vmresult.t = JS_TYPE_VECTOR3;
			break;
		}
#endif
#ifndef GAME
		case VM_APICGUI: API_CGUI(vmargs.v[0].i, vmargs.v[2].i, vmargs.v[3].i, vmargs.v[4].i, vmargs.v[5].i); break;
		case VM_APIGLCONFIG: API_GLConfig(vmargs.v[0].i, vmargs.v[2].i, vmargs.v[3].i, vmargs.v[4].i, vmargs.v[5].i); break;
		case VM_DRAWSTRING: drawString(vmargs.v[0].f, vmargs.v[1].f, vmargs.v[2].s, vmargs.v[3].i, cgui.colors[vmargs.v[4].i], vmargs.v[5].f, vmargs.v[6].i); break;
		case VM_DRAWSTRINGADJUSTED: drawStringAdjusted(vmargs.v[0].f, vmargs.v[1].f, vmargs.v[2].s, vmargs.v[3].i, cgui.colors[vmargs.v[4].i], vmargs.v[5].f, vmargs.v[6].i); break;
		case VM_DRAWRECTANGLE: drawRoundedRect(vmargs.v[0].f, vmargs.v[1].f, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, cgui.colors[vmargs.v[5].i], vmargs.v[6].i); break;
		case VM_DRAWSHADER: drawColoredShader(vmargs.v[0].f, vmargs.v[1].f, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].s, cgui.colors[vmargs.v[5].i]); break;
#endif
#ifdef CGAME
		case VM_APIWEAPONFX: API_WeaponFX(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[3].i, vmargs.v[4].i, vmargs.v[5].i, vmargs.v[6].i); break;
		case VM_APIHUD: API_HUD(vmargs.v[0].i, vmargs.v[2].i, vmargs.v[3].i, vmargs.v[4].i, vmargs.v[5].i); break;
		case VM_APICLIENTPLAYER: API_ClientPlayer(vmargs.v[0].i, vmargs.v[2].i, vmargs.v[3].i, vmargs.v[4].i, vmargs.v[5].i); break;
		case VM_HUDCOUNTER: CG_HUDCounter(vmargs.v[0].f, vmargs.v[1].f, vmargs.v[2].s, vmargs.v[3].s); break;
		case VM_NOTIFY: CG_AddNotify(vmargs.v[0].s, vmargs.v[1].i, vmargs.v[2].i, vmargs.v[3].s); break;
#endif
#ifdef UI
		case VM_APISHELL: API_Shell(vmargs.v[0].i, vmargs.v[2].i, vmargs.v[3].i, vmargs.v[4].i, vmargs.v[5].i); break;
		case VM_APIWINDOW: API_Window(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[3].i, vmargs.v[4].i, vmargs.v[5].i, vmargs.v[6].i); break;
		case VM_APIELEMENT: API_Element(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].i, vmargs.v[4].i, vmargs.v[5].i, vmargs.v[6].i, vmargs.v[7].i); break;
		case VM_ITEMFOCUSED:
			vmresult.v.i = UI_ItemFocused(&shell.window[vmargs.v[0].i].element[vmargs.v[1].i]);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CURSORINWINDOW:
			vmresult.v.i = UI_CursorInWindowRect(&shell.window[vmargs.v[0].i], vmargs.v[1].f, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CLOSEWINDOW: UI_CloseWindow(vmargs.v[0].i); break;
		case VM_CLEARWINDOW: UI_ClearWindow(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].i); break;
		case VM_TELEPORTWINDOWTOPLAYER: UI_Move3DWindow(vmargs.v[0].i, vmargs.v[1].f); break;
		case VM_GETFREEELEMENT:
			vmresult.v.i = UI_GetElementFree(vmargs.v[0].i);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATEWINDOW:
			vmresult.v.i = UI_Window(vmargs.v[0].i, vmargs.v[1].s, vmargs.v[2].s, vmargs.v[3].s, vmargs.v[4].i, vmargs.v[5].f, vmargs.v[6].f, vmargs.v[7].i, vmargs.v[8].i, vmargs.v[9].i);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATEWINDOWBUTTON:
			vmresult.v.i = UI_WindowButton(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].s, vmargs.v[4].i, vmargs.v[5].i, vmargs.v[6].f);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATEPICTURE:
			vmresult.v.i = UI_Picture(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].s, vmargs.v[7].i, vmargs.v[8].i);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATEBUTTON:
			vmresult.v.i = UI_Button(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].s, vmargs.v[7].i, vmargs.v[8].i, vmargs.v[9].f);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATECHECKBOX:
			vmresult.v.i = UI_Checkbox(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].s, vmargs.v[7].i, vmargs.v[8].i, vmargs.v[9].f, vmargs.v[10].s);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATESLIDER:
			vmresult.v.i = UI_Slider(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].s, vmargs.v[7].i, vmargs.v[8].i, vmargs.v[9].f, vmargs.v[10].s, vmargs.v[11].f, vmargs.v[12].f, vmargs.v[13].i);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATEACTION:
			vmresult.v.i = UI_Action(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].s, vmargs.v[7].i, vmargs.v[8].i, vmargs.v[9].f, vmargs.v[10].s);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATESPIN:
			vmresult.v.i = UI_Spin(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].s, vmargs.v[7].i, vmargs.v[8].i, vmargs.v[9].f, vmargs.v[10].s, vmargs.v[11].i);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATEFIELD:
			vmresult.v.i = UI_Field(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].s, vmargs.v[7].i, vmargs.v[8].i, vmargs.v[9].f, vmargs.v[10].s);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_CREATELIST:
			vmresult.v.i = UI_List(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f, vmargs.v[6].f, vmargs.v[7].i, vmargs.v[8].i, vmargs.v[9].i, vmargs.v[10].i);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_LISTADDFILES:
			vmresult.v.i = UI_ListAddFiles(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].s, vmargs.v[3].s, vmargs.v[4].s, vmargs.v[5].i);
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_LISTCLEAR:
			UI_ListClear(vmargs.v[0].i, vmargs.v[1].i);
			vmresult.v.i = 1;
			vmresult.t = JS_TYPE_INT;
			break;
		case VM_SETMARGIN: UI_SetMargin(vmargs.v[0].i, vmargs.v[1].i, vmargs.v[2].f, vmargs.v[3].f, vmargs.v[4].f, vmargs.v[5].f); break;
		case VM_GETELEMENTTEXTWIDTH:
			vmresult.v.f = UI_ElementTextWidth(vmargs.v[0].i, vmargs.v[1].i);
			vmresult.t = JS_TYPE_FLOAT;
			break;
#endif
	}
}
