/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// tr_light.c
//
// Единый рантайм-путь освещения динамических энтити/моделей: запечённая
// сетка видимости солнца + light-энтити карты (classname "light") + dlight-ы.
// Запечённый LightGrid полностью удалён.

#include "tr_local.h"

#define DLIGHT_AT_RADIUS 16
// at the edge of a dlight's influence, this amount of light will be added

#define SUN_GRID_TRACE_DISTANCE 65536.0f
#define SUN_GRID_TRACE_START_OFFSET 2.0f

#define SUN_GRID_NEG_X (1 << 0)
#define SUN_GRID_POS_X (1 << 1)
#define SUN_GRID_NEG_Y (1 << 2)
#define SUN_GRID_POS_Y (1 << 3)
#define SUN_GRID_NEG_Z (1 << 4)
#define SUN_GRID_POS_Z (1 << 5)

#define SUN_GRID_CACHE_MAGIC "NSUNLIT1"
/* Bump when the sun-grid bake algorithm or cache metadata changes. */
#define SUN_GRID_CACHE_VERSION 1

typedef struct {
	char magic[8];
	int version;
	int headerSize;
	int mapChecksum;
	int gridChecksum;
	int dims[3];
	vec3_t mins;
	float cellSize;
	vec3_t sunDirection;
	float sunScale;
	float skyScale;
	float propagationCoeff;
	int propagationPasses;
	int dataSize;
} sunGridCacheHeader_t;

static void R_ComputeRuntimeEntityLight(trRefEntity_t* ent, entityLightState_t* state);

/*
===============
R_TransformDlights

Transforms the origins of an array of dlights.
Used by both the front end (for DlightBmodel) and
the back end (before doing the lighting calculation)
===============
*/
void R_TransformDlights(int count, dlight_t* dl, orientationr_t* or) {
	int i;
	vec3_t temp;

	for(i = 0; i < count; i++, dl++) {
		VectorSubtract(dl->origin, or->origin, temp);
		dl->transformed[0] = DotProduct(temp, or->axis[0]);
		dl->transformed[1] = DotProduct(temp, or->axis[1]);
		dl->transformed[2] = DotProduct(temp, or->axis[2]);
	}
}

/*
=================
R_DlightEntityMask

Return the bit mask of lights whose bounding spheres intersect an entity's
local-space bounds.  The mask is consumed by the regular additive dlight pass,
so it is also what enables per-pixel shadows on IQM entities.
=================
*/
dlightMask_t R_DlightEntityMask(const vec3_t bounds[2]) {
	int i, j;
	dlightMask_t mask;
	dlight_t* dl;

	DlightMask_Clear(&mask);
	if(!tr.refdef.num_dlights || !bounds) return mask;

	R_TransformDlights(tr.refdef.num_dlights, tr.refdef.dlights, &tr.or);

	for(i = 0; i < tr.refdef.num_dlights && i < MAX_DLIGHTS; i++) {
		vec3_t localForward;
		dl = &tr.refdef.dlights[i];

		if(r_dynamicLightCull->integer) {
			for(j = 0; j < 3; j++) {
				if(dl->transformed[j] - bounds[1][j] > dl->radius) break;
				if(bounds[0][j] - dl->transformed[j] > dl->radius) break;
			}
			if(j != 3) continue;

			// For projectors, also reject entity bounds that are wholly outside
			// the cone. Transform the direction into the same local space as the
			// transformed light origin before testing the entity's local bounds.
			if(dl->type == DLIGHT_PROJECTOR) {
				vec3_t center, halfSize, toCenter;
				float boundRadius, forwardDistance, radialSq, coneRadius;
				VectorSet(center, (bounds[0][0] + bounds[1][0]) * 0.5f, (bounds[0][1] + bounds[1][1]) * 0.5f, (bounds[0][2] + bounds[1][2]) * 0.5f);
				VectorSet(halfSize, (bounds[1][0] - bounds[0][0]) * 0.5f, (bounds[1][1] - bounds[0][1]) * 0.5f, (bounds[1][2] - bounds[0][2]) * 0.5f);
				boundRadius = VectorLength(halfSize);
				VectorSubtract(center, dl->transformed, toCenter);
				for(j = 0; j < 3; j++) localForward[j] = DotProduct(dl->forward, tr.or.axis[j]);
				VectorNormalize(localForward);
				forwardDistance = DotProduct(toCenter, localForward);
				if(forwardDistance + boundRadius <= 0.0f || forwardDistance - boundRadius >= dl->radius) continue;
				radialSq = VectorLengthSquared(toCenter) - forwardDistance * forwardDistance;
				coneRadius = Com_Clamp(0.0f, dl->radius, forwardDistance) * dl->coneTangent + boundRadius;
				if(radialSq > coneRadius * coneRadius) continue;
			}
		}

		DlightMask_Set(&mask, i);
	}

	return mask;
}

/*
=============
R_DlightBmodel

Determine which dynamic lights may effect this bmodel
=============
*/
void R_DlightBmodel(bmodel_t* bmodel) {
	int i;
	dlightMask_t mask;
	msurface_t* surf;

	mask = R_DlightEntityMask(bmodel->bounds);
	DlightMask_Copy(&tr.currentEntity->needDlights, &mask);

	// Set the light mask on all the surfaces in this inline model.
	for(i = 0; i < bmodel->numSurfaces; i++) {
		surf = tr.world->surfaces + bmodel->firstSurface + i;

		switch(*surf->data) {
			case SF_FACE:
			case SF_GRID:
			case SF_TRIANGLES: DlightMask_Copy(&((srfBspSurface_t*)surf->data)->dlightBits, &mask); break;
			default: break;
		}
	}
}

/*
=============================================================================

RUNTIME ENTITY LIGHTING

Единый расчёт освещения энтити на точке: вклад солнца, ближайших light-энтити
карты (с опциональной трассировкой) и dlight-ов складывается в ambientLight /
directedLight, направление результирующего направленного света — lightDir.
lightgrid не используется.

=============================================================================
*/

/*
=================
R_TraceWorld

Луч через мир (только world-модель, brush-модели движков игры рендереру
недоступны). Рендерер подгружается движком как отдельная библиотека, поэтому
qcommon вызывается через refimport (ri.CM_BoxTrace / ri.CM_InlineModel).
Возвращает false, если трассировка недоступна (указатели не заполнены) —
тогда вызвавшие функции считают лучи неперекрытыми (r_entityLightTrace
фактически выключена).
=================
*/
static bool R_TraceWorld(const vec3_t start, const vec3_t end, trace_t* trace) {
	static bool warnedMissing;

	if(!ri.CM_BoxTrace || !ri.CM_InlineModel) {
		if(!warnedMissing) {
			warnedMissing = true;
			ri.Printf(PRINT_WARNING, "WARNING: r_entityLightTrace disabled - refimport does not provide CM_BoxTrace/CM_InlineModel\n");
		}
		return false;
	}

	if(!tr.world) return false;

	ri.CM_BoxTrace(trace, start, end, vec3_origin, vec3_origin, ri.CM_InlineModel(0), CONTENTS_SOLID, false);
	return true;
}

/*
=================
R_LightTraceBlocked

Перекрыт ли луч от энтити к источнику (light-энтити, dlight-ы) обычной
геометрией. true — свет перекрыт.
=================
*/
static bool R_LightTraceBlocked(const vec3_t start, const vec3_t end) {
	trace_t trace;

	if(!R_TraceWorld(start, end, &trace)) return false;
	return (trace.fraction < 1.0f);
}

/*
=================
Entity sunlight grid

The grid stores one byte per cell: 0 means fully shadowed, 255 means fully
sunlit. Direct visibility is baked once per cell. Afterwards, sunlight is
propagated through cached clear links between the six axis neighbours.
=================
*/
static bool R_SunGridTraceClear(const vec3_t start, const vec3_t end) {
	trace_t trace;

	if(!R_TraceWorld(start, end, &trace)) return true;
	if(trace.startsolid || trace.allsolid) return false;
	if(trace.fraction >= 1.0f) return true;
	/* Sky surfaces are not blockers for entity sunlight. */
	return (trace.surfaceFlags & SURF_SKY) != 0;
}

/*
=================
R_SunGridUpdateScreen

The renderer cannot call SCR_UpdateScreen directly: it lives in the client
module. The optional refimport callback is wired by the client and must only
refresh the loading UI (never re-enter active scene rendering).
=================
*/
static void R_SunGridUpdateScreen(void) {
	if(ri.UpdateScreen) ri.UpdateScreen();
}

/* Update the loading UI cvar at 5%% intervals without flooding the console. */
static void R_SunGridSetProgress(int pass, int completedCells, int totalCells, int* lastPercent) {
	int percent;
	char progress[96];

	if(totalCells <= 0 || !lastPercent) return;
	percent = (int)(((double)completedCells * 100.0) / (double)totalCells);
	percent = Com_Clamp(0, 100, percent);
	percent = (percent / 5) * 5;
	if(percent <= *lastPercent) return;

	*lastPercent = percent;
	Com_sprintf(progress, sizeof(progress), "Build light cache [pass %d]: %d%%...", pass, percent);
	ri.Cvar_Set("renderer.light.generation.progress", progress);
	R_SunGridUpdateScreen();
}

static void R_SunGridSetProgressText(const char* text) {
	ri.Cvar_Set("renderer.light.generation.progress", text);
	R_SunGridUpdateScreen();
}

static bool R_SunGridWorldBounds(world_t* world, vec3_t bounds[2]) {
	int i, j;
	int numWorldSurfaces;
	bool haveBounds = false;

	if(!world || !world->surfaces || world->numWorldSurfaces <= 0) return false;
	numWorldSurfaces = MIN(world->numWorldSurfaces, world->numsurfaces);

	for(i = 0; i < numWorldSurfaces; i++) {
		msurface_t* surface = &world->surfaces[i];
		srfBspSurface_t* bsp;

		/* Sky geometry never defines the entity-sunlight grid AABB. */
		if(surface->isSky || (surface->shader && surface->shader->isSky)) continue;
		if(!surface->data) continue;
		if(*surface->data != SF_FACE && *surface->data != SF_GRID && *surface->data != SF_TRIANGLES) continue;

		bsp = (srfBspSurface_t*)surface->data;
		if(!bsp->verts || bsp->numVerts <= 0) continue;

		for(j = 0; j < bsp->numVerts; j++) {
			if(!haveBounds) {
				VectorCopy(bsp->verts[j].xyz, bounds[0]);
				VectorCopy(bsp->verts[j].xyz, bounds[1]);
				haveBounds = true;
			} else {
				AddPointToBounds(bsp->verts[j].xyz, bounds[0], bounds[1]);
			}
		}
	}

	return haveBounds;
}

static void R_SunGridCellCenter(const vec3_t gridMins, float cellSize, int x, int y, int z, vec3_t point) {
	point[0] = gridMins[0] + ((float)x + 0.5f) * cellSize;
	point[1] = gridMins[1] + ((float)y + 0.5f) * cellSize;
	point[2] = gridMins[2] + ((float)z + 0.5f) * cellSize;
}

static int R_SunGridIndex(const world_t* world, int x, int y, int z) { return (z * world->entitySunGridDims[1] + y) * world->entitySunGridDims[0] + x; }

static void R_SunGridSetLink(byte* links, int indexA, int indexB, const vec3_t pointA, const vec3_t pointB, byte bitA, byte bitB) {
	if(!R_SunGridTraceClear(pointA, pointB)) return;
	links[indexA] |= bitA;
	links[indexB] |= bitB;
}

static bool R_PropagateEntitySunGrid(world_t* world, float coeff, int passes) {
	byte* scratch;
	byte* current;
	byte* next;
	int totalCells;
	int x, y, z, pass;
	bool anyChanged;

	if(!world || !world->entitySunGrid || !world->entitySunGridDirect || !world->entitySunGridLinks) return false;

	totalCells = world->entitySunGridDims[0] * world->entitySunGridDims[1] * world->entitySunGridDims[2];
	if(totalCells <= 0) return false;

	current = world->entitySunGrid;
	scratch = (byte*)ri.Malloc(totalCells);
	if(!scratch) {
		ri.Printf(PRINT_WARNING, "WARNING: unable to allocate temporary entity sunlight propagation buffer\n");
		Com_Memcpy(world->entitySunGrid, world->entitySunGridDirect, totalCells);
		return false;
	}
	next = scratch;
	Com_Memcpy(current, world->entitySunGridDirect, totalCells);

	coeff = Com_Clamp(0.0f, 1.0f, coeff);
	passes = Com_Clamp(0, 32, passes);

	for(pass = 0; pass < passes && coeff > 0.0f; pass++) {
		anyChanged = false;
		Com_Memcpy(next, current, totalCells);

		for(z = 0; z < world->entitySunGridDims[2]; z++) {
			for(y = 0; y < world->entitySunGridDims[1]; y++) {
				for(x = 0; x < world->entitySunGridDims[0]; x++) {
					int index = R_SunGridIndex(world, x, y, z);
					int propagated = (int)((float)current[index] * coeff);
					byte links;
					int neighbour;

					/* Stop once the attenuated value falls below one. */
					if(propagated < 1) continue;
					links = world->entitySunGridLinks[index];

					if((links & SUN_GRID_NEG_X) && x > 0) {
						neighbour = index - 1;
						if(propagated > next[neighbour]) {
							next[neighbour] = (byte)propagated;
							anyChanged = true;
						}
					}
					if((links & SUN_GRID_POS_X) && x + 1 < world->entitySunGridDims[0]) {
						neighbour = index + 1;
						if(propagated > next[neighbour]) {
							next[neighbour] = (byte)propagated;
							anyChanged = true;
						}
					}
					if((links & SUN_GRID_NEG_Y) && y > 0) {
						neighbour = index - world->entitySunGridDims[0];
						if(propagated > next[neighbour]) {
							next[neighbour] = (byte)propagated;
							anyChanged = true;
						}
					}
					if((links & SUN_GRID_POS_Y) && y + 1 < world->entitySunGridDims[1]) {
						neighbour = index + world->entitySunGridDims[0];
						if(propagated > next[neighbour]) {
							next[neighbour] = (byte)propagated;
							anyChanged = true;
						}
					}
					if((links & SUN_GRID_NEG_Z) && z > 0) {
						neighbour = index - world->entitySunGridDims[0] * world->entitySunGridDims[1];
						if(propagated > next[neighbour]) {
							next[neighbour] = (byte)propagated;
							anyChanged = true;
						}
					}
					if((links & SUN_GRID_POS_Z) && z + 1 < world->entitySunGridDims[2]) {
						neighbour = index + world->entitySunGridDims[0] * world->entitySunGridDims[1];
						if(propagated > next[neighbour]) {
							next[neighbour] = (byte)propagated;
							anyChanged = true;
						}
					}
				}
			}
		}

		{
			byte* swap = current;
			current = next;
			next = swap;
		}
		if(!anyChanged) break;
	}

	if(current != world->entitySunGrid) Com_Memcpy(world->entitySunGrid, current, totalCells);
	ri.Free(scratch);
	return true;
}

void R_FreeEntitySunGrid(world_t* world) {
	if(!world) return;
	if(world->entitySunGrid) ri.Free(world->entitySunGrid);
	if(world->entitySunGridDirect) ri.Free(world->entitySunGridDirect);
	if(world->entitySunGridLinks) ri.Free(world->entitySunGridLinks);
	world->entitySunGrid = NULL;
	world->entitySunGridDirect = NULL;
	world->entitySunGridLinks = NULL;
	world->entitySunGridDims[0] = world->entitySunGridDims[1] = world->entitySunGridDims[2] = 0;
	VectorClear(world->entitySunGridMins);
	world->entitySunGridCellSize = 0.0f;
	world->entitySunGridValid = false;
}

static void R_SunGridCachePath(const world_t* world, char* path, int pathSize) {
	Com_sprintf(path, pathSize, "maps/%s.lit", world->baseName);
}

static bool R_SunGridCacheFloatMatches(float a, float b, float epsilon) {
	return fabsf(a - b) <= epsilon;
}

static unsigned int R_SunGridCacheChecksum(const byte* data, int size) {
	unsigned int hash = 2166136261u;
	int i;

	for(i = 0; i < size; i++) {
		hash ^= data[i];
		hash *= 16777619u;
	}
	return hash;
}

static bool R_LoadEntitySunGridCache(world_t* world, const char* path, unsigned int mapChecksum,
	const int dims[3], const vec3_t gridMins, float cellSize, const vec3_t sunDirection,
	float sunScale, float skyScale, float coeff, int passes, int totalCells, bool* canSave) {
	void* fileBuffer = NULL;
	long fileSize;
	sunGridCacheHeader_t header;
	byte* cachedGrid;
	int i;
	long expectedSize = (long)sizeof(header) + (long)totalCells;

	if(canSave) *canSave = true;

	fileSize = ri.FS_ReadFile(path, &fileBuffer);
	if(fileSize <= 0 || !fileBuffer) {
		if(fileBuffer) ri.FS_FreeFile(fileBuffer);
		return false;
	}

	/* Do not overwrite an unrelated .lit file (for example, coloured-light data). */
	if(fileSize < (long)(sizeof(SUN_GRID_CACHE_MAGIC) - 1) ||
	   memcmp(fileBuffer, SUN_GRID_CACHE_MAGIC, sizeof(SUN_GRID_CACHE_MAGIC) - 1) != 0) {
		if(canSave) *canSave = false;
		ri.FS_FreeFile(fileBuffer);
		ri.Printf(PRINT_WARNING, "WARNING: %s exists but is not an entity sunlight cache; leaving it untouched\n", path);
		return false;
	}

	if(fileSize != expectedSize || fileSize < (long)sizeof(header)) {
		ri.FS_FreeFile(fileBuffer);
		ri.Printf(PRINT_DEVELOPER, "...entity sunlight cache %s has unexpected size; rebuilding\n", path);
		return false;
	}

	Com_Memcpy(&header, fileBuffer, sizeof(header));
	if(LittleLong(header.version) != SUN_GRID_CACHE_VERSION ||
	   LittleLong(header.headerSize) != (int)sizeof(header)) {
		ri.FS_FreeFile(fileBuffer);
		ri.Printf(PRINT_DEVELOPER, "...entity sunlight cache %s has an unsupported version; rebuilding\n", path);
		return false;
	}

	if(LittleLong(header.mapChecksum) != (int)mapChecksum ||
	   LittleLong(header.dataSize) != totalCells ||
	   LittleLong(header.gridChecksum) != (int)R_SunGridCacheChecksum((byte*)fileBuffer + sizeof(header), totalCells) ||
	   LittleLong(header.dims[0]) != dims[0] ||
	   LittleLong(header.dims[1]) != dims[1] ||
	   LittleLong(header.dims[2]) != dims[2] ||
	   !R_SunGridCacheFloatMatches(LittleFloat(header.cellSize), cellSize, 0.001f) ||
	   !R_SunGridCacheFloatMatches(LittleFloat(header.sunScale), sunScale, 0.0001f) ||
	   !R_SunGridCacheFloatMatches(LittleFloat(header.skyScale), skyScale, 0.0001f) ||
	   !R_SunGridCacheFloatMatches(LittleFloat(header.propagationCoeff), coeff, 0.0001f) ||
	   LittleLong(header.propagationPasses) != passes) {
		ri.FS_FreeFile(fileBuffer);
		ri.Printf(PRINT_DEVELOPER, "...entity sunlight cache %s is stale; rebuilding\n", path);
		return false;
	}

	for(i = 0; i < 3; i++) {
		if(!R_SunGridCacheFloatMatches(LittleFloat(header.mins[i]), gridMins[i], 0.01f) ||
		   !R_SunGridCacheFloatMatches(LittleFloat(header.sunDirection[i]), sunDirection[i], 0.0001f)) {
			ri.FS_FreeFile(fileBuffer);
			ri.Printf(PRINT_DEVELOPER, "...entity sunlight cache %s has different grid bounds or sun direction; rebuilding\n", path);
			return false;
		}
	}

	cachedGrid = (byte*)ri.Malloc(totalCells);
	if(!cachedGrid) {
		ri.FS_FreeFile(fileBuffer);
		ri.Printf(PRINT_WARNING, "WARNING: unable to allocate %d bytes for entity sunlight cache\n", totalCells);
		return false;
	}
	Com_Memcpy(cachedGrid, (byte*)fileBuffer + sizeof(header), totalCells);
	ri.FS_FreeFile(fileBuffer);

	R_FreeEntitySunGrid(world);
	world->entitySunGrid = cachedGrid;
	world->entitySunGridDims[0] = dims[0];
	world->entitySunGridDims[1] = dims[1];
	world->entitySunGridDims[2] = dims[2];
	world->entitySunGridCellSize = cellSize;
	VectorCopy(gridMins, world->entitySunGridMins);
	world->entitySunGridValid = true;
	return true;
}

static void R_SaveEntitySunGridCache(const world_t* world, const char* path, unsigned int mapChecksum,
	const vec3_t sunDirection, float sunScale, float skyScale, float coeff, int passes) {
	sunGridCacheHeader_t header;
	byte* fileBuffer;
	void* verifyBuffer = NULL;
	long verifySize;
	bool verified;
	int totalCells;
	int fileSize;
	int i;

	if(!world || !world->entitySunGridValid || !world->entitySunGrid) return;
	totalCells = world->entitySunGridDims[0] * world->entitySunGridDims[1] * world->entitySunGridDims[2];
	if(totalCells <= 0) return;
	fileSize = (int)sizeof(header) + totalCells;

	fileBuffer = (byte*)ri.Malloc(fileSize);
	if(!fileBuffer) {
		ri.Printf(PRINT_WARNING, "WARNING: unable to allocate %d bytes to save entity sunlight cache\n", fileSize);
		return;
	}

	Com_Memset(&header, 0, sizeof(header));
	Com_Memcpy(header.magic, SUN_GRID_CACHE_MAGIC, sizeof(header.magic));
	header.version = LittleLong(SUN_GRID_CACHE_VERSION);
	header.headerSize = LittleLong((int)sizeof(header));
	header.mapChecksum = LittleLong((int)mapChecksum);
	header.gridChecksum = LittleLong((int)R_SunGridCacheChecksum(world->entitySunGrid, totalCells));
	for(i = 0; i < 3; i++) {
		header.dims[i] = LittleLong(world->entitySunGridDims[i]);
		header.mins[i] = LittleFloat(world->entitySunGridMins[i]);
		header.sunDirection[i] = LittleFloat(sunDirection[i]);
	}
	header.cellSize = LittleFloat(world->entitySunGridCellSize);
	header.sunScale = LittleFloat(sunScale);
	header.skyScale = LittleFloat(skyScale);
	header.propagationCoeff = LittleFloat(coeff);
	header.propagationPasses = LittleLong(passes);
	header.dataSize = LittleLong(totalCells);

	Com_Memcpy(fileBuffer, &header, sizeof(header));
	Com_Memcpy(fileBuffer + sizeof(header), world->entitySunGrid, totalCells);
	ri.FS_WriteFile(path, fileBuffer, fileSize);

	verifySize = ri.FS_ReadFile(path, &verifyBuffer);
	verified = verifyBuffer && verifySize == fileSize && memcmp(verifyBuffer, fileBuffer, fileSize) == 0;
	if(verifyBuffer) ri.FS_FreeFile(verifyBuffer);
	ri.Free(fileBuffer);

	if(verified) ri.Printf(PRINT_ALL, "...saved entity sunlight cache: %s (%d cells)\n", path, totalCells);
	else ri.Printf(PRINT_WARNING, "WARNING: failed to verify entity sunlight cache: %s\n", path);
}

void R_BuildEntitySunGrid(world_t* world, unsigned int mapChecksum) {
	vec3_t worldBounds[2];
	vec3_t gridMins;
	vec3_t start, end, point, neighbourPoint;
	vec3_t upDirection = {0.0f, 0.0f, 1.0f};
	byte* direct = NULL;
	byte* values = NULL;
	byte* links = NULL;
	float cellSize, coeff;
	float sunScale, skyScale;
	int passes, maxCells;
	int dims[3];
	int totalCells;
	int axis;
	int x, y, z;
	int completedCells;
	int lastProgress;
	char cachePath[MAX_QEXTENDEDPATH];
	bool canSaveCache = true;

	if(!world) return;
	if(!r_entitySunGrid || !r_entitySunGrid->integer) return;

	cellSize = r_entitySunGridSize ? (float)r_entitySunGridSize->integer : 128.0f;
	cellSize = Com_Clamp(16.0f, 1024.0f, cellSize);
	coeff = r_entityGridCoeff ? r_entityGridCoeff->value : 0.5f;
	sunScale = r_entitySunGridSunScale ? r_entitySunGridSunScale->value : 0.75f;
	skyScale = r_entitySunGridSkyScale ? r_entitySunGridSkyScale->value : 0.25f;
	sunScale = Com_Clamp(0.0f, 1.0f, sunScale);
	skyScale = Com_Clamp(0.0f, 1.0f, skyScale);
	passes = r_entityGridPasses ? r_entityGridPasses->integer : 8;
	coeff = Com_Clamp(0.0f, 1.0f, coeff);
	passes = Com_Clamp(0, 32, passes);
	maxCells = r_entitySunGridMaxCells ? r_entitySunGridMaxCells->integer : 1048576;
	maxCells = Com_Clamp(1024, 4194304, maxCells);

	if(!R_SunGridWorldBounds(world, worldBounds)) {
		R_FreeEntitySunGrid(world);
		ri.Printf(PRINT_WARNING, "WARNING: entity sunlight grid: no non-sky world geometry found; using unoccluded sunlight\n");
		return;
	}

	/* Pad one cell around the geometry AABB so entity origins above floors and near walls are covered. */
	for(axis = 0; axis < 3; axis++) {
		float extent;
		gridMins[axis] = worldBounds[0][axis] - cellSize;
		extent = (worldBounds[1][axis] - worldBounds[0][axis]) + 2.0f * cellSize;
		dims[axis] = (int)ceil(extent / cellSize);
		if(dims[axis] < 1) dims[axis] = 1;
	}

	/* Overflow-safe cell count validation. */
	if(dims[0] > maxCells || dims[1] > maxCells || dims[2] > maxCells || dims[0] > maxCells / dims[1] || dims[0] * dims[1] > maxCells / dims[2]) {
		R_FreeEntitySunGrid(world);
		ri.Printf(PRINT_WARNING, "WARNING: entity sunlight grid too large (%d x %d x %d cells, limit %d); increase r_entitySunGridSize or raise r_entitySunGridMaxCells\n", dims[0], dims[1], dims[2], maxCells);
		return;
	}
	totalCells = dims[0] * dims[1] * dims[2];
	if(totalCells <= 0) return;

	R_SunGridCachePath(world, cachePath, sizeof(cachePath));
	if(R_LoadEntitySunGridCache(world, cachePath, mapChecksum, dims, gridMins, cellSize,
		tr.sunDirection, sunScale, skyScale, coeff, passes, totalCells, &canSaveCache)) {
		ri.Printf(PRINT_ALL, "...loaded entity sunlight cache: %s (%d cells)\n", cachePath, totalCells);
		R_SunGridSetProgressText("");
		return;
	}

	direct = (byte*)ri.Malloc(totalCells);
	values = (byte*)ri.Malloc(totalCells);
	links = (byte*)ri.Malloc(totalCells);
	if(!direct || !values || !links) {
		if(direct) ri.Free(direct);
		if(values) ri.Free(values);
		if(links) ri.Free(links);
		R_FreeEntitySunGrid(world);
		ri.Printf(PRINT_WARNING, "WARNING: unable to allocate entity sunlight grid (%d cells); using unoccluded sunlight\n", totalCells);
		return;
	}

	Com_Memset(links, 0, totalCells);

	/*
	 * Pass 1: combine two independent visibility contributions per cell.
	 * Direct sun contributes sunScale; a strictly vertical (+Z) open-sky
	 * trace contributes skyScale. The weighted result is stored in one byte
	 * and then used as the seed for neighbour propagation.
	 */
	R_SunGridSetProgressText("Build light cache [pass 1]: 0%...");
	completedCells = 0;
	lastProgress = 0;
	for(z = 0; z < dims[2]; z++) {
		for(y = 0; y < dims[1]; y++) {
			for(x = 0; x < dims[0]; x++) {
				int index = (z * dims[1] + y) * dims[0] + x;
				float contribution = 0.0f;
				R_SunGridCellCenter(gridMins, cellSize, x, y, z, point);

				/* Sun-facing trace: follows the configured sun direction. */
				if(sunScale > 0.0f) {
					VectorMA(point, SUN_GRID_TRACE_START_OFFSET, tr.sunDirection, start);
					VectorMA(point, SUN_GRID_TRACE_DISTANCE, tr.sunDirection, end);
					if(R_SunGridTraceClear(start, end)) contribution += sunScale;
				}

				/* Roof test: a separate trace strictly upward, independent of sun angle. */
				if(skyScale > 0.0f) {
					VectorMA(point, SUN_GRID_TRACE_START_OFFSET, upDirection, start);
					VectorMA(point, SUN_GRID_TRACE_DISTANCE, upDirection, end);
					if(R_SunGridTraceClear(start, end)) contribution += skyScale;
				}

				direct[index] = (byte)Com_Clamp(0, 255, (int)(contribution * 255.0f + 0.5f));
				completedCells++;
				R_SunGridSetProgress(1, completedCells, totalCells, &lastProgress);
			}
		}
	}

	/* Pass 2: cache line-of-sight links to each positive axis neighbour (reverse link is symmetric). */
	R_SunGridSetProgressText("Build light cache [pass 2]: 0%...");
	completedCells = 0;
	lastProgress = 0;
	for(z = 0; z < dims[2]; z++) {
		for(y = 0; y < dims[1]; y++) {
			for(x = 0; x < dims[0]; x++) {
				int index = (z * dims[1] + y) * dims[0] + x;
				R_SunGridCellCenter(gridMins, cellSize, x, y, z, point);

				if(x + 1 < dims[0]) {
					int n = index + 1;
					R_SunGridCellCenter(gridMins, cellSize, x + 1, y, z, neighbourPoint);
					R_SunGridSetLink(links, index, n, point, neighbourPoint, SUN_GRID_POS_X, SUN_GRID_NEG_X);
				}
				if(y + 1 < dims[1]) {
					int n = index + dims[0];
					R_SunGridCellCenter(gridMins, cellSize, x, y + 1, z, neighbourPoint);
					R_SunGridSetLink(links, index, n, point, neighbourPoint, SUN_GRID_POS_Y, SUN_GRID_NEG_Y);
				}
				if(z + 1 < dims[2]) {
					int n = index + dims[0] * dims[1];
					R_SunGridCellCenter(gridMins, cellSize, x, y, z + 1, neighbourPoint);
					R_SunGridSetLink(links, index, n, point, neighbourPoint, SUN_GRID_POS_Z, SUN_GRID_NEG_Z);
				}
				completedCells++;
				R_SunGridSetProgress(2, completedCells, totalCells, &lastProgress);
			}
		}
	}

	/* Swap in the new grid only after direct visibility and neighbour links have been generated. */
	R_FreeEntitySunGrid(world);
	world->entitySunGridDirect = direct;
	world->entitySunGrid = values;
	world->entitySunGridLinks = links;
	world->entitySunGridDims[0] = dims[0];
	world->entitySunGridDims[1] = dims[1];
	world->entitySunGridDims[2] = dims[2];
	world->entitySunGridCellSize = cellSize;
	VectorCopy(gridMins, world->entitySunGridMins);

	if(!R_PropagateEntitySunGrid(world, coeff, passes)) Com_Memcpy(world->entitySunGrid, world->entitySunGridDirect, totalCells);
	world->entitySunGridValid = true;
	R_SunGridSetProgressText("");
	if(canSaveCache) R_SaveEntitySunGridCache(world, cachePath, mapChecksum, tr.sunDirection, sunScale, skyScale, coeff, passes);

	ri.Printf(PRINT_ALL, "...entity sunlight grid: %d x %d x %d (%d cells), cell %g, sun %.2f, open-sky %.2f, coeff %g, passes %d\n", dims[0], dims[1], dims[2], totalCells, cellSize, sunScale, skyScale, coeff, passes);
}

static byte R_SunGridValue(const world_t* world, int x, int y, int z) {
	int index;
	if(x < 0 || y < 0 || z < 0 || x >= world->entitySunGridDims[0] || y >= world->entitySunGridDims[1] || z >= world->entitySunGridDims[2]) {
		return 255;  // positions beyond the grid are fully sunlit by definition
	}
	index = (z * world->entitySunGridDims[1] + y) * world->entitySunGridDims[0] + x;
	return world->entitySunGrid[index];
}

static float R_SampleEntitySunGrid(const world_t* world, const vec3_t point) {
	float coordinate[3], fraction[3];
	int base[3];
	float value = 0.0f;
	int dx, dy, dz;

	if(!r_entitySunGrid || !r_entitySunGrid->integer || !world || !world->entitySunGridValid || !world->entitySunGrid) return 1.0f;

	/* Outside the padded grid the contract is explicitly full sunlight. */
	for(dx = 0; dx < 3; dx++) {
		float maxCoord = world->entitySunGridMins[dx] + world->entitySunGridDims[dx] * world->entitySunGridCellSize;
		if(point[dx] < world->entitySunGridMins[dx] || point[dx] > maxCoord) return 1.0f;
		coordinate[dx] = (point[dx] - world->entitySunGridMins[dx]) / world->entitySunGridCellSize - 0.5f;
		base[dx] = (int)floor(coordinate[dx]);
		fraction[dx] = coordinate[dx] - (float)base[dx];
	}

	for(dz = 0; dz <= 1; dz++) {
		for(dy = 0; dy <= 1; dy++) {
			for(dx = 0; dx <= 1; dx++) {
				float wx = dx ? fraction[0] : (1.0f - fraction[0]);
				float wy = dy ? fraction[1] : (1.0f - fraction[1]);
				float wz = dz ? fraction[2] : (1.0f - fraction[2]);
				value += (float)R_SunGridValue(world, base[0] + dx, base[1] + dy, base[2] + dz) * wx * wy * wz;
			}
		}
	}

	return Com_Clamp(0.0f, 1.0f, value * (1.0f / 255.0f));
}

/*
=================
R_RuntimeLightForPoint

Единый расчёт освещения энтити: солнце + light-энтити карты + dlight-ы.
BSP map lights can optionally be selected using the full model AABB.
Возвращает сумму вкладов в ambientLight / directedLight (шкала 0-255) и
направление доминирующего источника lightDir (нормализован, world space).
world — таблица light-энтити (tr.world или загружаемая карта при расчёте
вершинных направлений), traceLights — включена ли трассировка к локальным
light-энтити и dlight-ам с включёнными тенями (dl->shadows). Солнечная
видимость берётся только из предрассчитанной entitySunGrid; per-entity
трассировки к солнцу нет.
Типы источников отключаются кварами: r_entityBspLights, r_entitySun,
r_entityDlights, r_entityProjectors.
=================
*/
float R_BSPLightRadius(const lightEnt_t* light) {
	if(!light || light->brightness <= 0.0f) return 0.0f;

	/* Preserve the original linear light-key-to-radius mapping. */
	return light->brightness * r_entityLightDistance->value;
}

static float R_LinearLightFalloff(float dist, float radius) {
	if(radius <= 0.0f || dist >= radius) return 0.0f;
	return 1.0f - dist / radius;
}

/*
 * Ambient-only inverse-square attenuation for entity BSP lights.
 * Entity ambient is accumulated in the legacy 0..255 color scale and later
 * divided by 255 when uploaded as u_AmbientLight. Normalize the Q3Map2
 * inverse-square curve at the 16-unit minimum distance so the default
 * r_entityBSPLightAmbScale remains useful instead of becoming ~256x weaker.
 * The direct per-pixel BSP-light shader keeps its raw 1 / distance^2 term.
 */
static float R_EntityQ3PointLightAttenuation(float distSq) {
	if(distSq < 256.0f) distSq = 256.0f; /* 16 world-unit minimum distance */
	return 256.0f / distSq;
}

/*
 * Build the entity's world-space AABB from its local model bounds. Brush
 * models use their inline-model bounds, and IQM uses its model-wide bounds.
 * Transforming all eight corners
 * also handles rotated and non-uniformly scaled entities.
 */
static bool R_EntityWorldBounds(const trRefEntity_t* ent, vec3_t worldBounds[2]) {
	model_t* model;
	vec3_t localMins, localMaxs;
	int bits, axis;

	if(!ent || ent->e.reType != RT_MODEL || !ent->e.hModel) return false;
	model = R_GetModelByHandle(ent->e.hModel);
	if(!model) return false;

	switch(model->type) {
		case MOD_BRUSH:
			if(!model->bmodel) return false;
			VectorCopy(model->bmodel->bounds[0], localMins);
			VectorCopy(model->bmodel->bounds[1], localMaxs);
			break;

		case MOD_IQM: R_ModelBounds(ent->e.hModel, localMins, localMaxs); break;

		default: return false;
	}

	ClearBounds(worldBounds[0], worldBounds[1]);
	for(bits = 0; bits < 8; bits++) {
		vec3_t localPoint, worldPoint;
		for(axis = 0; axis < 3; axis++) {
			localPoint[axis] = (bits & (1 << axis)) ? localMaxs[axis] : localMins[axis];
		}
		worldPoint[0] = ent->e.origin[0] + localPoint[0] * ent->e.axis[0][0] + localPoint[1] * ent->e.axis[1][0] + localPoint[2] * ent->e.axis[2][0];
		worldPoint[1] = ent->e.origin[1] + localPoint[0] * ent->e.axis[0][1] + localPoint[1] * ent->e.axis[1][1] + localPoint[2] * ent->e.axis[2][1];
		worldPoint[2] = ent->e.origin[2] + localPoint[0] * ent->e.axis[0][2] + localPoint[1] * ent->e.axis[1][2] + localPoint[2] * ent->e.axis[2][2];
		AddPointToBounds(worldPoint, worldBounds[0], worldBounds[1]);
	}

	return true;
}

/* Squared distance from a point to an AABB, optionally returning its closest point. */
static float R_DistanceSquaredToBounds(const vec3_t point, const vec3_t bounds[2], vec3_t closestPoint) {
	float distSq = 0.0f;
	int axis;

	for(axis = 0; axis < 3; axis++) {
		float closest = Com_Clamp(bounds[0][axis], bounds[1][axis], point[axis]);
		float delta = point[axis] - closest;
		closestPoint[axis] = closest;
		distSq += delta * delta;
	}
	return distSq;
}

/*
 * Average entity-only inverse-square attenuation over a 3x3x3 AABB sample
 * grid. Samples outside the retained entity-light influence radius contribute
 * zero; this does not change the attenuation used by world lighting helpers.
 */
static float R_EntityAABBAverageQ3Attenuation(const vec3_t lightOrigin, const vec3_t bounds[2], float radius) {
	float sum = 0.0f;
	float radiusSq = radius * radius;
	int x, y, z;

	if(radius <= 0.0f) return 0.0f;
	for(z = 0; z < 3; z++) {
		for(y = 0; y < 3; y++) {
			for(x = 0; x < 3; x++) {
				vec3_t sample, delta;
				float distSq;
				sample[0] = bounds[0][0] + (bounds[1][0] - bounds[0][0]) * (0.5f * x);
				sample[1] = bounds[0][1] + (bounds[1][1] - bounds[0][1]) * (0.5f * y);
				sample[2] = bounds[0][2] + (bounds[1][2] - bounds[0][2]) * (0.5f * z);
				VectorSubtract(lightOrigin, sample, delta);
				distSq = VectorLengthSquared(delta);
				if(distSq < radiusSq) sum += R_EntityQ3PointLightAttenuation(distSq);
			}
		}
	}
	return sum / 27.0f;
}

/*
 * If the nearest point on a large AABB is occluded, try its centre and eight
 * corners. A source remains eligible if any sampled part of the model has a
 * clear BSP path to it.
 */
static bool R_EntityAABBLightVisible(const vec3_t lightOrigin, const vec3_t bounds[2], const vec3_t closestPoint, float radius) {
	vec3_t delta, sample;
	float radiusSq = radius * radius;
	int bits, axis;

	if(!R_LightTraceBlocked(closestPoint, lightOrigin)) return true;

	/* Centre sample. */
	for(axis = 0; axis < 3; axis++) sample[axis] = (bounds[0][axis] + bounds[1][axis]) * 0.5f;
	VectorSubtract(lightOrigin, sample, delta);
	if(VectorLengthSquared(delta) < radiusSq && !R_LightTraceBlocked(sample, lightOrigin)) return true;

	/* Corner samples catch long/rotated entities straddling a wall edge. */
	for(bits = 0; bits < 8; bits++) {
		for(axis = 0; axis < 3; axis++) sample[axis] = (bits & (1 << axis)) ? bounds[1][axis] : bounds[0][axis];
		VectorSubtract(lightOrigin, sample, delta);
		if(VectorLengthSquared(delta) < radiusSq && !R_LightTraceBlocked(sample, lightOrigin)) return true;
	}

	return false;
}

/*
 * selectedBspLights != NULL selects the entity path: BSP point lights are
 * cached individually and later rendered in separate per-pixel passes.
 * A NULL pointer preserves the aggregate behavior of the public point-light
 * query helpers (R_LightForPoint / R_LightDirForPoint).
 * When entityBounds is non-NULL and r_entityLightByAABB is enabled, BSP
 * sources are selected by distance to the world-space model AABB. They are
 * later evaluated per fragment by ForwardEntityBspLights.
 */
static void R_RuntimeLightForPoint(world_t* world, const vec3_t point, vec3_t ambientLight, vec3_t directedLight, vec3_t lightDir, bool traceLights, const vec3_t entityBounds[2], int* selectedBspLights, int* numSelectedBspLights) {
	vec3_t direction;
	vec3_t delta;
	vec3_t sunDirected;
	float sunDirectedLength;
	int best[MAX_ENTITY_LIGHTS];
	float bestDistSq[MAX_ENTITY_LIGHTS];
	int numBest = 0;
	int numBestMax;
	int i, l;

	if(numSelectedBspLights) *numSelectedBspLights = 0;

	VectorClear(ambientLight);
	VectorClear(directedLight);
	VectorClear(direction);

	/* Sun visibility is sampled from the precomputed 0..255 grid; no per-entity sun trace. */
	if(r_entitySun->integer != 0) {
		float sunVisibility = R_SampleEntitySunGrid(world, point);
		float sunScale = r_entityLightScale->value * r_entitySunScale->value * sunVisibility;
		float sunAmbientScale = r_entityLightAmbScale->value * r_entitySunAmbScale->value * sunVisibility;

		VectorScale(tr.sunLight, sunScale, sunDirected);
		sunDirectedLength = VectorLength(sunDirected);
		if(sunDirectedLength > 0.0f) {
			VectorAdd(directedLight, sunDirected, directedLight);
			VectorMA(direction, sunDirectedLength, tr.sunDirection, direction);
		}
		if(sunAmbientScale != 0.0f) {
			VectorMA(ambientLight, sunAmbientScale, tr.sunLight, ambientLight);
		}
	}

	/*
	 * BSP point lights: select up to r_entityLightNum nearest lights within
	 * the linear influence radius (brightness * r_entityLightDistance).
	 * Entity rendering stores indices and draws each source independently;
	 * query helpers still receive an aggregate.
	 */
	numBestMax = Com_Clamp(0, MAX_ENTITY_LIGHTS, r_entityLightNum->integer);
	if(r_entityBspLights->integer != 0 && world && world->numLightEnts && world->lightEnts && numBestMax > 0) {
		for(l = 0; l < world->numLightEnts; l++) {
			lightEnt_t* le = &world->lightEnts[l];
			float radius = R_BSPLightRadius(le);
			float distSq;
			vec3_t closestPoint;
			int j;

			if(radius <= 0.0f) continue;

			if(selectedBspLights && entityBounds && r_entityLightByAABB && r_entityLightByAABB->integer) {
				/* Include a source when its influence sphere intersects the model AABB. */
				distSq = R_DistanceSquaredToBounds(le->origin, entityBounds, closestPoint);
			} else {
				VectorCopy(point, closestPoint);
				VectorSubtract(le->origin, point, delta);
				distSq = VectorLengthSquared(delta);
			}
			if(distSq >= radius * radius) continue;

			if(numBest == 0) {
				numBest = 1;
				best[0] = l;
				bestDistSq[0] = distSq;
				continue;
			}
			if(numBest >= numBestMax && distSq >= bestDistSq[numBest - 1]) continue;
			j = numBest < numBestMax ? numBest++ : numBest - 1;
			while(j > 0 && bestDistSq[j - 1] > distSq) {
				bestDistSq[j] = bestDistSq[j - 1];
				best[j] = best[j - 1];
				j--;
			}
			bestDistSq[j] = distSq;
			best[j] = l;
		}

		/*
		 * Cull occluded sources first. The entity path stores the surviving
		 * BSP lights and evaluates them independently in ForwardEntityBspLights;
		 * the public point-light helpers below retain their legacy linear model.
		 */
		{
			int visible[MAX_ENTITY_LIGHTS];
			int numVisible = 0;
			int numSelected = 0;
			float sourceScale = 1.0f;

			Com_Memset(visible, 0, sizeof(visible));
			for(i = 0; i < numBest; i++) {
				lightEnt_t* le = &world->lightEnts[best[i]];
				float radius = R_BSPLightRadius(le);
				vec3_t closestPoint;

				if(radius <= 0.0f) continue;
				if(selectedBspLights && entityBounds && r_entityLightByAABB && r_entityLightByAABB->integer) {
					R_DistanceSquaredToBounds(le->origin, entityBounds, closestPoint);
				} else {
					VectorCopy(point, closestPoint);
				}
				if(traceLights) {
					if(selectedBspLights && entityBounds && r_entityLightByAABB && r_entityLightByAABB->integer) {
						if(!R_EntityAABBLightVisible(le->origin, entityBounds, closestPoint, radius)) continue;
					} else if(R_LightTraceBlocked(closestPoint, le->origin)) {
						continue;
					}
				}
				visible[i] = 1;
				numVisible++;
			}

			if(selectedBspLights) {
				/* Entity-only path: no 1/N scaling; each light keeps its own photons. */
				for(i = 0; i < numBest && numSelected < MAX_ENTITY_LIGHTS; i++) {
					if(visible[i]) selectedBspLights[numSelected++] = best[i];
				}
				if(numSelectedBspLights) *numSelectedBspLights = numSelected;

				for(i = 0; i < numBest; i++) {
					lightEnt_t* le;
					float distSq, radius, photons, ambientScale, ambientAttenuation;
					vec3_t ambientContribution;

					if(!visible[i]) continue;
					le = &world->lightEnts[best[i]];
					distSq = bestDistSq[i];
					radius = R_BSPLightRadius(le);
					photons = le->brightness;
					ambientScale = r_entityLightAmbScale->value * r_entityBSPLightAmbScale->value;
					if(radius <= 0.0f || ambientScale == 0.0f) continue;

					ambientAttenuation = R_EntityQ3PointLightAttenuation(distSq);
					if(entityBounds && r_entityLightByAABB && r_entityLightByAABB->integer) {
						ambientAttenuation = R_EntityAABBAverageQ3Attenuation(le->origin, entityBounds, radius);
					}
					VectorScale(le->color, photons * ambientAttenuation * ambientScale, ambientContribution);
					VectorAdd(ambientLight, ambientContribution, ambientLight);
				}
			} else {
				/* Non-entity queries keep their original linear falloff and 1/N mix. */
				sourceScale = numVisible > 0 ? 1.0f / (float)numVisible : 0.0f;
				for(i = 0; i < numBest; i++) {
					lightEnt_t* le;
					float distSq, dist, radius, photons, ambientScale, directScale, falloff;

					if(!visible[i]) continue;
					le = &world->lightEnts[best[i]];
					distSq = bestDistSq[i];
					dist = sqrtf(distSq);
					radius = R_BSPLightRadius(le);
					photons = le->brightness;
					ambientScale = r_entityLightAmbScale->value * r_entityBSPLightAmbScale->value;
					directScale = r_entityLightScale->value * r_entityBSPLightScale->value;
					falloff = R_LinearLightFalloff(dist, radius);
					if(radius <= 0.0f || falloff <= 0.0f) continue;

					if(directScale != 0.0f) {
						vec3_t contribution;
						float weight;

						VectorScale(le->color, photons * falloff * directScale * sourceScale, contribution);
						VectorAdd(directedLight, contribution, directedLight);

						weight = VectorLength(contribution);
						if(weight > 0.0f && dist > 0.001f) {
							VectorSubtract(le->origin, point, delta);
							VectorScale(delta, 1.0f / dist, delta);
							VectorMA(direction, weight, delta, direction);
						}
					}

					if(ambientScale != 0.0f) {
						vec3_t ambientContribution;
						VectorScale(le->color, photons * falloff * ambientScale * sourceScale, ambientContribution);
						VectorAdd(ambientLight, ambientContribution, ambientLight);
					}
				}
			}
		}
	}

	/*
	 * Dynamic lights also contribute a separate entity-lightmap tint.
	 * Their native per-pixel shader pass is rendered independently in
	 * ForwardDlightEnt(), including projector cookies and dynamic 3D shadows.
	 * These toggles/scales affect only this cached entity-lighting contribution.
	 */
	for(l = 0; l < tr.refdef.num_dlights && l < MAX_DLIGHTS; l++) {
		dlight_t* dl = &tr.refdef.dlights[l];
		float dist, falloff, ambientScale, lightScale;
		vec3_t contribution;

		if(dl->radius <= 0.0f) continue;
		if(dl->type == DLIGHT_PROJECTOR) {
			if(r_entityProjectors->integer == 0) continue;
			lightScale = r_entityProjectorScale->value;
		} else {
			if(r_entityDlights->integer == 0) continue;
			lightScale = r_entityDlightScale->value;
		}
		if(lightScale <= 0.0f) continue;

		if(dl->type == DLIGHT_PROJECTOR) {
			vec3_t toPoint, forward;
			float forwardDistance, radialSq, coneRadius;

			VectorSubtract(point, dl->origin, toPoint);
			VectorCopy(dl->forward, forward);
			VectorNormalize(forward);
			forwardDistance = DotProduct(toPoint, forward);
			if(forwardDistance <= 0.0f) continue;
			radialSq = VectorLengthSquared(toPoint) - forwardDistance * forwardDistance;
			coneRadius = Com_Clamp(0.0f, dl->radius, forwardDistance) * dl->coneTangent;
			if(radialSq > coneRadius * coneRadius) continue;
		}

		VectorSubtract(dl->origin, point, delta);
		dist = VectorLength(delta);
		if(dist >= dl->radius) continue;
		falloff = 1.0f - dist / dl->radius;
		if(falloff <= 0.0f) continue;

		if(dl->shadows && traceLights && R_LightTraceBlocked(point, dl->origin)) continue;

		ambientScale = r_entityLightAmbScale->value * lightScale * (dl->type == DLIGHT_PROJECTOR ? r_entityProjectorAmbScale->value : r_entityDlightAmbScale->value);
		if(ambientScale != 0.0f) {
			VectorScale(dl->color, dl->intensity * 255.0f * falloff * ambientScale, contribution);
			VectorAdd(ambientLight, contribution, ambientLight);
		}

		/* Legacy query mode: keep directed output for non-entity callers. */
		if(!selectedBspLights) {
			float directScale = r_entityLightScale->value * lightScale;
			if(directScale != 0.0f) {
				float weight;
				VectorScale(dl->color, dl->intensity * 255.0f * falloff * directScale, contribution);
				VectorAdd(directedLight, contribution, directedLight);
				weight = VectorLength(contribution);
				if(weight > 0.0f && dist > 0.001f) {
					VectorScale(delta, 1.0f / dist, delta);
					VectorMA(direction, weight, delta, direction);
				}
			}
		}
	}

	if(!VectorNormalize2(direction, lightDir)) {
		VectorCopy(tr.sunDirection, lightDir);
	}
}

/*
=================
R_ResetEntityLighting

Сброс кэша рантайм-освещения: при R_Init и загрузке новой карты, чтобы слоты
не наследовали свет предыдущей сцены.
=================
*/
void R_ResetEntityLighting(void) {
	int i;

	for(i = 0; i < MAX_REFENTITIES; i++) {
		tr.entityLightStates[i].frame = -1;
		tr.entityLightStates[i].numBspLights = 0;
	}
	tr.entityLightBudget = 0;
	tr.entityLightCursor = 0;
}

/*
=================
R_EntityLightingCvarsChanged

Entity lighting values are cached per entity. Invalidate the cache when any
runtime-light cvar changes so tint toggles and scales take effect immediately
instead of waiting for the round-robin refresh budget.
=================
*/
static bool R_EntityLightingCvarsChanged(void) {
	cvar_t* lightCvars[] = {r_entityLightTrace, r_entityLightNum, r_entityLightDistance, r_entityLightScale, r_entityLightAmbScale, r_entityDlightScale, r_entityDlightAmbScale, r_entityProjectorScale, r_entityProjectorAmbScale, r_entitySunScale, r_entitySunAmbScale, r_entityBSPLightScale, r_entityBSPLightAmbScale, r_entityBspLights, r_entitySun, r_entityDlights, r_entityProjectors, r_entityLightByAABB};
	int i;
	bool changed = false;

	for(i = 0; i < ARRAY_LEN(lightCvars); i++) {
		if(lightCvars[i] && lightCvars[i]->modified) {
			lightCvars[i]->modified = false;
			changed = true;
		}
	}

	return changed;
}

/*
=================
R_UpdateEntityLighting

Round-robin бюджет: один раз за RE_RenderScene пересчитываем максимум
r_entityFrameCount энтити; курсор сдвигается по списку энтити сцены, так что
каждая энтитя получает свежий свет поочерёдно. Энтити, чей слот ещё никогда
не считался (frame < 0), считаются вне бюджета — первый кадр не бывает чёрным.
=================
*/
void R_UpdateEntityLighting(void) {
	trRefdef_t* refdef = &tr.refdef;
	int numEntities, start, k, i;

	if(R_EntityLightingCvarsChanged()) {
		for(i = 0; i < MAX_REFENTITIES; i++) {
			tr.entityLightStates[i].frame = -1;
		}
	}

	tr.entityLightBudget = Com_Clamp(0, MAX_REFENTITIES, r_entityFrameCount->integer);

	if(refdef->rdflags & RDF_NOWORLDMODEL) return;  // превью моделей без мира

	numEntities = refdef->num_entities;
	if(numEntities <= 0) return;

	start = tr.entityLightCursor % numEntities;
	for(k = 0; k < numEntities; k++) {
		int slot = (start + k) % numEntities;
		trRefEntity_t* ent = &refdef->entities[slot];
		entityLightState_t* state = &tr.entityLightStates[slot];

		if(ent->e.reType != RT_MODEL) continue;      // спрайты/лучи свет не запрашивают
		if(state->frame == tr.frameCount) continue;  // уже посчитана в этом кадре

		if(state->frame < 0) {
			// первый расчёт слота — вне бюджета, чтобы первый кадр не был чёрным
		} else {
			// round-robin: при исчерпании бюджета останавливаем расчёт до следующего кадра
			if(tr.entityLightBudget <= 0) break;
			tr.entityLightBudget--;
		}

		R_ComputeRuntimeEntityLight(ent, state);
	}
	tr.entityLightCursor = (start + k) % numEntities;
}

/*
=================
R_ComputeRuntimeEntityLight

Заполняет кэш-слот энтити значениями единого рантайм-расчёта.
=================
*/
static void R_ComputeRuntimeEntityLight(trRefEntity_t* ent, entityLightState_t* state) {
	vec3_t lightOrigin;
	vec3_t entityBounds[2];
	const vec3_t* boundsPtr = NULL;

	if(ent->e.renderfx & RF_LIGHTING_ORIGIN) {
		VectorCopy(ent->e.lightingOrigin, lightOrigin);
	} else {
		VectorCopy(ent->e.origin, lightOrigin);
	}

	if(r_entityLightByAABB && r_entityLightByAABB->integer && R_EntityWorldBounds(ent, entityBounds)) {
		boundsPtr = entityBounds;
	}

	R_RuntimeLightForPoint(tr.world, lightOrigin, state->ambientLight, state->directedLight, state->lightDir, (r_entityLightTrace->integer != 0), boundsPtr, state->bspLightIndices, &state->numBspLights);

	state->frame = tr.frameCount;
}

/*
=================
R_FinishEntityLighting

Общая финализация: clamp 0-255, преобразование направления в модельное
пространство.
=================
*/
static void R_FinishEntityLighting(trRefEntity_t* ent) {
	vec3_t lightDir;
	float d;

	// clamp lights
	{
		float r, g, b, max;

		r = ent->ambientLight[0];
		g = ent->ambientLight[1];
		b = ent->ambientLight[2];

		max = MAX(MAX(r, g), b);

		if(max > 255.0f) {
			max = 255.0f / max;
			ent->ambientLight[0] *= max;
			ent->ambientLight[1] *= max;
			ent->ambientLight[2] *= max;
		}

		r = ent->directedLight[0];
		g = ent->directedLight[1];
		b = ent->directedLight[2];

		max = MAX(MAX(r, g), b);

		if(max > 255.0f) {
			max = 255.0f / max;
			ent->directedLight[0] *= max;
			ent->directedLight[1] *= max;
			ent->directedLight[2] *= max;
		}
	}

	d = VectorLength(ent->directedLight);
	VectorScale(ent->lightDir, d, lightDir);

	// transform the direction to local space
	VectorNormalize(lightDir);
	ent->modelLightDir[0] = DotProduct(lightDir, ent->e.axis[0]);
	ent->modelLightDir[1] = DotProduct(lightDir, ent->e.axis[1]);
	ent->modelLightDir[2] = DotProduct(lightDir, ent->e.axis[2]);

	VectorCopy(lightDir, ent->lightDir);
}

/*
=================
R_ApplyEntityLighting

Копирует кэш-слот в энтитю. BSP point lights остаются отдельными
источниками и рендерятся per-pixel аддитивными проходами.
=================
*/
static void R_ApplyEntityLighting(trRefEntity_t* ent, const entityLightState_t* state) {
	VectorCopy(state->ambientLight, ent->ambientLight);
	VectorCopy(state->directedLight, ent->directedLight);
	VectorCopy(state->lightDir, ent->lightDir);
	ent->numBspLights = state->numBspLights;
	if(ent->numBspLights > 0) {
		Com_Memcpy(ent->bspLightIndices, state->bspLightIndices, ent->numBspLights * sizeof(ent->bspLightIndices[0]));
	}

	R_FinishEntityLighting(ent);
}

/*
=================
R_SetupEntityLighting

Calculates all the lighting values that will be used
by the Calc_* functions
=================
*/
void R_SetupEntityLighting(const trRefdef_t* refdef, trRefEntity_t* ent) {
	// lighting calculations
	if(ent->lightingCalculated) {
		return;
	}
	ent->lightingCalculated = true;

	if(!(refdef->rdflags & RDF_NOWORLDMODEL)) {
		int slot = ent - refdef->entities;

		if(slot >= 0 && slot < refdef->num_entities) {
			entityLightState_t* state = &tr.entityLightStates[slot];

			if(state->frame != tr.frameCount && tr.entityLightBudget > 0) {
				// страховая ветка для энтити, не покрытых pre-pass'ом
				// (суб-виды кубмап/зеркал): бюджет общий с round-robin
				R_ComputeRuntimeEntityLight(ent, state);
				tr.entityLightBudget--;
			}

			R_ApplyEntityLighting(ent, state);
			return;
		}
	}

	// Keep the legacy preview/menu fallback for standalone model scenes.
	ent->ambientLight[0] = ent->ambientLight[1] = ent->ambientLight[2] = tr.identityLight * 150;
	ent->directedLight[0] = ent->directedLight[1] = ent->directedLight[2] = tr.identityLight * 150;
	VectorCopy(tr.sunDirection, ent->lightDir);
	ent->numBspLights = 0;

	R_FinishEntityLighting(ent);
}

/*
=================
R_LightForPoint
=================
*/
int R_LightForPoint(vec3_t point, vec3_t ambientLight, vec3_t directedLight, vec3_t lightDir) {
	if(!tr.world) return false;
	if(!tr.world->numLightEnts && VectorLengthSquared(tr.sunLight) <= 0.0f) return false;

	R_RuntimeLightForPoint(tr.world, point, ambientLight, directedLight, lightDir, (r_entityLightTrace->integer != 0), NULL, NULL, NULL);

	return true;
}

int R_LightDirForPoint(vec3_t point, vec3_t lightDir, vec3_t normal, world_t* world) {
	vec3_t ambientLight, directedLight;

	if(!world) return false;

	// вершинные направления мира считаются на загрузке: трассировка до
	// light-энтити здесь слишком дорога, направление берётся без трассировки
	R_RuntimeLightForPoint(world, point, ambientLight, directedLight, lightDir, false, NULL, NULL, NULL);

	// направление, смотрящее сквозь поверхность, заменяется её нормалью
	if(DotProduct(lightDir, normal) <= 0.2f) VectorCopy(normal, lightDir);

	return true;
}

bool R_CubemapForShader(bool applyCubemap) {
	if(r_cubeReflections->integer && applyCubemap) return true;
	return false;
}
