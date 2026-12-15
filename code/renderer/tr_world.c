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
#include "tr_local.h"

#define WORLD_SURFACE_CACHE_COUNT 96

static worldSurfaceCache_t s_worldSurfaceCaches[WORLD_SURFACE_CACHE_COUNT];
static worldSurfaceCache_t s_sunShadowWorldCache;
static uint64_t s_worldSurfaceCacheClock;
static worldSurfaceCache_t* s_buildingWorldSurfaceCache;
static bool s_worldSurfaceCacheBuildFailed;
static bool s_buildingSunShadowWorldCache;
static bool s_buildingCameraIndependentWorldCache;

static void R_FreeWorldRuns(worldSurfaceCache_t* cache);

static uint64_t R_HashWorldCacheBytes(uint64_t hash, const void* data, size_t size) {
	const byte* bytes = (const byte*)data;
	size_t i;
	for(i = 0; i < size; i++) {
		hash ^= bytes[i];
		hash *= 1099511628211ULL;
	}
	return hash;
}

#define WORLD_CACHE_HASH(hash, value) ((hash) = R_HashWorldCacheBytes((hash), &(value), sizeof(value)))

static uint64_t R_CalculateWorldSurfaceCacheKey(void) {
	const viewParms_t* view = &tr.viewParms;
	uint64_t hash = 1469598103934665603ULL;
	int i;
	int dynamicCull = r_dynamicLightCull ? r_dynamicLightCull->integer : 0;
	int numDlights = MIN(tr.refdef.num_dlights, MAX_DLIGHTS);

	WORLD_CACHE_HASH(hash, tr.world);
	WORLD_CACHE_HASH(hash, tr.world->surfaces);
	WORLD_CACHE_HASH(hash, tr.world->numWorldSurfaces);
	WORLD_CACHE_HASH(hash, tr.refdef.rdflags);
	WORLD_CACHE_HASH(hash, view->flags);
	/* The main-world draw list is empty while its camera is inside func_sky. */
	{
		bool cameraInsideSkyArea = !(view->flags & (VPF_SKYBOX3D | VPF_DEPTHSHADOW | VPF_SHADOWMAPS)) && R_PointInSkyArea(tr.world, view->or.origin);
		WORLD_CACHE_HASH(hash, cameraInsideSkyArea);
	}
	WORLD_CACHE_HASH(hash, view->isPortal);
	WORLD_CACHE_HASH(hash, view->portalRecursion);
	WORLD_CACHE_HASH(hash, view->targetFbo);
	/* Cubemap faces share one camera-independent world list. Dynamic-light
	 * shadow faces are different light volumes, so their selected light index
	 * remains part of the key. */
	if(view->flags & VPF_DLIGHTSHADOW) WORLD_CACHE_HASH(hash, view->targetFboCubemapIndex);
	for(i = 0; i < OCC_GROUP_MASK_WORDS; i++) WORLD_CACHE_HASH(hash, view->occlusionHidden.words[i]);
	WORLD_CACHE_HASH(hash, tr.refdef.areamask);

	/* Dynamic-light visibility is part of the command list, not just shading.
	 * With geometric light culling disabled only the flags affect the mask;
	 * positions and cones matter only when the CPU performs volume culling. */
	WORLD_CACHE_HASH(hash, dynamicCull);
	if(view->flags & VPF_DLIGHTSHADOW) {
		int lightIndex = view->targetFboCubemapIndex;
		if(lightIndex >= 0 && lightIndex < numDlights) {
			const dlight_t* light = &tr.refdef.dlights[lightIndex];
			WORLD_CACHE_HASH(hash, light->origin);
			WORLD_CACHE_HASH(hash, light->radius);
			WORLD_CACHE_HASH(hash, light->type);
			if(light->type == DLIGHT_PROJECTOR) {
				WORLD_CACHE_HASH(hash, light->coneTangent);
				WORLD_CACHE_HASH(hash, light->forward);
			}
		}
	} else if(!(view->flags & VPF_DEPTHSHADOW)) {
		WORLD_CACHE_HASH(hash, numDlights);
		for(i = 0; i < numDlights; i++) {
			const dlight_t* light = &tr.refdef.dlights[i];
			WORLD_CACHE_HASH(hash, light->flags);
			if(dynamicCull) {
				WORLD_CACHE_HASH(hash, light->origin);
				WORLD_CACHE_HASH(hash, light->radius);
				WORLD_CACHE_HASH(hash, light->type);
				if(light->type == DLIGHT_PROJECTOR) {
					WORLD_CACHE_HASH(hash, light->coneTangent);
					WORLD_CACHE_HASH(hash, light->forward);
				}
			}
		}
	}

	return hash ? hash : 1;
}

static uint64_t R_CalculateSunShadowWorldCacheKey(void) {
	uint64_t hash = 1469598103934665603ULL;
	WORLD_CACHE_HASH(hash, tr.world);
	WORLD_CACHE_HASH(hash, tr.world->surfaces);
	WORLD_CACHE_HASH(hash, tr.world->numWorldSurfaces);
	WORLD_CACHE_HASH(hash, tr.refdef.rdflags);
	return hash ? hash : 1;
}

static worldSurfaceCache_t* R_CheckInvalidateWorldSurfaceCache(void) {
	uint64_t key = R_CalculateWorldSurfaceCacheKey();
	worldSurfaceCache_t* candidate = NULL;
	int i;

	for(i = 0; i < WORLD_SURFACE_CACHE_COUNT; i++) {
		worldSurfaceCache_t* cache = &s_worldSurfaceCaches[i];
		if(cache->valid && cache->key == key) {
			cache->lastUsed = ++s_worldSurfaceCacheClock;
			return cache;
		}
		if(cache->references > 0) continue;
		if(!candidate || (!cache->valid && candidate->valid) || (cache->valid == candidate->valid && cache->lastUsed < candidate->lastUsed)) candidate = cache;
	}

	/* Never overwrite a cache while a queued backend command still references it. */
	if(!candidate) return NULL;
	candidate->valid = false;
	candidate->key = key;
	candidate->numDrawSurfs = 0;
	candidate->numWaterSurfaces = 0;
	candidate->lastUsed = ++s_worldSurfaceCacheClock;
	return candidate;
}

static worldSurfaceCache_t* R_CheckInvalidateSunShadowWorldCache(void) {
	uint64_t key = R_CalculateSunShadowWorldCacheKey();
	if(s_sunShadowWorldCache.valid && s_sunShadowWorldCache.key == key) return &s_sunShadowWorldCache;
	if(s_sunShadowWorldCache.references > 0) return NULL;
	s_sunShadowWorldCache.valid = false;
	s_sunShadowWorldCache.key = key;
	s_sunShadowWorldCache.numDrawSurfs = 0;
	return &s_sunShadowWorldCache;
}

static bool R_ReserveWorldCacheDrawSurf(worldSurfaceCache_t* cache) {
	drawSurf_t* newSurfs;
	int newCapacity;

	if(tr.refdef.numDrawSurfs < cache->capacity) return true;
	if(cache->capacity >= MAX_DRAWSURFS) return false;

	newCapacity = cache->capacity ? cache->capacity * 2 : 1024;
	if(newCapacity > MAX_DRAWSURFS) newCapacity = MAX_DRAWSURFS;
	newSurfs = (drawSurf_t*)ri.Malloc(newCapacity * sizeof(*newSurfs));
	if(!newSurfs) return false;
	if(cache->drawSurfs && tr.refdef.numDrawSurfs > 0) Com_Memcpy(newSurfs, cache->drawSurfs, tr.refdef.numDrawSurfs * sizeof(*newSurfs));
	if(cache->drawSurfs) ri.Free(cache->drawSurfs);
	cache->drawSurfs = newSurfs;
	cache->capacity = newCapacity;
	if(s_buildingWorldSurfaceCache == cache) tr.refdef.drawSurfs = newSurfs;
	return true;
}

static bool R_ReserveWorldCacheWaterSurface(worldSurfaceCache_t* cache) {
	msurface_t** newSurfaces;
	int newCapacity;

	if(cache->numWaterSurfaces < cache->waterCapacity) return true;
	newCapacity = cache->waterCapacity ? cache->waterCapacity * 2 : 32;
	newSurfaces = (msurface_t**)ri.Malloc(newCapacity * sizeof(*newSurfaces));
	if(!newSurfaces) return false;
	if(cache->waterSurfaces && cache->numWaterSurfaces > 0) Com_Memcpy(newSurfaces, cache->waterSurfaces, cache->numWaterSurfaces * sizeof(*newSurfaces));
	if(cache->waterSurfaces) ri.Free(cache->waterSurfaces);
	cache->waterSurfaces = newSurfaces;
	cache->waterCapacity = newCapacity;
	return true;
}

static void R_UpdateCachedWaterSurfaces(const worldSurfaceCache_t* cache) {
	int i;
	tr.waterFound = false;
	for(i = 0; i < cache->numWaterSurfaces; i++) R_NoteWaterSurface(cache->waterSurfaces[i]);
}

void R_ResetWorldSurfaceCaches(void) {
	int i;
	for(i = 0; i < WORLD_SURFACE_CACHE_COUNT; i++) {
		if(s_worldSurfaceCaches[i].drawSurfs) ri.Free(s_worldSurfaceCaches[i].drawSurfs);
		s_worldSurfaceCaches[i].drawSurfs = NULL;
		s_worldSurfaceCaches[i].capacity = 0;
		s_worldSurfaceCaches[i].numDrawSurfs = 0;
		if(s_worldSurfaceCaches[i].waterSurfaces) ri.Free(s_worldSurfaceCaches[i].waterSurfaces);
		s_worldSurfaceCaches[i].waterSurfaces = NULL;
		s_worldSurfaceCaches[i].numWaterSurfaces = 0;
		s_worldSurfaceCaches[i].waterCapacity = 0;
		R_FreeWorldRuns(&s_worldSurfaceCaches[i]);
		s_worldSurfaceCaches[i].references = 0;
		s_worldSurfaceCaches[i].valid = false;
		s_worldSurfaceCaches[i].key = 0;
		s_worldSurfaceCaches[i].lastUsed = 0;
	}
	if(s_sunShadowWorldCache.drawSurfs) ri.Free(s_sunShadowWorldCache.drawSurfs);
	s_sunShadowWorldCache.drawSurfs = NULL;
	s_sunShadowWorldCache.capacity = 0;
	s_sunShadowWorldCache.numDrawSurfs = 0;
	if(s_sunShadowWorldCache.waterSurfaces) ri.Free(s_sunShadowWorldCache.waterSurfaces);
	s_sunShadowWorldCache.waterSurfaces = NULL;
	s_sunShadowWorldCache.numWaterSurfaces = 0;
	s_sunShadowWorldCache.waterCapacity = 0;
	R_FreeWorldRuns(&s_sunShadowWorldCache);
	s_sunShadowWorldCache.references = 0;
	s_sunShadowWorldCache.valid = false;
	s_sunShadowWorldCache.key = 0;
	s_sunShadowWorldCache.lastUsed = 0;
	s_worldSurfaceCacheClock = 0;
	s_buildingWorldSurfaceCache = NULL;
	s_worldSurfaceCacheBuildFailed = false;
	s_buildingSunShadowWorldCache = false;
	s_buildingCameraIndependentWorldCache = false;
}

/*
 * World run replay: split the sorted cache into runs of identical (sort, useCubemap).
 * Only unlit runs (sort bit 0 == 0 => empty dlight mask) with enough surfaces are
 * candidates. Runs are built once when the cache becomes valid.
 */
void R_BuildWorldRuns(worldSurfaceCache_t* cache) {
	int i, n, numRuns = 0;

	cache->numRuns = 0;
	n = cache->numDrawSurfs;
	if(n <= 0 || !cache->drawSurfs) return;

	if(cache->runAtCapacity < n) {
		int* newRunAt = (int*)ri.Malloc(n * sizeof(*newRunAt));
		if(!newRunAt) return;
		if(cache->runAt) ri.Free(cache->runAt);
		cache->runAt = newRunAt;
		cache->runAtCapacity = n;
	}
	if(cache->runCapacity < n / WORLD_RUN_MIN_SURFACES + 1) {
		int newCapacity = n / WORLD_RUN_MIN_SURFACES + 1;
		worldRun_t* newRuns = (worldRun_t*)ri.Malloc(newCapacity * sizeof(*newRuns));
		if(!newRuns) return;
		if(cache->runs) ri.Free(cache->runs);
		cache->runs = newRuns;
		cache->runCapacity = newCapacity;
	}

	Com_Memset(cache->runAt, 0, n * sizeof(*cache->runAt));

	for(i = 0; i < n;) {
		const drawSurf_t* first = &cache->drawSurfs[i];
		int j = i + 1;

		while(j < n && cache->drawSurfs[j].sort == first->sort && cache->drawSurfs[j].useCubemap == first->useCubemap) j++;

		if(!(first->sort & 1) && j - i >= WORLD_RUN_MIN_SURFACES && numRuns < cache->runCapacity) {
			worldRun_t* run = &cache->runs[numRuns];
			Com_Memset(run, 0, sizeof(*run));
			run->first = i;
			run->count = j - i;
			cache->runAt[i] = numRuns + 1;
			numRuns++;
		}
		i = j;
	}
	cache->numRuns = numRuns;
}

void R_WorldRunBeginRecord(worldRun_t* run, const shader_t* shader) {
	run->numSegs = 0;
	run->recordedSurfaces = 0;
	run->overflow = false;
	run->recShader = shader;
}

void R_WorldRunAddSegment(worldRun_t* run, int firstIndex, int numIndexes, int numVertexes, int numSurfaces) {
	worldRunSeg_t* seg;

	if(run->numSegs >= WORLD_RUN_MAX_SEGS) {
		run->overflow = true;
		return;
	}
	seg = &run->segs[run->numSegs++];
	seg->firstIndex = firstIndex;
	seg->numIndexes = numIndexes;
	seg->numVertexes = numVertexes;
	seg->epoch = VaoCache_Epoch();
	run->recordedSurfaces += numSurfaces;
}

bool R_WorldRunReplayable(const worldRun_t* run, const shader_t* shader) {
	int s;
	uint32_t epoch;

	if(run->overflow || run->numSegs <= 0 || run->recordedSurfaces != run->count || run->recShader != shader) return false;

	epoch = VaoCache_Epoch();
	for(s = 0; s < run->numSegs; s++) {
		if(run->segs[s].epoch != epoch) return false;
	}
	return true;
}

static void R_FreeWorldRuns(worldSurfaceCache_t* cache) {
	if(cache->runs) ri.Free(cache->runs);
	if(cache->runAt) ri.Free(cache->runAt);
	cache->runs = NULL;
	cache->runAt = NULL;
	cache->numRuns = 0;
	cache->runCapacity = 0;
	cache->runAtCapacity = 0;
}

void R_ReleaseWorldSurfaceCache(worldSurfaceCache_t* cache) {
	if(cache && cache->references > 0) cache->references--;
}

/*
 * SortNewShader inserts a shader into the sorted shader table and shifts every
 * later sortedIndex. Persistent BSP commands must receive the same adjustment
 * as transient drawSurfs stored in the render-command queue.
 */
void R_FixWorldSurfaceCacheSortKeys(int newShader) {
	worldSurfaceCache_t* caches[WORLD_SURFACE_CACHE_COUNT + 1];
	int cacheCount = 0;
	int c, i;

	for(c = 0; c < WORLD_SURFACE_CACHE_COUNT; c++) caches[cacheCount++] = &s_worldSurfaceCaches[c];
	caches[cacheCount++] = &s_sunShadowWorldCache;

	for(c = 0; c < cacheCount; c++) {
		worldSurfaceCache_t* cache = caches[c];
		if(!cache->valid || !cache->drawSurfs) continue;
		for(i = 0; i < cache->numDrawSurfs; i++) {
			uint64_t sort = cache->drawSurfs[i].sort;
			int sortedIndex = (int)((sort >> QSORT_SHADERNUM_SHIFT) & (MAX_SHADERS - 1));
			if(sortedIndex >= newShader) {
				sortedIndex++;
				cache->drawSurfs[i].sort = (sort & ~((uint64_t)(MAX_SHADERS - 1) << QSORT_SHADERNUM_SHIFT)) |
					((uint64_t)sortedIndex << QSORT_SHADERNUM_SHIFT);
			}
		}
	}
}

/*
================
R_CullSurface

Tries to cull surfaces before they are lighted or
added to the sorting list.
================
*/
static bool R_CullSurface(msurface_t* surf) {
	if(surf->cullinfo.type == CULLINFO_NONE) {
		return false;
	}

	if(surf->cullinfo.type & CULLINFO_PLANE) {
		// Only true for SF_FACE, so treat like its own function
		float d;
		cullType_t ct;

		ct = surf->shader->cullType;

		if(ct == CT_TWO_SIDED) {
			return false;
		}

		if((tr.viewParms.flags & (VPF_SHADOWMAPS | VPF_DEPTHSHADOW))) {
			// Back end draws this surface twice: first with the seam-fixing
			// cull rule, then with the old rule. Don't cull it here, otherwise
			// the second pass can never fill the holes. This early return also
			// makes the old non-orthographic cull-flip block below unreachable,
			// so it was removed (it could never execute).
			return false;
		}

		// do proper cull for orthographic projection
		if(tr.viewParms.flags & VPF_ORTHOGRAPHIC) {
			d = DotProduct(tr.viewParms.or.axis[0], surf->cullinfo.plane.normal);
			if(ct == CT_FRONT_SIDED) {
				if(d > 0) return true;
			} else {
				if(d < 0) return true;
			}
			return false;
		}

		d = DotProduct(tr.or.viewOrigin, surf->cullinfo.plane.normal);

		// don't cull exactly on the plane, because there are levels of rounding
		// through the BSP, ICD, and hardware that may cause pixel gaps if an
		// epsilon isn't allowed here
		if(ct == CT_FRONT_SIDED) {
			if(d < surf->cullinfo.plane.dist - 8) {
				return true;
			}
		} else {
			if(d > surf->cullinfo.plane.dist + 8) {
				return true;
			}
		}

		return false;
	}

	return false;
}

static bool R_DlightCullSurface(msurface_t* surf, dlightMask_t* dlightBits) {
	int i;
	dlight_t* dl;

	if(!DlightMask_Any(dlightBits)) {
		if(!(tr.viewParms.flags & (VPF_SHADOWMAPS | VPF_DEPTHSHADOW))) {
			switch(*surf->data) {
				case SF_FACE:
				case SF_GRID:
				case SF_TRIANGLES: DlightMask_Clear(&((srfBspSurface_t*)surf->data)->dlightBits); break;
				default: break;
			}
		}
		tr.pc.c_dlightSurfacesCulled++;
		return true;
	}

	for(i = 0; i < tr.refdef.num_dlights; i++) {
		if(DlightMask_Test(dlightBits, i) && !(tr.refdef.dlights[i].flags & REF_SURFACE_DLIGHT)) {
			DlightMask_ClearBit(dlightBits, i);
		}
	}

	if(r_dynamicLightCull->integer && tr.currentEntityNum == REFENTITYNUM_WORLD) {
		if(surf->cullinfo.type & (CULLINFO_SPHERE | CULLINFO_BOX)) {
			// sqrt нужен один раз на поверхность (не на источник!)
			float surfRadius = sqrtf(surf->cullinfo.radiusSquared);

			for(i = 0; i < tr.refdef.num_dlights; i++) {
				vec3_t toLight;
				float cullDist, distSq;

				if(!DlightMask_Test(dlightBits, i)) continue;
				dl = &tr.refdef.dlights[i];

				cullDist = dl->radius * 1.5f + surfRadius;
				cullDist *= cullDist;

				VectorSubtract(dl->origin, surf->cullinfo.center, toLight);
				distSq = VectorLengthSquared(toLight);

				if(distSq > cullDist) {
					DlightMask_ClearBit(dlightBits, i);
				}
			}
		}
	}

	switch(*surf->data) {
		case SF_FACE:
		case SF_GRID:
		case SF_TRIANGLES:
			if(!(tr.viewParms.flags & (VPF_SHADOWMAPS | VPF_DEPTHSHADOW))) {
				DlightMask_Copy(&((srfBspSurface_t*)surf->data)->dlightBits, dlightBits);
			}
			break;
		default: DlightMask_Clear(dlightBits); break;
	}

	if(DlightMask_Any(dlightBits)) {
		tr.pc.c_dlightSurfaces++;
		return false;
	}

	tr.pc.c_dlightSurfacesCulled++;
	return true;
}


static bool R_AddWorldSurfaceDrawPart(surfaceType_t* data, shader_t* shader, int fogIndex, bool noDlights, const msurface_t* surf, const dlightMask_t* dlightBits) {
	if(!data || !shader) return false;

	if(tr.refdef.numDrawSurfs >= MAX_DRAWSURFS) {
		if(s_buildingWorldSurfaceCache) s_worldSurfaceCacheBuildFailed = true;
		return false;
	}

	if(s_buildingWorldSurfaceCache && !R_ReserveWorldCacheDrawSurf(s_buildingWorldSurfaceCache)) {
		s_worldSurfaceCacheBuildFailed = true;
		return false;
	}

	R_AddDrawSurf(data, shader, fogIndex, !noDlights, surf->useCubemap, surf->cubemapOrigin, surf->cubemapBound);
	{
		drawSurf_t* drawSurf = &tr.refdef.drawSurfs[(tr.refdef.numDrawSurfs - 1) & DRAWSURF_MASK];
		drawSurf->hasDlightBits = true;
		DlightMask_Copy(&drawSurf->dlightBits, dlightBits);
	}
	return true;
}

static void R_AddWorldSurface(msurface_t* surf, const dlightMask_t* sourceDlightBits) {
	dlightMask_t dlightBits;
	int fogIndex;

	/*
	 * Когда камера находится внутри func_sky, основной BSP мира не виден:
	 * его место занимает отдельный sky-проход. Теневые карты не зависят от
	 * положения основной камеры и продолжают собирать геометрию мира.
	 * Brush-model entities обрабатываются отдельно и этим правилом не скрываются.
	 */
	if(tr.currentEntityNum == REFENTITYNUM_WORLD && !(tr.viewParms.flags & (VPF_SKYBOX3D | VPF_DEPTHSHADOW | VPF_SHADOWMAPS)) && R_PointInSkyArea(tr.world, tr.viewParms.or.origin)) return;

	/*
	 * Два взаимоисключающих набора геометрии:
	 * - основной мир никогда не рисует поверхности, помеченные func_sky;
	 * - проход 3D-неба рисует только func_sky-поверхности и sky-shaders
	 *   (последние нужны для обычного sky-портала внутри мини-мира).
	 */
	if(tr.viewParms.flags & VPF_SKYBOX3D) {
		if(!surf->isSky && !surf->shader->isSky) return;
	} else if(surf->isSky) {
		return;
	}

	/*
	 * func_occlusion: поверхность скрыта, только если скрыты ВСЕ группы, которых она коснулась
	 * (видна хотя бы одна группа — рисуем). Маска скрытых групп есть только у основного вида игрока
	 * (R_SetupViewRules), поэтому зеркала, отражения, кубмапы и тени этот фильтр не затрагивает.
	 * Поверхности без групп (пустая occlusionMask) и небо рисуются всегда.
	 */
	if(OccGroupMask_IsFullyHidden(&surf->occlusionMask, &tr.viewParms.occlusionHidden)) return;

	// Геометрия неба не участвует в тенях от солнца и dlight.
	if((surf->isSky || surf->shader->isSky) && (tr.viewParms.flags & VPF_DEPTHSHADOW)) return;

	// 3D skybox, проход 2: небо уже нарисовано проходом 1 и просвечивает
	// сквозь просветы SURF_SKY — сами небесные поверхности не рисуем
	if((tr.viewParms.flags & VPF_SKYDRAWN) && surf->shader->isSky) return;

	// the planar reflection of the water must not contain the water itself
	if((tr.viewParms.flags & VPF_WATERREFLECTION) && (surf->shader->surfaceFlags & SURF_CUBEMAP_WATER)) return;

	if(sourceDlightBits)
		DlightMask_Copy(&dlightBits, sourceDlightBits);
	else
		DlightMask_Clear(&dlightBits);

	if(!s_buildingCameraIndependentWorldCache && !(tr.viewParms.targetFbo == tr.dlightShadowFbo && (tr.viewParms.flags & VPF_DEPTHSHADOW))) {
		if(R_CullSurface(surf)) return;
	}

	bool noDlights = R_DlightCullSurface(surf, &dlightBits);
	fogIndex = surf->hasFog ? surf->fogIndex : 0;

	if(surf->isWaterPlane && !s_buildingSunShadowWorldCache) {
		if(s_buildingCameraIndependentWorldCache) {
			if(!R_ReserveWorldCacheWaterSurface(s_buildingWorldSurfaceCache)) s_worldSurfaceCacheBuildFailed = true;
			else s_buildingWorldSurfaceCache->waterSurfaces[s_buildingWorldSurfaceCache->numWaterSurfaces++] = surf;
		} else {
			R_NoteWaterSurface(surf);
		}
	}

	/*
	 * Displacement surfaces may have been split into opaque base-only,
	 * opaque overlay-only, and original blended triangle groups at map load.
	 * Runtime alpha overrides and shader remaps must use the untouched source
	 * material/geometry instead of the baked classification.
	 */
	{
		bool forceEntityAlpha = tr.currentEntity && (tr.currentEntity->e.renderfx & RF_FORCE_ENT_ALPHA);
		bool useDisplacementParts = surf->displacementParts && surf->numDisplacementParts > 0 && !surf->shader->remappedShader && !forceEntityAlpha;

		if(useDisplacementParts) {
			int part;
			for(part = 0; part < surf->numDisplacementParts; part++) {
				const displacementDrawPart_t* drawPart = &surf->displacementParts[part];
				if(!R_AddWorldSurfaceDrawPart(drawPart->data, drawPart->shader, fogIndex, noDlights, surf, &dlightBits)) return;
			}
		} else {
			R_AddWorldSurfaceDrawPart(surf->data, surf->shader, fogIndex, noDlights, surf, &dlightBits);
		}
	}
}

/*
=============================================================

    BRUSH MODELS

=============================================================
*/

/*
=================
R_AddBrushModelSurfaces
=================
*/
void R_AddBrushModelSurfaces(trRefEntity_t* ent) {
	bmodel_t* bmodel;
	int clip;
	model_t* pModel;
	int i;

	pModel = R_GetModelByHandle(ent->e.hModel);

	bmodel = pModel->bmodel;

	clip = R_CullLocalBox(bmodel->bounds);
	if(clip == CULL_OUT) {
		return;
	}

	R_SetupEntityLighting(&tr.refdef, ent);
	R_DlightBmodel(bmodel);

	for(i = 0; i < bmodel->numSurfaces; i++) {
		int surf = bmodel->firstSurface + i;

		if(tr.world->surfacesViewCount[surf] != tr.viewCount) {
			tr.world->surfacesViewCount[surf] = tr.viewCount;
			R_AddWorldSurface(tr.world->surfaces + surf, &tr.currentEntity->needDlights);
		}
	}
}

/*
=============================================================

    WORLD MODEL

=============================================================
*/

static bool R_CullDlightShadowNode(const mnode_t* node) {
	int index;
	dlight_t* dl;

	if(!(tr.viewParms.flags & VPF_DLIGHTSHADOW) || !r_dynamicLightCull->integer) return false;

	index = tr.viewParms.targetFboCubemapIndex;

	if(index < 0 || index >= tr.refdef.num_dlights) return true;

	dl = &tr.refdef.dlights[index];

	if(node->surfMaxs[0] <= dl->origin[0] - dl->radius || node->surfMins[0] >= dl->origin[0] + dl->radius || node->surfMaxs[1] <= dl->origin[1] - dl->radius || node->surfMins[1] >= dl->origin[1] + dl->radius || node->surfMaxs[2] <= dl->origin[2] - dl->radius || node->surfMins[2] >= dl->origin[2] + dl->radius) {
		return true;
	}

	return false;
}

static bool R_LeafVisible(const mnode_t* leaf);

static void R_RecursiveWorldNode(mnode_t* node, uint32_t planeBits, const dlightMask_t* sourceDlightBits) {
	int i, r;
	dlight_t* dl;
	dlightMask_t dlightBits;
	DlightMask_Copy(&dlightBits, sourceDlightBits);

	do {
		/*
		 * Dlight shadow uses light volume + frustum.
		 * Do not use PVS here.
		 */
		if(tr.viewParms.flags & VPF_DLIGHTSHADOW) {
			if(R_CullDlightShadowNode(node)) return;
		}

		/*
		 * Generic world caches are camera-independent supersets. HOQ and the
		 * GPU depth/frustum tests handle per-frame occlusion and clipping.
		 * The BSP is traversed only when the cache is rebuilt.
		 */
		if(!s_buildingCameraIndependentWorldCache && (planeBits & 1)) {
			r = BoxOnPlaneSide(node->mins, node->maxs, &tr.viewParms.frustum[0]);

			if(r == 2) return;

			if(r == 1) planeBits &= ~1;
		}

		if(!s_buildingCameraIndependentWorldCache && (planeBits & 2)) {
			r = BoxOnPlaneSide(node->mins, node->maxs, &tr.viewParms.frustum[1]);

			if(r == 2) return;

			if(r == 1) planeBits &= ~2;
		}

		if(!s_buildingCameraIndependentWorldCache && (planeBits & 4)) {
			r = BoxOnPlaneSide(node->mins, node->maxs, &tr.viewParms.frustum[2]);

			if(r == 2) return;

			if(r == 1) planeBits &= ~4;
		}

		if(!s_buildingCameraIndependentWorldCache && (planeBits & 8)) {
			r = BoxOnPlaneSide(node->mins, node->maxs, &tr.viewParms.frustum[3]);

			if(r == 2) return;

			if(r == 1) planeBits &= ~8;
		}

		if(!s_buildingCameraIndependentWorldCache && (planeBits & 16)) {
			r = BoxOnPlaneSide(node->mins, node->maxs, &tr.viewParms.frustum[4]);

			if(r == 2) return;

			if(r == 1) planeBits &= ~16;
		}

		/*
		 * Normal dynamic light culling.
		 * Not used by dlight shadow views.
		 */
		if(r_dynamicLightCull->integer && DlightMask_Any(&dlightBits)) {
			for(i = 0; i < tr.refdef.num_dlights; i++) {
				if(DlightMask_Test(&dlightBits, i)) {
					vec3_t center, halfSize, toCenter;
					float boundRadius;
					dl = &tr.refdef.dlights[i];

					if(node->surfMins[0] >= (dl->origin[0] + dl->radius) || node->surfMaxs[0] <= (dl->origin[0] - dl->radius) || node->surfMins[1] >= (dl->origin[1] + dl->radius) || node->surfMaxs[1] <= (dl->origin[1] - dl->radius) || node->surfMins[2] >= (dl->origin[2] + dl->radius) || node->surfMaxs[2] <= (dl->origin[2] - dl->radius)) {
						DlightMask_ClearBit(&dlightBits, i);
						continue;
					}

					// The node bounds cover all surfaces below this node. For a
					// projector, conservatively reject the subtree when its bounding
					// sphere cannot intersect the light cone.
					if(dl->type == DLIGHT_PROJECTOR) {
						float forwardDistance, radialSq, coneRadius;
						VectorSet(center, (node->surfMins[0] + node->surfMaxs[0]) * 0.5f, (node->surfMins[1] + node->surfMaxs[1]) * 0.5f, (node->surfMins[2] + node->surfMaxs[2]) * 0.5f);
						VectorSet(halfSize, (node->surfMaxs[0] - node->surfMins[0]) * 0.5f, (node->surfMaxs[1] - node->surfMins[1]) * 0.5f, (node->surfMaxs[2] - node->surfMins[2]) * 0.5f);
						boundRadius = VectorLength(halfSize);
						VectorSubtract(center, dl->origin, toCenter);
						forwardDistance = DotProduct(toCenter, dl->forward);
						if(forwardDistance + boundRadius <= 0.0f || forwardDistance - boundRadius >= dl->radius) {
							DlightMask_ClearBit(&dlightBits, i);
							continue;
						}
						radialSq = VectorLengthSquared(toCenter) - forwardDistance * forwardDistance;
						coneRadius = Com_Clamp(0.0f, dl->radius, forwardDistance) * dl->coneTangent + boundRadius;
						if(radialSq > coneRadius * coneRadius) DlightMask_ClearBit(&dlightBits, i);
					}
				}
			}
		}

		if(node->isLeaf) break;

		R_RecursiveWorldNode(node->children[0], planeBits, &dlightBits);

		node = node->children[1];

	} while(1);

	if(!R_LeafVisible(node)) return;

	{
		int c;
		int surf, *view;

		tr.pc.c_leafs++;

		if(node->mins[0] < tr.viewParms.visBounds[0][0]) tr.viewParms.visBounds[0][0] = node->mins[0];

		if(node->mins[1] < tr.viewParms.visBounds[0][1]) tr.viewParms.visBounds[0][1] = node->mins[1];

		if(node->mins[2] < tr.viewParms.visBounds[0][2]) tr.viewParms.visBounds[0][2] = node->mins[2];

		if(node->maxs[0] > tr.viewParms.visBounds[1][0]) tr.viewParms.visBounds[1][0] = node->maxs[0];

		if(node->maxs[1] > tr.viewParms.visBounds[1][1]) tr.viewParms.visBounds[1][1] = node->maxs[1];

		if(node->maxs[2] > tr.viewParms.visBounds[1][2]) tr.viewParms.visBounds[1][2] = node->maxs[2];

		view = tr.world->marksurfaces + node->firstmarksurface;
		c = node->nummarksurfaces;

		while(c--) {
			surf = *view;

			if(tr.world->surfacesViewCount[surf] != tr.viewCount) {
				tr.world->surfacesViewCount[surf] = tr.viewCount;
				if(!(tr.viewParms.flags & VPF_DLIGHTSHADOW)) DlightMask_Copy(&tr.world->surfacesDlightBits[surf], &dlightBits);
			} else if(!(tr.viewParms.flags & VPF_DLIGHTSHADOW)) {
				DlightMask_Or(&tr.world->surfacesDlightBits[surf], &dlightBits);
			}

			view++;
		}
	}
}

/*
===============
R_LeafVisible
===============
*/
static bool R_LeafVisible(const mnode_t* leaf) {
	int cluster;

	if(tr.viewParms.flags & VPF_DLIGHTSHADOW) return true;

	if(leaf->hasSkySurface) return true;

	cluster = leaf->cluster;
	if(cluster < 0 || cluster >= tr.world->numClusters) return false;

	if(!tr.viewParms.isPortal && !(tr.viewParms.flags & VPF_SKYBOX3D)) {
		if(tr.refdef.areamask[leaf->area >> 3] & (1 << (leaf->area & 7))) return false;
	}

	return true;
}

/*
=============
R_AddWorldSurfaces
=============
*/
static void R_CollectWorldSurfaces(void) {
	uint32_t planeBits;
	dlightMask_t dlightBits;
	int i;

	tr.currentEntityNum = REFENTITYNUM_WORLD;
	tr.shiftedEntityNum = tr.currentEntityNum << QSORT_REFENTITYNUM_SHIFT;

	ClearBounds(tr.viewParms.visBounds[0], tr.viewParms.visBounds[1]);
	if(tr.refdef.num_dlights > MAX_DLIGHTS) tr.refdef.num_dlights = MAX_DLIGHTS;

	planeBits = (tr.viewParms.flags & VPF_FARPLANEFRUSTUM) ? 31 : 15;
	DlightMask_Clear(&dlightBits);
	if(!(tr.viewParms.flags & VPF_DEPTHSHADOW)) {
		for(i = 0; i < tr.refdef.num_dlights; i++) DlightMask_Set(&dlightBits, i);
	}

	R_RecursiveWorldNode(tr.world->nodes, planeBits, &dlightBits);

	DlightMask_Clear(&tr.refdef.dlightMask);
	for(i = 0; i < tr.world->numWorldSurfaces; i++) {
		const bool dlightShadow = (tr.viewParms.flags & VPF_DLIGHTSHADOW) != 0;
		const dlightMask_t* surfaceDlightBits;

		if(tr.world->surfacesViewCount[i] != tr.viewCount) continue;
		/* Shadow views carry no per-surface dynamic-light interaction mask. */
		surfaceDlightBits = dlightShadow ? NULL : &tr.world->surfacesDlightBits[i];
		R_AddWorldSurface(tr.world->surfaces + i, surfaceDlightBits);
		if(!dlightShadow) DlightMask_Or(&tr.refdef.dlightMask, &tr.world->surfacesDlightBits[i]);
	}
	if(tr.viewParms.flags & VPF_DLIGHTSHADOW)
		DlightMask_Clear(&tr.refdef.dlightMask);
	else
		DlightMask_Not(&tr.refdef.dlightMask);
}

static worldSurfaceCache_t* R_AddSunShadowWorldSurfaces(void) {
	worldSurfaceCache_t* cache;
	drawSurf_t* savedDrawSurfs;
	int savedNumDrawSurfs;
	int i;

	tr.currentEntityNum = REFENTITYNUM_WORLD;
	tr.currentEntity = &tr.worldEntity;
	tr.shiftedEntityNum = tr.currentEntityNum << QSORT_REFENTITYNUM_SHIFT;
	cache = R_CheckInvalidateSunShadowWorldCache();

	if(!cache) {
		R_CollectWorldSurfaces();
		return NULL;
	}
	if(cache->valid) {
		cache->references++;
		DlightMask_Clear(&tr.refdef.dlightMask);
		return cache;
	}

	savedDrawSurfs = tr.refdef.drawSurfs;
	savedNumDrawSurfs = tr.refdef.numDrawSurfs;
	cache->numDrawSurfs = 0;
	cache->numWaterSurfaces = 0;
	s_worldSurfaceCacheBuildFailed = false;
	s_buildingWorldSurfaceCache = cache;
	s_buildingSunShadowWorldCache = true;
	tr.refdef.drawSurfs = cache->drawSurfs;
	tr.refdef.numDrawSurfs = 0;
	tr.currentEntityNum = REFENTITYNUM_WORLD;
	tr.shiftedEntityNum = tr.currentEntityNum << QSORT_REFENTITYNUM_SHIFT;
	DlightMask_Clear(&tr.refdef.dlightMask);

	/*
	 * Sun direction and BSP geometry are static. Build one conservative list
	 * containing every eligible world surface and share it across all
	 * four cascades. The GPU clips it against each cascade's actual frustum.
	 * This deliberately avoids camera-dependent BSP traversal and remains valid
	 * when the player or cascade matrices move.
	 */
	{
		const bmodel_t* worldModel = &tr.world->bmodels[0];
		int firstSurface = worldModel->firstSurface;
		int endSurface = firstSurface + worldModel->numSurfaces;
		for(i = firstSurface; i < endSurface && !s_worldSurfaceCacheBuildFailed; i++) {
			R_AddWorldSurface(tr.world->surfaces + i, NULL);
		}
	}

	s_buildingSunShadowWorldCache = false;
	s_buildingWorldSurfaceCache = NULL;
	cache->numDrawSurfs = MIN(tr.refdef.numDrawSurfs, MAX_DRAWSURFS);
	tr.refdef.drawSurfs = savedDrawSurfs;
	tr.refdef.numDrawSurfs = savedNumDrawSurfs;

	if(s_worldSurfaceCacheBuildFailed) {
		cache->valid = false;
		R_CollectWorldSurfaces();
		return NULL;
	}

	R_SortWorldDrawSurfs(cache->drawSurfs, cache->numDrawSurfs);
	R_BuildWorldRuns(cache);
	cache->valid = true;
	cache->references++;
	DlightMask_Clear(&tr.refdef.dlightMask);
	return cache;
}

worldSurfaceCache_t* R_AddWorldSurfaces(void) {
	worldSurfaceCache_t* cache;
	drawSurf_t* savedDrawSurfs;
	int savedNumDrawSurfs;

	if((tr.refdef.rdflags & RDF_NOWORLDMODEL) || !tr.world) return NULL;

	/* One immutable all-map BSP list is shared by every sun cascade. */
	if((tr.viewParms.flags & VPF_DEPTHSHADOW) && !(tr.viewParms.flags & VPF_DLIGHTSHADOW)) return R_AddSunShadowWorldSurfaces();

	cache = R_CheckInvalidateWorldSurfaceCache();
	if(!cache) {
		R_CollectWorldSurfaces();
		return NULL;
	}
	if(cache->valid) {
		cache->references++;
		DlightMask_Copy(&tr.refdef.dlightMask, &cache->dlightMask);
		VectorCopy(cache->visBounds[0], tr.viewParms.visBounds[0]);
		VectorCopy(cache->visBounds[1], tr.viewParms.visBounds[1]);
		tr.currentEntityNum = REFENTITYNUM_WORLD;
		tr.currentEntity = &tr.worldEntity;
		tr.shiftedEntityNum = tr.currentEntityNum << QSORT_REFENTITYNUM_SHIFT;
		R_UpdateCachedWaterSurfaces(cache);
		return cache;
	}

	savedDrawSurfs = tr.refdef.drawSurfs;
	savedNumDrawSurfs = tr.refdef.numDrawSurfs;
	cache->numDrawSurfs = 0;
	cache->numWaterSurfaces = 0;
	s_worldSurfaceCacheBuildFailed = false;
	s_buildingWorldSurfaceCache = cache;
	s_buildingCameraIndependentWorldCache = true;
	tr.refdef.drawSurfs = cache->drawSurfs;
	tr.refdef.numDrawSurfs = 0;

	R_CollectWorldSurfaces();

	s_buildingWorldSurfaceCache = NULL;
	s_buildingCameraIndependentWorldCache = false;
	cache->numDrawSurfs = MIN(tr.refdef.numDrawSurfs, MAX_DRAWSURFS);
	DlightMask_Copy(&cache->dlightMask, &tr.refdef.dlightMask);
	VectorCopy(tr.viewParms.visBounds[0], cache->visBounds[0]);
	VectorCopy(tr.viewParms.visBounds[1], cache->visBounds[1]);

	tr.refdef.drawSurfs = savedDrawSurfs;
	tr.refdef.numDrawSurfs = savedNumDrawSurfs;

	if(s_worldSurfaceCacheBuildFailed) {
		/* Allocation failure: preserve the original uncached path for this view. */
		cache->valid = false;
		R_CollectWorldSurfaces();
		return NULL;
	}

	tr.currentEntityNum = REFENTITYNUM_WORLD;
	tr.currentEntity = &tr.worldEntity;
	tr.shiftedEntityNum = tr.currentEntityNum << QSORT_REFENTITYNUM_SHIFT;
	R_UpdateCachedWaterSurfaces(cache);
	R_SortWorldDrawSurfs(cache->drawSurfs, cache->numDrawSurfs);
	R_BuildWorldRuns(cache);
	cache->valid = true;
	cache->lastUsed = ++s_worldSurfaceCacheClock;
	cache->references++;
	return cache;
}
