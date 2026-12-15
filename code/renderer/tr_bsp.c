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
// tr_map.c

#include <stdbool.h>
#include "tr_local.h"

/*

Loads and prepares a map file for scene rendering.

A single entry point:

void RE_LoadWorldMap( const char *name );

*/

static world_t s_worldData;
static byte* fileBase;

int c_subdivisions;
int c_gridVerts;

// Modified from http://graphicrants.blogspot.jp/2009/04/rgbm-color-encoding.html
void ColorToRGBM(const vec3_t color, unsigned char rgbm[4]) {
	vec3_t sample;
	float maxComponent;

	VectorCopy(color, sample);

	maxComponent = MAX(sample[0], sample[1]);
	maxComponent = MAX(maxComponent, sample[2]);
	maxComponent = CLAMP(maxComponent, 1.0f / 255.0f, 1.0f);

	rgbm[3] = (unsigned char)ceil(maxComponent * 255.0f);
	maxComponent = 255.0f / rgbm[3];

	VectorScale(sample, maxComponent, sample);

	rgbm[0] = (unsigned char)(sample[0] * 255);
	rgbm[1] = (unsigned char)(sample[1] * 255);
	rgbm[2] = (unsigned char)(sample[2] * 255);
}

void ColorToRGB16(const vec3_t color, uint16_t rgb16[3]) {
	rgb16[0] = color[0] * 65535.0f + 0.5f;
	rgb16[1] = color[1] * 65535.0f + 0.5f;
	rgb16[2] = color[2] * 65535.0f + 0.5f;
}

/*
===============
R_LoadLightmaps

===============
*/
#define DEFAULT_LIGHTMAP_SIZE 128

// The external lightmap set is stored as alternating files:
// lm_0000.tga = lightmap 0, lm_0001.tga = deluxe map 0,
// lm_0002.tga = lightmap 1, lm_0003.tga = deluxe map 1, etc.
extern void R_LoadTGA(const char* name, byte** pic, int* width, int* height);

// Probe through the same VFS API used by R_LoadTGA. FS_FileExists can
// disagree with the active search paths on some engine builds, while
// FS_ReadFile(path, NULL) performs the canonical VFS existence check.
static bool R_ExternalLightmapFileExists(const char* path) { return ri.FS_ReadFile(path, NULL) > 0; }

// Allocate only enough lightmap atlas tiles for the map's actual lightmap count.
// This avoids a fixed 4x4 atlas when a map contains only one or two 4K lightmaps.
static void R_CalcFatLightmapLayout(int numLightmaps, int maxPerAxis, int* cols, int* rows) {
	int c = 1, r = 1;

	if(maxPerAxis < 1 || numLightmaps < 1) {
		*cols = *rows = 0;
		return;
	}

	while(c * r < numLightmaps) {
		if(c < maxPerAxis && (c <= r || r >= maxPerAxis)) c = MIN(c * 2, maxPerAxis);
		else if(r < maxPerAxis) r = MIN(r * 2, maxPerAxis);
		else if(c < maxPerAxis) c = MIN(c * 2, maxPerAxis);
		else break;
	}

	*cols = c;
	*rows = r;
}

static bool R_LoadExternalLightmaps(lump_t* surfs) {
	char lightmapPath[MAX_QEXTENDEDPATH];
	byte* pic;
	dsurface_t* surf;
	int i, j, numLightmaps = 0;
	int width = 0, height = 0;
	int numLightmapsPerPage;
	int maxLightmapsPerAxis;	int lightmapCols, lightmapRows;
	int atlasIndex, lightmapOnPage, xoff, yoff;

	// External lightmaps live next to the map in maps/<mapname>/.
	Com_sprintf(lightmapPath, sizeof(lightmapPath), "maps/%s/lm_0000.tga", s_worldData.baseName);
	if(!R_ExternalLightmapFileExists(lightmapPath)) {
		ri.Printf(PRINT_ALL, "External lightmaps not found/readable through VFS: %s\n", lightmapPath);
		return false;
	}

	// Count consecutive lightmap/deluxe pairs. Deluxe maps are mandatory
	// and always occupy the odd-numbered file in each pair.
	for(i = 0;; i++) {
		Com_sprintf(lightmapPath, sizeof(lightmapPath), "maps/%s/lm_%04d.tga", s_worldData.baseName, i * 2);
		if(!R_ExternalLightmapFileExists(lightmapPath)) break;

		Com_sprintf(lightmapPath, sizeof(lightmapPath), "maps/%s/lm_%04d.tga", s_worldData.baseName, i * 2 + 1);
		if(!R_ExternalLightmapFileExists(lightmapPath)) {
			ri.Error(ERR_DROP, "R_LoadLightmaps: missing mandatory deluxe map %s", lightmapPath);
		}
		numLightmaps++;
	}

	// Do not silently accept an odd deluxe file without its even lightmap.
	Com_sprintf(lightmapPath, sizeof(lightmapPath), "maps/%s/lm_%04d.tga", s_worldData.baseName, i * 2 + 1);
	if(R_ExternalLightmapFileExists(lightmapPath)) {
		ri.Error(ERR_DROP, "R_LoadLightmaps: deluxe map %s has no matching lightmap", lightmapPath);
	}

	if(numLightmaps <= 0) return false;

	// Every surface lightmap index must point at an even slot; the following
	// odd slot is its deluxe direction map.
	for(i = 0, surf = (dsurface_t*)(fileBase + surfs->fileofs); i < surfs->filelen / sizeof(dsurface_t); i++, surf++) {
		int lightmapNum = LittleLong(surf->lightmapNum);
		if(lightmapNum < 0) continue;
		if(lightmapNum & 1) {
			ri.Error(ERR_DROP, "R_LoadLightmaps: surface %d has odd lightmap index %d; external deluxe maps require even lightmap indices", i, lightmapNum);
		}
		if((lightmapNum >> 1) >= numLightmaps) {
			ri.Error(ERR_DROP, "R_LoadLightmaps: surface %d references lightmap %d, but only %d external lightmaps were found", i, lightmapNum >> 1, numLightmaps);
		}
	}

	// Read the first image to determine the external lightmap resolution.
	Com_sprintf(lightmapPath, sizeof(lightmapPath), "maps/%s/lm_0000.tga", s_worldData.baseName);
	R_LoadTGA(lightmapPath, &pic, &width, &height);
	if(!pic) ri.Error(ERR_DROP, "R_LoadLightmaps: failed to load external lightmap %s", lightmapPath);
	if(width <= 0 || height <= 0 || width != height) {
		ri.Error(ERR_DROP, "R_LoadLightmaps: external lightmap %s must be square (got %dx%d)", lightmapPath, width, height);
	}
	tr.lightmapSize = width;
	ri.Free(pic);

	if(tr.lightmapSize > glConfig.maxTextureSize) {
		ri.Error(ERR_DROP, "R_LoadLightmaps: external lightmap size %d exceeds GL_MAX_TEXTURE_SIZE %d", tr.lightmapSize, glConfig.maxTextureSize);
	}

	// External lightmaps always have deluxe direction maps.
	tr.worldDeluxeMapping = true;

	// We are about to upload textures.
	R_IssuePendingRenderCommands();

	maxLightmapsPerAxis = glConfig.maxTextureSize / tr.lightmapSize;
	R_CalcFatLightmapLayout(numLightmaps, maxLightmapsPerAxis, &lightmapCols, &lightmapRows);
	if(lightmapCols < 1 || lightmapRows < 1) {
		ri.Error(ERR_DROP, "R_LoadLightmaps: no room for external lightmaps at %d pixels", tr.lightmapSize);
	}
	if(lightmapCols * lightmapRows < numLightmaps) {
		ri.Error(ERR_DROP, "R_LoadLightmaps: %d external lightmaps exceed the maximum atlas capacity", numLightmaps);
	}

	tr.fatLightmapCols = lightmapCols;
	tr.fatLightmapRows = lightmapRows;
	numLightmapsPerPage = lightmapCols * lightmapRows;
	tr.numLightmaps = (numLightmaps + numLightmapsPerPage - 1) / numLightmapsPerPage;
	tr.lightmaps = ri.Hunk_Alloc(tr.numLightmaps * sizeof(image_t*), h_low);
	tr.deluxemaps = ri.Hunk_Alloc(tr.numLightmaps * sizeof(image_t*), h_low);

	for(i = 0; i < tr.numLightmaps; i++) {
		int atlasWidth = tr.fatLightmapCols * tr.lightmapSize;
		int atlasHeight = tr.fatLightmapRows * tr.lightmapSize;
		tr.lightmaps[i] = R_CreateImage(va("_fatlightmap%d", i), NULL, atlasWidth, atlasHeight, IMGTYPE_COLORALPHA, IMGFLAG_NOLIGHTSCALE | IMGFLAG_NO_COMPRESSION | IMGFLAG_CLAMPTOEDGE, GL_RGBA8);
		tr.deluxemaps[i] = R_CreateImage(va("_fatdeluxemap%d", i), NULL, atlasWidth, atlasHeight, IMGTYPE_DELUXE, IMGFLAG_NOLIGHTSCALE | IMGFLAG_NO_COMPRESSION | IMGFLAG_CLAMPTOEDGE, 0);
	}

	for(i = 0; i < numLightmaps; i++) {
		lightmapOnPage = i % numLightmapsPerPage;
		atlasIndex = i / numLightmapsPerPage;
		xoff = (lightmapOnPage % tr.fatLightmapCols) * tr.lightmapSize;
		yoff = (lightmapOnPage / tr.fatLightmapCols) * tr.lightmapSize;

		Com_sprintf(lightmapPath, sizeof(lightmapPath), "maps/%s/lm_%04d.tga", s_worldData.baseName, i * 2);
		R_LoadTGA(lightmapPath, &pic, &width, &height);
		if(!pic) ri.Error(ERR_DROP, "R_LoadLightmaps: failed to load external lightmap %s", lightmapPath);
		if(width != tr.lightmapSize || height != tr.lightmapSize) {
			ri.Error(ERR_DROP, "R_LoadLightmaps: %s is %dx%d, expected %dx%d", lightmapPath, width, height, tr.lightmapSize, tr.lightmapSize);
		}
		for(j = 0; j < tr.lightmapSize * tr.lightmapSize; j++) pic[j * 4 + 3] = 255;
		R_UpdateSubImage(tr.lightmaps[atlasIndex], pic, xoff, yoff, tr.lightmapSize, tr.lightmapSize, GL_RGBA8);
		ri.Free(pic);

		Com_sprintf(lightmapPath, sizeof(lightmapPath), "maps/%s/lm_%04d.tga", s_worldData.baseName, i * 2 + 1);
		R_LoadTGA(lightmapPath, &pic, &width, &height);
		if(!pic) ri.Error(ERR_DROP, "R_LoadLightmaps: failed to load mandatory deluxe map %s", lightmapPath);
		if(width != tr.lightmapSize || height != tr.lightmapSize) {
			ri.Error(ERR_DROP, "R_LoadLightmaps: deluxe map %s is %dx%d, expected %dx%d", lightmapPath, width, height, tr.lightmapSize, tr.lightmapSize);
		}
		for(j = 0; j < tr.lightmapSize * tr.lightmapSize; j++) {
			byte* pixel = pic + j * 4;
			if(pixel[0] == 0 && pixel[1] == 0 && pixel[2] == 0) pixel[0] = pixel[1] = pixel[2] = 127;
			pixel[3] = 255;
		}
		R_UpdateSubImage(tr.deluxemaps[atlasIndex], pic, xoff, yoff, tr.lightmapSize, tr.lightmapSize, GL_RGBA8);
		ri.Free(pic);
	}

	ri.Printf(PRINT_ALL, "...loaded %d external lightmap/deluxe pairs from maps/%s (atlas %dx%d, tile %dpx)\n", numLightmaps, s_worldData.baseName, tr.fatLightmapCols, tr.fatLightmapRows, tr.lightmapSize);
	return true;
}

static void R_LoadLightmaps(lump_t* l, lump_t* surfs) {
	imgFlags_t imgFlags = IMGFLAG_NOLIGHTSCALE | IMGFLAG_NO_COMPRESSION | IMGFLAG_CLAMPTOEDGE;
	byte *buf, *buf_p;
	dsurface_t* surf;
	int len;
	byte* image;
	int i, j, numLightmaps;
	int numLightmapsPerPage = 16;

	// A map-local TGA lightmap set overrides the lightmaps embedded in the BSP.
	// Its deluxe map is mandatory and stored at every odd file index.
	if(R_LoadExternalLightmaps(surfs)) return;

	len = l->filelen;
	if(!len) {
		return;
	}
	buf = fileBase + l->fileofs;

	// we are about to upload textures
	R_IssuePendingRenderCommands();

	tr.lightmapSize = DEFAULT_LIGHTMAP_SIZE;
	numLightmaps = len / (tr.lightmapSize * tr.lightmapSize * 3);

	// check for deluxe mapping
	if(numLightmaps <= 1) {
		tr.worldDeluxeMapping = false;
	} else {
		tr.worldDeluxeMapping = true;
		for(i = 0, surf = (dsurface_t*)(fileBase + surfs->fileofs); i < surfs->filelen / sizeof(dsurface_t); i++, surf++) {
			int lightmapNum = LittleLong(surf->lightmapNum);

			if(lightmapNum >= 0 && (lightmapNum & 1) != 0) {
				tr.worldDeluxeMapping = false;
				break;
			}
		}
	}

	image = ri.Malloc(tr.lightmapSize * tr.lightmapSize * 4 * 2);

	if(tr.worldDeluxeMapping) numLightmaps >>= 1;

	// Use the smallest power-of-two tile grid that can contain this map's lightmaps.
	int maxLightmapsPerAxis = glConfig.maxTextureSize / tr.lightmapSize;
	int lightmapCols, lightmapRows;
	R_CalcFatLightmapLayout(numLightmaps, maxLightmapsPerAxis, &lightmapCols, &lightmapRows);
	if(lightmapCols < 1 || lightmapRows < 1 || lightmapCols * lightmapRows < numLightmaps) {
		ri.Error(ERR_DROP, "R_LoadLightmaps: %d lightmaps exceed the maximum atlas capacity", numLightmaps);
	}

	tr.fatLightmapCols = lightmapCols;
	tr.fatLightmapRows = lightmapRows;
	numLightmapsPerPage = lightmapCols * lightmapRows;

	tr.numLightmaps = (numLightmaps + (numLightmapsPerPage - 1)) / numLightmapsPerPage;

	tr.lightmaps = ri.Hunk_Alloc(tr.numLightmaps * sizeof(image_t*), h_low);

	if(tr.worldDeluxeMapping) tr.deluxemaps = ri.Hunk_Alloc(tr.numLightmaps * sizeof(image_t*), h_low);

	int width = tr.fatLightmapCols * tr.lightmapSize;
	int height = tr.fatLightmapRows * tr.lightmapSize;

	for(i = 0; i < tr.numLightmaps; i++) {
		tr.lightmaps[i] = R_CreateImage(va("_fatlightmap%d", i), NULL, width, height, IMGTYPE_COLORALPHA, imgFlags, GL_RGBA8);

		if(tr.worldDeluxeMapping) tr.deluxemaps[i] = R_CreateImage(va("_fatdeluxemap%d", i), NULL, width, height, IMGTYPE_DELUXE, imgFlags, 0);
	}

	for(i = 0; i < numLightmaps; i++) {
		int xoff = 0, yoff = 0;
		int lightmapnum = i;
		// expand the 24 bit on-disk to 32 bit

		int lightmaponpage = i % numLightmapsPerPage;
		xoff = (lightmaponpage % tr.fatLightmapCols) * tr.lightmapSize;
		yoff = (lightmaponpage / tr.fatLightmapCols) * tr.lightmapSize;

		lightmapnum /= numLightmapsPerPage;

		{
			int imgOffset = tr.worldDeluxeMapping ? i * 2 : i;
			buf_p = buf + imgOffset * tr.lightmapSize * tr.lightmapSize * 3;

			for(j = 0; j < tr.lightmapSize * tr.lightmapSize; j++) {
				image[j * 4 + 0] = buf_p[j * 3 + 0];
				image[j * 4 + 1] = buf_p[j * 3 + 1];
				image[j * 4 + 2] = buf_p[j * 3 + 2];
				image[j * 4 + 3] = 255;
			}

			R_UpdateSubImage(tr.lightmaps[lightmapnum], image, xoff, yoff, tr.lightmapSize, tr.lightmapSize, GL_RGBA8);
		}

		if(tr.worldDeluxeMapping) {
			buf_p = buf + (i * 2 + 1) * tr.lightmapSize * tr.lightmapSize * 3;

			for(j = 0; j < tr.lightmapSize * tr.lightmapSize; j++) {
				image[j * 4 + 0] = buf_p[j * 3 + 0];
				image[j * 4 + 1] = buf_p[j * 3 + 1];
				image[j * 4 + 2] = buf_p[j * 3 + 2];

				// make 0,0,0 into 127,127,127
				if((image[j * 4 + 0] == 0) && (image[j * 4 + 1] == 0) && (image[j * 4 + 2] == 0)) {
					image[j * 4 + 0] = image[j * 4 + 1] = image[j * 4 + 2] = 127;
				}

				image[j * 4 + 3] = 255;
			}

			R_UpdateSubImage(tr.deluxemaps[lightmapnum], image, xoff, yoff, tr.lightmapSize, tr.lightmapSize, GL_RGBA8);
		}
	}

	ri.Free(image);
}

// If FatPackU() or FatPackV() changes, update FixFatLightmapTexCoords()
static float FatPackU(float input, int lightmapnum) {
	if(lightmapnum < 0) return input;

	if(tr.worldDeluxeMapping) lightmapnum >>= 1;

	if(tr.fatLightmapCols > 0) {
		lightmapnum %= (tr.fatLightmapCols * tr.fatLightmapRows);
		return (input + (lightmapnum % tr.fatLightmapCols)) / (float)(tr.fatLightmapCols);
	}

	return input;
}

static float FatPackV(float input, int lightmapnum) {
	if(lightmapnum < 0) return input;

	if(tr.worldDeluxeMapping) lightmapnum >>= 1;

	if(tr.fatLightmapCols > 0) {
		lightmapnum %= (tr.fatLightmapCols * tr.fatLightmapRows);
		return (input + (lightmapnum / tr.fatLightmapCols)) / (float)(tr.fatLightmapRows);
	}

	return input;
}

static int FatLightmap(int lightmapnum) {
	if(lightmapnum < 0) return lightmapnum;

	if(tr.worldDeluxeMapping) lightmapnum >>= 1;

	if(tr.fatLightmapCols > 0) return lightmapnum / (tr.fatLightmapCols * tr.fatLightmapRows);

	return lightmapnum;
}

/*
=================
RE_SetWorldVisData

This is called by the clipmodel subsystem so we can share the 1.8 megs of
space in big maps...
=================
*/
void RE_SetWorldVisData(const byte* vis) { tr.externalVisData = vis; }

/*
=================
R_LoadVisibility
=================
*/
static void R_LoadVisibility(lump_t* l) {
	int len;
	byte* buf;

	len = l->filelen;
	if(!len) {
		return;
	}
	buf = fileBase + l->fileofs;

	s_worldData.numClusters = LittleLong(((int*)buf)[0]);
	s_worldData.clusterBytes = LittleLong(((int*)buf)[1]);

	// CM_Load should have given us the vis data to share, so
	// we don't need to allocate another copy
	if(tr.externalVisData) {
		s_worldData.vis = tr.externalVisData;
	} else {
		byte* dest;

		dest = ri.Hunk_Alloc(len - 8, h_low);
		Com_Memcpy(dest, buf + 8, len - 8);
		s_worldData.vis = dest;
	}
}

//===============================================================================

/*
===============
ShaderForShaderNum
===============
*/
static shader_t* ShaderForShaderNum(int shaderNum, int lightmapNum) {
	shader_t* shader;
	dshader_t* dsh;

	int _shaderNum = LittleLong(shaderNum);
	if(_shaderNum < 0 || _shaderNum >= s_worldData.numShaders) {
		ri.Error(ERR_DROP, "ShaderForShaderNum: bad num %i", _shaderNum);
	}
	dsh = &s_worldData.shaders[_shaderNum];

	shader = R_FindShaderEx(dsh->shader, FatLightmap(lightmapNum), true, lightmapNum);

	// if the shader had errors, just use default shader
	if(shader->defaultShader) {
		return tr.defaultShader;
	}

	return shader;
}

void LoadDrawVertToSrfVert(srfVert_t* s, drawVert_t* d, int realLightmapNum, float hdrVertColors[3], vec3_t* bounds) {
	vec4_t v;

	s->xyz[0] = LittleFloat(d->xyz[0]);
	s->xyz[1] = LittleFloat(d->xyz[1]);
	s->xyz[2] = LittleFloat(d->xyz[2]);

	if(bounds) AddPointToBounds(s->xyz, bounds[0], bounds[1]);

	s->st[0] = LittleFloat(d->st[0]);
	s->st[1] = LittleFloat(d->st[1]);

	if(realLightmapNum >= 0) {
		s->lightmap[0] = FatPackU(LittleFloat(d->lightmap[0]), realLightmapNum);
		s->lightmap[1] = FatPackV(LittleFloat(d->lightmap[1]), realLightmapNum);
	} else {
		s->lightmap[0] = LittleFloat(d->lightmap[0]);
		s->lightmap[1] = LittleFloat(d->lightmap[1]);
	}

	v[0] = LittleFloat(d->normal[0]);
	v[1] = LittleFloat(d->normal[1]);
	v[2] = LittleFloat(d->normal[2]);

	R_VaoPackNormal(s->normal, v);

	if(hdrVertColors) {
		v[0] = hdrVertColors[0];
		v[1] = hdrVertColors[1];
		v[2] = hdrVertColors[2];
	} else {
		// hack: convert LDR vertex colors to HDR
		v[0] = MAX(d->color[0], 0.499f);
		v[1] = MAX(d->color[1], 0.499f);
		v[2] = MAX(d->color[2], 0.499f);
	}
	v[3] = d->color[3] / 255.0f;

	R_VaoPackColor(s->color, v);
}

/*
===============
ParseFace
===============
*/
static void ParseFace(dsurface_t* ds, drawVert_t* verts, float* hdrVertColors, msurface_t* surf, int* indexes) {
	int i, j;
	srfBspSurface_t* cv;
	glIndex_t* tri;
	int numVerts, numIndexes, badTriangles;
	int realLightmapNum;

	realLightmapNum = LittleLong(ds->lightmapNum);

	// get fog volume
	surf->fogIndex = LittleLong(ds->fogNum) + 1;

	// get surfFlags from bsp
	surf->surfaceFlags = s_worldData.shaders[ds->shaderNum].surfaceFlags;

	// get shader value
	surf->shader = ShaderForShaderNum(ds->shaderNum, realLightmapNum);

	numVerts = LittleLong(ds->numVerts);
	if(numVerts > MAX_FACE_POINTS) {
		ri.Printf(PRINT_WARNING, "WARNING: MAX_FACE_POINTS exceeded: %i\n", numVerts);
		numVerts = MAX_FACE_POINTS;
		surf->shader = tr.defaultShader;
	}

	numIndexes = LittleLong(ds->numIndexes);

	// cv = ri.Hunk_Alloc(sizeof(*cv), h_low);
	cv = (void*)surf->data;
	cv->surfaceType = SF_FACE;

	cv->numIndexes = numIndexes;
	cv->indexes = ri.Hunk_Alloc(numIndexes * sizeof(cv->indexes[0]), h_low);

	cv->numVerts = numVerts;
	cv->verts = ri.Hunk_Alloc(numVerts * sizeof(cv->verts[0]), h_low);

	// copy vertexes
	surf->cullinfo.type = CULLINFO_PLANE | CULLINFO_BOX;
	ClearBounds(surf->cullinfo.bounds[0], surf->cullinfo.bounds[1]);
	verts += LittleLong(ds->firstVert);
	for(i = 0; i < numVerts; i++) LoadDrawVertToSrfVert(&cv->verts[i], &verts[i], realLightmapNum, hdrVertColors ? hdrVertColors + (ds->firstVert + i) * 3 : NULL, surf->cullinfo.bounds);

	// copy triangles
	badTriangles = 0;
	indexes += LittleLong(ds->firstIndex);
	for(i = 0, tri = cv->indexes; i < numIndexes; i += 3, tri += 3) {
		for(j = 0; j < 3; j++) {
			tri[j] = LittleLong(indexes[i + j]);

			if(tri[j] >= numVerts) {
				ri.Error(ERR_DROP, "Bad index in face surface");
			}
		}

		if((tri[0] == tri[1]) || (tri[1] == tri[2]) || (tri[0] == tri[2])) {
			tri -= 3;
			badTriangles++;
		}
	}

	if(badTriangles) {
		ri.Printf(PRINT_WARNING, "Face has bad triangles, originally shader %s %d tris %d verts, now %d tris\n", surf->shader->name, numIndexes / 3, numVerts, numIndexes / 3 - badTriangles);
		cv->numIndexes -= badTriangles * 3;
	}

	// take the plane information from the lightmap vector
	for(i = 0; i < 3; i++) {
		cv->cullPlane.normal[i] = LittleFloat(ds->lightmapVecs[2][i]);
	}
	cv->cullPlane.dist = DotProduct(cv->verts[0].xyz, cv->cullPlane.normal);
	SetPlaneSignbits(&cv->cullPlane);
	cv->cullPlane.type = PlaneTypeForNormal(cv->cullPlane.normal);
	surf->cullinfo.plane = cv->cullPlane;

	surf->data = (surfaceType_t*)cv;

	// Calculate tangent spaces
	{
		srfVert_t* dv[3];

		for(i = 0, tri = cv->indexes; i < numIndexes; i += 3, tri += 3) {
			dv[0] = &cv->verts[tri[0]];
			dv[1] = &cv->verts[tri[1]];
			dv[2] = &cv->verts[tri[2]];

			R_CalcTangentVectors(dv);
		}
	}
}

/*
===============
ParseMesh
===============
*/
static void ParseMesh(dsurface_t* ds, drawVert_t* verts, float* hdrVertColors, msurface_t* surf) {
	srfBspSurface_t* grid = (srfBspSurface_t*)surf->data;
	int i;
	int width, height, numPoints;
	srfVert_t points[MAX_PATCH_SIZE * MAX_PATCH_SIZE];
	vec3_t bounds[2];
	vec3_t tmpVec;
	static surfaceType_t skipData = SF_SKIP;
	int realLightmapNum;

	realLightmapNum = LittleLong(ds->lightmapNum);

	// get fog volume
	surf->fogIndex = LittleLong(ds->fogNum) + 1;

	// get surfFlags from bsp
	surf->surfaceFlags = s_worldData.shaders[ds->shaderNum].surfaceFlags;

	// get shader value
	surf->shader = ShaderForShaderNum(ds->shaderNum, realLightmapNum);

	// we may have a nodraw surface, because they might still need to
	// be around for movement clipping
	if(s_worldData.shaders[LittleLong(ds->shaderNum)].surfaceFlags & SURF_NODRAW) {
		surf->data = &skipData;
		return;
	}

	width = LittleLong(ds->patchWidth);
	height = LittleLong(ds->patchHeight);

	if(width < 0 || width > MAX_PATCH_SIZE || height < 0 || height > MAX_PATCH_SIZE) ri.Error(ERR_DROP, "ParseMesh: bad size");

	verts += LittleLong(ds->firstVert);
	numPoints = width * height;
	for(i = 0; i < numPoints; i++) LoadDrawVertToSrfVert(&points[i], &verts[i], realLightmapNum, hdrVertColors ? hdrVertColors + (ds->firstVert + i) * 3 : NULL, NULL);

	// pre-tesseleate
	R_SubdividePatchToGrid(grid, width, height, points);

	// copy the level of detail origin, which is the center
	// of the group of all curves that must subdivide the same
	// to avoid cracking
	for(i = 0; i < 3; i++) {
		bounds[0][i] = LittleFloat(ds->lightmapVecs[0][i]);
		bounds[1][i] = LittleFloat(ds->lightmapVecs[1][i]);
	}
	VectorAdd(bounds[0], bounds[1], bounds[1]);
	VectorScale(bounds[1], 0.5f, grid->lodOrigin);
	VectorSubtract(bounds[0], grid->lodOrigin, tmpVec);
	grid->lodRadius = VectorLength(tmpVec);

	surf->cullinfo.type = CULLINFO_BOX | CULLINFO_SPHERE;
	VectorCopy(grid->cullBounds[0], surf->cullinfo.bounds[0]);
	VectorCopy(grid->cullBounds[1], surf->cullinfo.bounds[1]);
	VectorCopy(grid->cullOrigin, surf->cullinfo.localOrigin);
	surf->cullinfo.radius = grid->cullRadius;
}

/*
===============
ParseTriSurf
===============
*/
static void ParseTriSurf(dsurface_t* ds, drawVert_t* verts, float* hdrVertColors, msurface_t* surf, int* indexes) {
	srfBspSurface_t* cv;
	glIndex_t* tri;
	int i, j;
	int numVerts, numIndexes, badTriangles;

	// get fog volume
	surf->fogIndex = LittleLong(ds->fogNum) + 1;

	// get surfFlags from bsp
	surf->surfaceFlags = s_worldData.shaders[ds->shaderNum].surfaceFlags;

	// get shader
	surf->shader = ShaderForShaderNum(ds->shaderNum, LIGHTMAP_BY_VERTEX);

	numVerts = LittleLong(ds->numVerts);
	numIndexes = LittleLong(ds->numIndexes);

	// cv = ri.Hunk_Alloc(sizeof(*cv), h_low);
	cv = (void*)surf->data;
	cv->surfaceType = SF_TRIANGLES;

	cv->numIndexes = numIndexes;
	cv->indexes = ri.Hunk_Alloc(numIndexes * sizeof(cv->indexes[0]), h_low);

	cv->numVerts = numVerts;
	cv->verts = ri.Hunk_Alloc(numVerts * sizeof(cv->verts[0]), h_low);

	surf->data = (surfaceType_t*)cv;

	// copy vertexes
	surf->cullinfo.type = CULLINFO_BOX;
	ClearBounds(surf->cullinfo.bounds[0], surf->cullinfo.bounds[1]);
	verts += LittleLong(ds->firstVert);
	for(i = 0; i < numVerts; i++) LoadDrawVertToSrfVert(&cv->verts[i], &verts[i], -1, hdrVertColors ? hdrVertColors + (ds->firstVert + i) * 3 : NULL, surf->cullinfo.bounds);

	// copy triangles
	badTriangles = 0;
	indexes += LittleLong(ds->firstIndex);
	for(i = 0, tri = cv->indexes; i < numIndexes; i += 3, tri += 3) {
		for(j = 0; j < 3; j++) {
			tri[j] = LittleLong(indexes[i + j]);

			if(tri[j] >= numVerts) {
				ri.Error(ERR_DROP, "Bad index in face surface");
			}
		}

		if((tri[0] == tri[1]) || (tri[1] == tri[2]) || (tri[0] == tri[2])) {
			tri -= 3;
			badTriangles++;
		}
	}

	if(badTriangles) {
		ri.Printf(PRINT_WARNING, "Trisurf has bad triangles, originally shader %s %d tris %d verts, now %d tris\n", surf->shader->name, numIndexes / 3, numVerts, numIndexes / 3 - badTriangles);
		cv->numIndexes -= badTriangles * 3;
	}

	// Calculate tangent spaces
	{
		srfVert_t* dv[3];

		for(i = 0, tri = cv->indexes; i < numIndexes; i += 3, tri += 3) {
			dv[0] = &cv->verts[tri[0]];
			dv[1] = &cv->verts[tri[1]];
			dv[2] = &cv->verts[tri[2]];

			R_CalcTangentVectors(dv);
		}
	}
}

/*
===============
ParseFlare
===============
*/
static void ParseFlare(dsurface_t* ds, drawVert_t* verts, msurface_t* surf, int* indexes) {
	srfFlare_t* flare;
	int i;

	// get fog volume
	surf->fogIndex = LittleLong(ds->fogNum) + 1;

	// get shader
	surf->shader = ShaderForShaderNum(ds->shaderNum, LIGHTMAP_BY_VERTEX);

	flare = (void*)surf->data;
	flare->surfaceType = SF_SKIP;

	surf->data = (surfaceType_t*)flare;

	for(i = 0; i < 3; i++) {
		flare->origin[i] = LittleFloat(ds->lightmapOrigin[i]);
		flare->color[i] = LittleFloat(ds->lightmapVecs[0][i]);
		flare->normal[i] = LittleFloat(ds->lightmapVecs[2][i]);
	}

	surf->cullinfo.type = CULLINFO_NONE;
}

/*
=================
R_MergedWidthPoints

returns true if there are grid points merged on a width edge
=================
*/
int R_MergedWidthPoints(srfBspSurface_t* grid, int offset) {
	int i, j;

	for(i = 1; i < grid->width - 1; i++) {
		for(j = i + 1; j < grid->width - 1; j++) {
			if(fabs(grid->verts[i + offset].xyz[0] - grid->verts[j + offset].xyz[0]) > .1) continue;
			if(fabs(grid->verts[i + offset].xyz[1] - grid->verts[j + offset].xyz[1]) > .1) continue;
			if(fabs(grid->verts[i + offset].xyz[2] - grid->verts[j + offset].xyz[2]) > .1) continue;
			return true;
		}
	}
	return false;
}

/*
=================
R_MergedHeightPoints

returns true if there are grid points merged on a height edge
=================
*/
int R_MergedHeightPoints(srfBspSurface_t* grid, int offset) {
	int i, j;

	for(i = 1; i < grid->height - 1; i++) {
		for(j = i + 1; j < grid->height - 1; j++) {
			if(fabs(grid->verts[grid->width * i + offset].xyz[0] - grid->verts[grid->width * j + offset].xyz[0]) > .1) continue;
			if(fabs(grid->verts[grid->width * i + offset].xyz[1] - grid->verts[grid->width * j + offset].xyz[1]) > .1) continue;
			if(fabs(grid->verts[grid->width * i + offset].xyz[2] - grid->verts[grid->width * j + offset].xyz[2]) > .1) continue;
			return true;
		}
	}
	return false;
}

/*
=================
R_FixSharedVertexLodError_r

NOTE: never sync LoD through grid edges with merged points!

FIXME: write generalized version that also avoids cracks between a patch and one that meets half way?
=================
*/
void R_FixSharedVertexLodError_r(int start, srfBspSurface_t* grid1) {
	int j, k, l, m, n, offset1, offset2, touch;
	srfBspSurface_t* grid2;

	for(j = start; j < s_worldData.numsurfaces; j++) {
		//
		grid2 = (srfBspSurface_t*)s_worldData.surfaces[j].data;
		// if this surface is not a grid
		if(grid2->surfaceType != SF_GRID) continue;
		// if the LOD errors are already fixed for this patch
		if(grid2->lodFixed == 2) continue;
		// grids in the same LOD group should have the exact same lod radius
		if(grid1->lodRadius != grid2->lodRadius) continue;
		// grids in the same LOD group should have the exact same lod origin
		if(grid1->lodOrigin[0] != grid2->lodOrigin[0]) continue;
		if(grid1->lodOrigin[1] != grid2->lodOrigin[1]) continue;
		if(grid1->lodOrigin[2] != grid2->lodOrigin[2]) continue;
		//
		touch = false;
		for(n = 0; n < 2; n++) {
			//
			if(n)
				offset1 = (grid1->height - 1) * grid1->width;
			else
				offset1 = 0;
			if(R_MergedWidthPoints(grid1, offset1)) continue;
			for(k = 1; k < grid1->width - 1; k++) {
				for(m = 0; m < 2; m++) {
					if(m)
						offset2 = (grid2->height - 1) * grid2->width;
					else
						offset2 = 0;
					if(R_MergedWidthPoints(grid2, offset2)) continue;
					for(l = 1; l < grid2->width - 1; l++) {
						//
						if(fabs(grid1->verts[k + offset1].xyz[0] - grid2->verts[l + offset2].xyz[0]) > .1) continue;
						if(fabs(grid1->verts[k + offset1].xyz[1] - grid2->verts[l + offset2].xyz[1]) > .1) continue;
						if(fabs(grid1->verts[k + offset1].xyz[2] - grid2->verts[l + offset2].xyz[2]) > .1) continue;
						// ok the points are equal and should have the same lod error
						grid2->widthLodError[l] = grid1->widthLodError[k];
						touch = true;
					}
				}
				for(m = 0; m < 2; m++) {
					if(m)
						offset2 = grid2->width - 1;
					else
						offset2 = 0;
					if(R_MergedHeightPoints(grid2, offset2)) continue;
					for(l = 1; l < grid2->height - 1; l++) {
						//
						if(fabs(grid1->verts[k + offset1].xyz[0] - grid2->verts[grid2->width * l + offset2].xyz[0]) > .1) continue;
						if(fabs(grid1->verts[k + offset1].xyz[1] - grid2->verts[grid2->width * l + offset2].xyz[1]) > .1) continue;
						if(fabs(grid1->verts[k + offset1].xyz[2] - grid2->verts[grid2->width * l + offset2].xyz[2]) > .1) continue;
						// ok the points are equal and should have the same lod error
						grid2->heightLodError[l] = grid1->widthLodError[k];
						touch = true;
					}
				}
			}
		}
		for(n = 0; n < 2; n++) {
			//
			if(n)
				offset1 = grid1->width - 1;
			else
				offset1 = 0;
			if(R_MergedHeightPoints(grid1, offset1)) continue;
			for(k = 1; k < grid1->height - 1; k++) {
				for(m = 0; m < 2; m++) {
					if(m)
						offset2 = (grid2->height - 1) * grid2->width;
					else
						offset2 = 0;
					if(R_MergedWidthPoints(grid2, offset2)) continue;
					for(l = 1; l < grid2->width - 1; l++) {
						//
						if(fabs(grid1->verts[grid1->width * k + offset1].xyz[0] - grid2->verts[l + offset2].xyz[0]) > .1) continue;
						if(fabs(grid1->verts[grid1->width * k + offset1].xyz[1] - grid2->verts[l + offset2].xyz[1]) > .1) continue;
						if(fabs(grid1->verts[grid1->width * k + offset1].xyz[2] - grid2->verts[l + offset2].xyz[2]) > .1) continue;
						// ok the points are equal and should have the same lod error
						grid2->widthLodError[l] = grid1->heightLodError[k];
						touch = true;
					}
				}
				for(m = 0; m < 2; m++) {
					if(m)
						offset2 = grid2->width - 1;
					else
						offset2 = 0;
					if(R_MergedHeightPoints(grid2, offset2)) continue;
					for(l = 1; l < grid2->height - 1; l++) {
						//
						if(fabs(grid1->verts[grid1->width * k + offset1].xyz[0] - grid2->verts[grid2->width * l + offset2].xyz[0]) > .1) continue;
						if(fabs(grid1->verts[grid1->width * k + offset1].xyz[1] - grid2->verts[grid2->width * l + offset2].xyz[1]) > .1) continue;
						if(fabs(grid1->verts[grid1->width * k + offset1].xyz[2] - grid2->verts[grid2->width * l + offset2].xyz[2]) > .1) continue;
						// ok the points are equal and should have the same lod error
						grid2->heightLodError[l] = grid1->heightLodError[k];
						touch = true;
					}
				}
			}
		}
		if(touch) {
			grid2->lodFixed = 2;
			R_FixSharedVertexLodError_r(start, grid2);
			// NOTE: this would be correct but makes things really slow
			// grid2->lodFixed = 1;
		}
	}
}

/*
=================
R_FixSharedVertexLodError

This function assumes that all patches in one group are nicely stitched together for the highest LoD.
If this is not the case this function will still do its job but won't fix the highest LoD cracks.
=================
*/
void R_FixSharedVertexLodError(void) {
	int i;
	srfBspSurface_t* grid1;

	for(i = 0; i < s_worldData.numsurfaces; i++) {
		//
		grid1 = (srfBspSurface_t*)s_worldData.surfaces[i].data;
		// if this surface is not a grid
		if(grid1->surfaceType != SF_GRID) continue;
		//
		if(grid1->lodFixed) continue;
		//
		grid1->lodFixed = 2;
		// recursively fix other patches in the same LOD group
		R_FixSharedVertexLodError_r(i + 1, grid1);
	}
}

/*
===============
R_StitchPatches
===============
*/
int R_StitchPatches(int grid1num, int grid2num) {
	float *v1, *v2;
	srfBspSurface_t *grid1, *grid2;
	int k, l, m, n, offset1, offset2, row, column;

	grid1 = (srfBspSurface_t*)s_worldData.surfaces[grid1num].data;
	grid2 = (srfBspSurface_t*)s_worldData.surfaces[grid2num].data;
	for(n = 0; n < 2; n++) {
		//
		if(n)
			offset1 = (grid1->height - 1) * grid1->width;
		else
			offset1 = 0;
		if(R_MergedWidthPoints(grid1, offset1)) continue;
		for(k = 0; k < grid1->width - 2; k += 2) {
			for(m = 0; m < 2; m++) {
				if(grid2->width >= MAX_GRID_SIZE) break;
				if(m)
					offset2 = (grid2->height - 1) * grid2->width;
				else
					offset2 = 0;
				for(l = 0; l < grid2->width - 1; l++) {
					//
					v1 = grid1->verts[k + offset1].xyz;
					v2 = grid2->verts[l + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;

					v1 = grid1->verts[k + 2 + offset1].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;
					//
					v1 = grid2->verts[l + offset2].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if(fabs(v1[0] - v2[0]) < .01 && fabs(v1[1] - v2[1]) < .01 && fabs(v1[2] - v2[2]) < .01) continue;
					//
					// ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert column into grid2 right after after column l
					if(m)
						row = grid2->height - 1;
					else
						row = 0;
					R_GridInsertColumn(grid2, l + 1, row, grid1->verts[k + 1 + offset1].xyz, grid1->widthLodError[k + 1]);
					grid2->lodStitched = false;
					s_worldData.surfaces[grid2num].data = (void*)grid2;
					return true;
				}
			}
			for(m = 0; m < 2; m++) {
				if(grid2->height >= MAX_GRID_SIZE) break;
				if(m)
					offset2 = grid2->width - 1;
				else
					offset2 = 0;
				for(l = 0; l < grid2->height - 1; l++) {
					//
					v1 = grid1->verts[k + offset1].xyz;
					v2 = grid2->verts[grid2->width * l + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;

					v1 = grid1->verts[k + 2 + offset1].xyz;
					v2 = grid2->verts[grid2->width * (l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;
					//
					v1 = grid2->verts[grid2->width * l + offset2].xyz;
					v2 = grid2->verts[grid2->width * (l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) < .01 && fabs(v1[1] - v2[1]) < .01 && fabs(v1[2] - v2[2]) < .01) continue;
					//
					// ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert row into grid2 right after after row l
					if(m)
						column = grid2->width - 1;
					else
						column = 0;
					R_GridInsertRow(grid2, l + 1, column, grid1->verts[k + 1 + offset1].xyz, grid1->widthLodError[k + 1]);
					grid2->lodStitched = false;
					s_worldData.surfaces[grid2num].data = (void*)grid2;
					return true;
				}
			}
		}
	}
	for(n = 0; n < 2; n++) {
		//
		if(n)
			offset1 = grid1->width - 1;
		else
			offset1 = 0;
		if(R_MergedHeightPoints(grid1, offset1)) continue;
		for(k = 0; k < grid1->height - 2; k += 2) {
			for(m = 0; m < 2; m++) {
				if(grid2->width >= MAX_GRID_SIZE) break;
				if(m)
					offset2 = (grid2->height - 1) * grid2->width;
				else
					offset2 = 0;
				for(l = 0; l < grid2->width - 1; l++) {
					//
					v1 = grid1->verts[grid1->width * k + offset1].xyz;
					v2 = grid2->verts[l + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;

					v1 = grid1->verts[grid1->width * (k + 2) + offset1].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;
					//
					v1 = grid2->verts[l + offset2].xyz;
					v2 = grid2->verts[(l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) < .01 && fabs(v1[1] - v2[1]) < .01 && fabs(v1[2] - v2[2]) < .01) continue;
					//
					// ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert column into grid2 right after after column l
					if(m)
						row = grid2->height - 1;
					else
						row = 0;
					R_GridInsertColumn(grid2, l + 1, row, grid1->verts[grid1->width * (k + 1) + offset1].xyz, grid1->heightLodError[k + 1]);
					grid2->lodStitched = false;
					s_worldData.surfaces[grid2num].data = (void*)grid2;
					return true;
				}
			}
			for(m = 0; m < 2; m++) {
				if(grid2->height >= MAX_GRID_SIZE) break;
				if(m)
					offset2 = grid2->width - 1;
				else
					offset2 = 0;
				for(l = 0; l < grid2->height - 1; l++) {
					//
					v1 = grid1->verts[grid1->width * k + offset1].xyz;
					v2 = grid2->verts[grid2->width * l + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;

					v1 = grid1->verts[grid1->width * (k + 2) + offset1].xyz;
					v2 = grid2->verts[grid2->width * (l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;
					//
					v1 = grid2->verts[grid2->width * l + offset2].xyz;
					v2 = grid2->verts[grid2->width * (l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) < .01 && fabs(v1[1] - v2[1]) < .01 && fabs(v1[2] - v2[2]) < .01) continue;
					//
					// ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert row into grid2 right after after row l
					if(m)
						column = grid2->width - 1;
					else
						column = 0;
					R_GridInsertRow(grid2, l + 1, column, grid1->verts[grid1->width * (k + 1) + offset1].xyz, grid1->heightLodError[k + 1]);
					grid2->lodStitched = false;
					s_worldData.surfaces[grid2num].data = (void*)grid2;
					return true;
				}
			}
		}
	}
	for(n = 0; n < 2; n++) {
		//
		if(n)
			offset1 = (grid1->height - 1) * grid1->width;
		else
			offset1 = 0;
		if(R_MergedWidthPoints(grid1, offset1)) continue;
		for(k = grid1->width - 1; k > 1; k -= 2) {
			for(m = 0; m < 2; m++) {
				if(!grid2 || grid2->width >= MAX_GRID_SIZE) break;
				if(m)
					offset2 = (grid2->height - 1) * grid2->width;
				else
					offset2 = 0;
				for(l = 0; l < grid2->width - 1; l++) {
					//
					v1 = grid1->verts[k + offset1].xyz;
					v2 = grid2->verts[l + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;

					v1 = grid1->verts[k - 2 + offset1].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;
					//
					v1 = grid2->verts[l + offset2].xyz;
					v2 = grid2->verts[(l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) < .01 && fabs(v1[1] - v2[1]) < .01 && fabs(v1[2] - v2[2]) < .01) continue;
					//
					// ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert column into grid2 right after after column l
					if(m)
						row = grid2->height - 1;
					else
						row = 0;
					R_GridInsertColumn(grid2, l + 1, row, grid1->verts[k - 1 + offset1].xyz, grid1->widthLodError[k + 1]);
					grid2->lodStitched = false;
					s_worldData.surfaces[grid2num].data = (void*)grid2;
					return true;
				}
			}
			for(m = 0; m < 2; m++) {
				if(!grid2 || grid2->height >= MAX_GRID_SIZE) break;
				if(m)
					offset2 = grid2->width - 1;
				else
					offset2 = 0;
				for(l = 0; l < grid2->height - 1; l++) {
					//
					v1 = grid1->verts[k + offset1].xyz;
					v2 = grid2->verts[grid2->width * l + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;

					v1 = grid1->verts[k - 2 + offset1].xyz;
					v2 = grid2->verts[grid2->width * (l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;
					//
					v1 = grid2->verts[grid2->width * l + offset2].xyz;
					v2 = grid2->verts[grid2->width * (l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) < .01 && fabs(v1[1] - v2[1]) < .01 && fabs(v1[2] - v2[2]) < .01) continue;
					//
					// ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert row into grid2 right after after row l
					if(m)
						column = grid2->width - 1;
					else
						column = 0;
					R_GridInsertRow(grid2, l + 1, column, grid1->verts[k - 1 + offset1].xyz, grid1->widthLodError[k + 1]);
					if(!grid2) break;
					grid2->lodStitched = false;
					s_worldData.surfaces[grid2num].data = (void*)grid2;
					return true;
				}
			}
		}
	}
	for(n = 0; n < 2; n++) {
		//
		if(n)
			offset1 = grid1->width - 1;
		else
			offset1 = 0;
		if(R_MergedHeightPoints(grid1, offset1)) continue;
		for(k = grid1->height - 1; k > 1; k -= 2) {
			for(m = 0; m < 2; m++) {
				if(!grid2 || grid2->width >= MAX_GRID_SIZE) break;
				if(m)
					offset2 = (grid2->height - 1) * grid2->width;
				else
					offset2 = 0;
				for(l = 0; l < grid2->width - 1; l++) {
					//
					v1 = grid1->verts[grid1->width * k + offset1].xyz;
					v2 = grid2->verts[l + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;

					v1 = grid1->verts[grid1->width * (k - 2) + offset1].xyz;
					v2 = grid2->verts[l + 1 + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;
					//
					v1 = grid2->verts[l + offset2].xyz;
					v2 = grid2->verts[(l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) < .01 && fabs(v1[1] - v2[1]) < .01 && fabs(v1[2] - v2[2]) < .01) continue;
					//
					// ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert column into grid2 right after after column l
					if(m)
						row = grid2->height - 1;
					else
						row = 0;
					R_GridInsertColumn(grid2, l + 1, row, grid1->verts[grid1->width * (k - 1) + offset1].xyz, grid1->heightLodError[k + 1]);
					grid2->lodStitched = false;
					s_worldData.surfaces[grid2num].data = (void*)grid2;
					return true;
				}
			}
			for(m = 0; m < 2; m++) {
				if(!grid2 || grid2->height >= MAX_GRID_SIZE) break;
				if(m)
					offset2 = grid2->width - 1;
				else
					offset2 = 0;
				for(l = 0; l < grid2->height - 1; l++) {
					//
					v1 = grid1->verts[grid1->width * k + offset1].xyz;
					v2 = grid2->verts[grid2->width * l + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;

					v1 = grid1->verts[grid1->width * (k - 2) + offset1].xyz;
					v2 = grid2->verts[grid2->width * (l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) > .1) continue;
					if(fabs(v1[1] - v2[1]) > .1) continue;
					if(fabs(v1[2] - v2[2]) > .1) continue;
					//
					v1 = grid2->verts[grid2->width * l + offset2].xyz;
					v2 = grid2->verts[grid2->width * (l + 1) + offset2].xyz;
					if(fabs(v1[0] - v2[0]) < .01 && fabs(v1[1] - v2[1]) < .01 && fabs(v1[2] - v2[2]) < .01) continue;
					//
					// ri.Printf( PRINT_ALL, "found highest LoD crack between two patches\n" );
					// insert row into grid2 right after after row l
					if(m)
						column = grid2->width - 1;
					else
						column = 0;
					R_GridInsertRow(grid2, l + 1, column, grid1->verts[grid1->width * (k - 1) + offset1].xyz, grid1->heightLodError[k + 1]);
					grid2->lodStitched = false;
					s_worldData.surfaces[grid2num].data = (void*)grid2;
					return true;
				}
			}
		}
	}
	return false;
}

/*
===============
R_TryStitchPatch

This function will try to stitch patches in the same LoD group together for the highest LoD.

Only single missing vertice cracks will be fixed.

Vertices will be joined at the patch side a crack is first found, at the other side
of the patch (on the same row or column) the vertices will not be joined and cracks
might still appear at that side.
===============
*/
int R_TryStitchingPatch(int grid1num) {
	int j, numstitches;
	srfBspSurface_t *grid1, *grid2;

	numstitches = 0;
	grid1 = (srfBspSurface_t*)s_worldData.surfaces[grid1num].data;
	for(j = 0; j < s_worldData.numsurfaces; j++) {
		//
		grid2 = (srfBspSurface_t*)s_worldData.surfaces[j].data;
		// if this surface is not a grid
		if(grid2->surfaceType != SF_GRID) continue;
		// grids in the same LOD group should have the exact same lod radius
		if(grid1->lodRadius != grid2->lodRadius) continue;
		// grids in the same LOD group should have the exact same lod origin
		if(grid1->lodOrigin[0] != grid2->lodOrigin[0]) continue;
		if(grid1->lodOrigin[1] != grid2->lodOrigin[1]) continue;
		if(grid1->lodOrigin[2] != grid2->lodOrigin[2]) continue;
		//
		while(R_StitchPatches(grid1num, j)) {
			numstitches++;
		}
	}
	return numstitches;
}

/*
===============
R_StitchAllPatches
===============
*/
void R_StitchAllPatches(void) {
	int i, stitched, numstitches;
	srfBspSurface_t* grid1;

	numstitches = 0;
	do {
		stitched = false;
		for(i = 0; i < s_worldData.numsurfaces; i++) {
			//
			grid1 = (srfBspSurface_t*)s_worldData.surfaces[i].data;
			// if this surface is not a grid
			if(grid1->surfaceType != SF_GRID) continue;
			//
			if(grid1->lodStitched) continue;
			//
			grid1->lodStitched = true;
			stitched = true;
			//
			numstitches += R_TryStitchingPatch(i);
		}
	} while(stitched);
	ri.Printf(PRINT_ALL, "stitched %d LoD cracks\n", numstitches);
}

/*
===============
R_MovePatchSurfacesToHunk
===============
*/
void R_MovePatchSurfacesToHunk(void) {
	int i;
	srfBspSurface_t* grid;

	for(i = 0; i < s_worldData.numsurfaces; i++) {
		void* copyFrom;
		//
		grid = (srfBspSurface_t*)s_worldData.surfaces[i].data;
		// if this surface is not a grid
		if(grid->surfaceType != SF_GRID) continue;
		//

		copyFrom = grid->widthLodError;
		grid->widthLodError = ri.Hunk_Alloc(grid->width * 4, h_low);
		Com_Memcpy(grid->widthLodError, copyFrom, grid->width * 4);
		ri.Free(copyFrom);

		copyFrom = grid->heightLodError;
		grid->heightLodError = ri.Hunk_Alloc(grid->height * 4, h_low);
		Com_Memcpy(grid->heightLodError, copyFrom, grid->height * 4);
		ri.Free(copyFrom);

		copyFrom = grid->indexes;
		grid->indexes = ri.Hunk_Alloc(grid->numIndexes * sizeof(glIndex_t), h_low);
		Com_Memcpy(grid->indexes, copyFrom, grid->numIndexes * sizeof(glIndex_t));
		ri.Free(copyFrom);

		copyFrom = grid->verts;
		grid->verts = ri.Hunk_Alloc(grid->numVerts * sizeof(srfVert_t), h_low);
		Com_Memcpy(grid->verts, copyFrom, grid->numVerts * sizeof(srfVert_t));
		ri.Free(copyFrom);
	}
}

/*
===============
R_ComputeSurfaceFogFlags

hasFog = true, если ХОТЯ БЫ ОДНА вершина поверхности
лежит внутри объёма тумана (браш с surfaceParm fog).
===============
*/
static void R_ComputeSurfaceFogFlags(void) {
	int i, j, k;
	msurface_t* surf;
	srfBspSurface_t* bspSurf;
	srfVert_t* verts;
	int numVerts;
	fog_t* fog;
	bool anyInside;

	for(i = 0; i < s_worldData.numsurfaces; i++) {
		surf = &s_worldData.surfaces[i];
		surf->hasFog = false;

		// 0 — «нет тумана», 1..numfogs-1 — реальные fog-браши
		if(surf->fogIndex <= 0 || surf->fogIndex >= s_worldData.numfogs) {
			continue;
		}

		switch(*(surf->data)) {
			case SF_FACE:
			case SF_GRID:
			case SF_TRIANGLES:
				bspSurf = (srfBspSurface_t*)surf->data;
				numVerts = bspSurf->numVerts;
				verts = bspSurf->verts;
				break;

			default: continue;
		}

		if(!verts || numVerts <= 0) {
			continue;
		}

		fog = &s_worldData.fogs[surf->fogIndex];

		anyInside = false;
		for(j = 0; j < numVerts && !anyInside; j++) {
			bool inside = true;

			for(k = 0; k < 3; k++) {
				if(verts[j].xyz[k] < fog->bounds[0][k] || verts[j].xyz[k] > fog->bounds[1][k]) {
					inside = false;
					break;
				}
			}

			if(inside) {
				anyInside = true;
			}
		}

		surf->hasFog = anyInside;
	}
}

static void R_PrecomputeCullInfo(void) {
	for(int i = 0; i < s_worldData.numsurfaces; i++) {
		msurface_t* surf = &s_worldData.surfaces[i];
		cullinfo_t* ci = &surf->cullinfo;

		if(ci->type & CULLINFO_BOX) {
			ci->center[0] = (ci->bounds[0][0] + ci->bounds[1][0]) * 0.5f;
			ci->center[1] = (ci->bounds[0][1] + ci->bounds[1][1]) * 0.5f;
			ci->center[2] = (ci->bounds[0][2] + ci->bounds[1][2]) * 0.5f;

			vec3_t diag;
			VectorSubtract(ci->bounds[1], ci->bounds[0], diag);
			float r = VectorLength(diag) * 0.5f;
			ci->radiusSquared = r * r;
		} else if(ci->type & CULLINFO_SPHERE) {
			VectorCopy(ci->localOrigin, ci->center);
			ci->radiusSquared = ci->radius * ci->radius;
		}
	}
}

typedef enum {
	DISPLACEMENT_ALPHA_BASE = 0,
	DISPLACEMENT_ALPHA_OVERLAY,
	DISPLACEMENT_ALPHA_MIXED,
	DISPLACEMENT_ALPHA_CLASS_COUNT
} displacementAlphaClass_t;

typedef struct {
	int flaggedSurfaces;
	int supportedSurfaces;
	int optimizedSurfaces;
	int splitSurfaces;
	int uniformBaseSurfaces;
	int uniformOverlaySurfaces;
	int mixedOnlySurfaces;
	int gridBaseSurfaces;
	int gridOverlaySurfaces;
	int gridMixedSurfaces;
	int unsupportedShaders;
	int unsupportedGeometry;
	int malformedSurfaces;
	int totalTriangles;
	int baseTriangles;
	int overlayTriangles;
	int mixedTriangles;
	int drawPartsCreated;
} displacementStats_t;

static displacementAlphaClass_t R_ClassifyDisplacementTriangle(const srfBspSurface_t* mesh, int firstIndex) {
	uint16_t a = mesh->verts[mesh->indexes[firstIndex + 0]].color[3];
	uint16_t b = mesh->verts[mesh->indexes[firstIndex + 1]].color[3];
	uint16_t c = mesh->verts[mesh->indexes[firstIndex + 2]].color[3];

	if(a == 0 && b == 0 && c == 0) return DISPLACEMENT_ALPHA_BASE;
	if(a == 65535 && b == 65535 && c == 65535) return DISPLACEMENT_ALPHA_OVERLAY;
	return DISPLACEMENT_ALPHA_MIXED;
}

static bool R_ClassifyDisplacementGrid(const srfBspSurface_t* grid, displacementAlphaClass_t* alphaClass) {
	bool allZero = true;
	bool allOne = true;
	int i;

	if(!grid || !grid->verts || grid->numVerts <= 0) return false;

	for(i = 0; i < grid->numVerts; i++) {
		uint16_t alpha = grid->verts[i].color[3];
		if(alpha != 0) allZero = false;
		if(alpha != 65535) allOne = false;
		if(!allZero && !allOne) break;
	}

	if(allZero) *alphaClass = DISPLACEMENT_ALPHA_BASE;
	else if(allOne) *alphaClass = DISPLACEMENT_ALPHA_OVERLAY;
	else *alphaClass = DISPLACEMENT_ALPHA_MIXED;
	return true;
}

static void R_SetDisplacementUniformPart(msurface_t* surf, shader_t* shader, displacementStats_t* stats) {
	surf->displacementParts = ri.Hunk_Alloc(sizeof(*surf->displacementParts), h_low);
	surf->numDisplacementParts = 1;
	surf->displacementParts[0].data = surf->data;
	surf->displacementParts[0].shader = shader;
	stats->drawPartsCreated++;
}

static srfBspSurface_t* R_BuildDisplacementTrianglePart(const srfBspSurface_t* source, displacementAlphaClass_t alphaClass, int numIndexes) {
	srfBspSurface_t* part;
	int* vertexRemap;
	int* newToOld;
	int numUsedVerts = 0;
	int indexWrite = 0;
	int i, j;

	if(!source || numIndexes <= 0 || source->numVerts <= 0) return NULL;

	vertexRemap = ri.Malloc(source->numVerts * sizeof(*vertexRemap));
	newToOld = ri.Malloc(source->numVerts * sizeof(*newToOld));
	if(!vertexRemap || !newToOld) {
		if(vertexRemap) ri.Free(vertexRemap);
		if(newToOld) ri.Free(newToOld);
		return NULL;
	}
	Com_Memset(vertexRemap, 0xFF, source->numVerts * sizeof(*vertexRemap));

	// Build a compact per-class vertex remap. Reusing the full source vertex
	// array for every partition would make VaoCache upload that entire array
	// once per part, wasting bandwidth and memory.
	for(i = 0; i < source->numIndexes; i += 3) {
		if(R_ClassifyDisplacementTriangle(source, i) != alphaClass) continue;
		for(j = 0; j < 3; j++) {
			int oldIndex = source->indexes[i + j];
			if(vertexRemap[oldIndex] < 0) {
				if(numUsedVerts >= 65536) {
					ri.Free(vertexRemap);
					ri.Free(newToOld);
					return NULL;
				}
				vertexRemap[oldIndex] = numUsedVerts;
				newToOld[numUsedVerts++] = oldIndex;
			}
		}
	}

	if(numUsedVerts <= 0) {
		ri.Free(vertexRemap);
		ri.Free(newToOld);
		return NULL;
	}

	part = ri.Hunk_Alloc(sizeof(*part), h_low);
	*part = *source;
	part->surfaceType = source->surfaceType;
	part->numVerts = numUsedVerts;
	part->verts = ri.Hunk_Alloc(numUsedVerts * sizeof(*part->verts), h_low);
	part->numIndexes = numIndexes;
	part->indexes = ri.Hunk_Alloc(numIndexes * sizeof(*part->indexes), h_low);

	for(i = 0; i < numUsedVerts; i++) part->verts[i] = source->verts[newToOld[i]];

	for(i = 0; i < source->numIndexes; i += 3) {
		if(R_ClassifyDisplacementTriangle(source, i) != alphaClass) continue;
		for(j = 0; j < 3; j++) part->indexes[indexWrite++] = (glIndex_t)vertexRemap[source->indexes[i + j]];
	}

	ri.Free(vertexRemap);
	ri.Free(newToOld);
	return part;
}

static bool R_BuildDisplacementTriangleParts(msurface_t* surf, srfBspSurface_t* source, shader_t* baseShader, shader_t* overlayShader, const int classIndexCounts[DISPLACEMENT_ALPHA_CLASS_COUNT], displacementStats_t* stats) {
	static const displacementAlphaClass_t classOrder[DISPLACEMENT_ALPHA_CLASS_COUNT] = {
		DISPLACEMENT_ALPHA_BASE,
		DISPLACEMENT_ALPHA_OVERLAY,
		DISPLACEMENT_ALPHA_MIXED
	};
	int numParts = 0;
	int i, category;
	srfBspSurface_t* partData[DISPLACEMENT_ALPHA_CLASS_COUNT] = {NULL, NULL, NULL};

	for(i = 0; i < DISPLACEMENT_ALPHA_CLASS_COUNT; i++) {
		category = classOrder[i];
		if(classIndexCounts[category] > 0) numParts++;
	}
	if(numParts < 2) return false;

	for(i = 0; i < DISPLACEMENT_ALPHA_CLASS_COUNT; i++) {
		category = classOrder[i];
		if(classIndexCounts[category] <= 0) continue;
		partData[category] = R_BuildDisplacementTrianglePart(source, (displacementAlphaClass_t)category, classIndexCounts[category]);
		if(!partData[category]) return false;
	}

	surf->displacementParts = ri.Hunk_Alloc(numParts * sizeof(*surf->displacementParts), h_low);
	surf->numDisplacementParts = 0;
	for(i = 0; i < DISPLACEMENT_ALPHA_CLASS_COUNT; i++) {
		shader_t* partShader = NULL;
		category = classOrder[i];
		if(!partData[category]) continue;

		switch(category) {
			case DISPLACEMENT_ALPHA_BASE: partShader = baseShader; break;
			case DISPLACEMENT_ALPHA_OVERLAY: partShader = overlayShader; break;
			default: partShader = surf->shader; break;
		}

		surf->displacementParts[surf->numDisplacementParts].data = (surfaceType_t*)partData[category];
		surf->displacementParts[surf->numDisplacementParts].shader = partShader;
		surf->numDisplacementParts++;
	}
	stats->drawPartsCreated += numParts;
	return true;
}

/*
===============================
R_OptimizeDisplacementSurfaces

Runs once after patch subdivision/stitching. Face and triangle-soup meshes
are classified per triangle and split into compact per-class vertex/index
arrays. Patch surfaces keep their dynamic LOD and are optimized only when
every final grid vertex has exactly the same endpoint alpha.
===============================
*/
static void R_OptimizeDisplacementSurfaces(displacementStats_t* stats) {
	int i;

	Com_Memset(stats, 0, sizeof(*stats));

	for(i = 0; i < s_worldData.numsurfaces; i++) {
		msurface_t* surf = &s_worldData.surfaces[i];
		shader_t* baseShader = NULL;
		shader_t* overlayShader = NULL;
		srfBspSurface_t* mesh;
		int classIndexCounts[DISPLACEMENT_ALPHA_CLASS_COUNT] = {0, 0, 0};

		if(!(surf->surfaceFlags & SURF_DISPLACEMENT) && !(surf->shader && (surf->shader->surfaceFlags & SURF_DISPLACEMENT))) continue;
		stats->flaggedSurfaces++;

		if(!surf->shader || !R_GetDisplacementShaderVariants(surf->shader, &baseShader, &overlayShader)) {
			stats->unsupportedShaders++;
			continue;
		}
		stats->supportedSurfaces++;

		if(!surf->data) {
			stats->unsupportedGeometry++;
			continue;
		}

		mesh = (srfBspSurface_t*)surf->data;
		switch(mesh->surfaceType) {
			case SF_FACE:
			case SF_TRIANGLES: {
				int t;
				if(!mesh->verts || !mesh->indexes || mesh->numVerts <= 0 || mesh->numIndexes <= 0 || (mesh->numIndexes % 3) != 0) {
					stats->malformedSurfaces++;
					break;
				}

				for(t = 0; t < mesh->numIndexes; t += 3) {
					displacementAlphaClass_t alphaClass = R_ClassifyDisplacementTriangle(mesh, t);
					classIndexCounts[alphaClass] += 3;
					stats->totalTriangles++;
				}

				stats->baseTriangles += classIndexCounts[DISPLACEMENT_ALPHA_BASE] / 3;
				stats->overlayTriangles += classIndexCounts[DISPLACEMENT_ALPHA_OVERLAY] / 3;
				stats->mixedTriangles += classIndexCounts[DISPLACEMENT_ALPHA_MIXED] / 3;

				if(classIndexCounts[DISPLACEMENT_ALPHA_BASE] > 0 && classIndexCounts[DISPLACEMENT_ALPHA_OVERLAY] == 0 && classIndexCounts[DISPLACEMENT_ALPHA_MIXED] == 0) {
					R_SetDisplacementUniformPart(surf, baseShader, stats);
					stats->uniformBaseSurfaces++;
					stats->optimizedSurfaces++;
				} else if(classIndexCounts[DISPLACEMENT_ALPHA_OVERLAY] > 0 && classIndexCounts[DISPLACEMENT_ALPHA_BASE] == 0 && classIndexCounts[DISPLACEMENT_ALPHA_MIXED] == 0) {
					R_SetDisplacementUniformPart(surf, overlayShader, stats);
					stats->uniformOverlaySurfaces++;
					stats->optimizedSurfaces++;
				} else if(classIndexCounts[DISPLACEMENT_ALPHA_MIXED] > 0 && classIndexCounts[DISPLACEMENT_ALPHA_BASE] == 0 && classIndexCounts[DISPLACEMENT_ALPHA_OVERLAY] == 0) {
					stats->mixedOnlySurfaces++;
				} else if(classIndexCounts[DISPLACEMENT_ALPHA_BASE] > 0 || classIndexCounts[DISPLACEMENT_ALPHA_OVERLAY] > 0) {
					if(R_BuildDisplacementTriangleParts(surf, mesh, baseShader, overlayShader, classIndexCounts, stats)) {
						stats->splitSurfaces++;
						stats->optimizedSurfaces++;
					} else {
						surf->displacementParts = NULL;
						surf->numDisplacementParts = 0;
						stats->malformedSurfaces++;
					}
				}
				break;
			}

			case SF_GRID: {
				displacementAlphaClass_t alphaClass;
				if(!R_ClassifyDisplacementGrid(mesh, &alphaClass)) {
					stats->malformedSurfaces++;
					break;
				}
				if(alphaClass == DISPLACEMENT_ALPHA_BASE) {
					R_SetDisplacementUniformPart(surf, baseShader, stats);
					stats->gridBaseSurfaces++;
					stats->optimizedSurfaces++;
				} else if(alphaClass == DISPLACEMENT_ALPHA_OVERLAY) {
					R_SetDisplacementUniformPart(surf, overlayShader, stats);
					stats->gridOverlaySurfaces++;
					stats->optimizedSurfaces++;
				} else {
					stats->gridMixedSurfaces++;
				}
				break;
			}

			default:
				stats->unsupportedGeometry++;
				break;
		}
	}

	ri.Printf(PRINT_ALL, "\n========== Displacement optimization ==========" );
	ri.Printf(PRINT_ALL, "\nMarked surfaces: %d | eligible shader/surface pairs: %d", stats->flaggedSurfaces, stats->supportedSurfaces);
	ri.Printf(PRINT_ALL, "\nOptimized surfaces: %d | split surfaces: %d | draw groups: %d", stats->optimizedSurfaces, stats->splitSurfaces, stats->drawPartsCreated);
	ri.Printf(PRINT_ALL, "\nTriangles: %d total | base-only: %d | overlay-only: %d | mixed: %d", stats->totalTriangles, stats->baseTriangles, stats->overlayTriangles, stats->mixedTriangles);
	ri.Printf(PRINT_ALL, "\nUniform faces: base %d | overlay %d | mixed-only %d", stats->uniformBaseSurfaces, stats->uniformOverlaySurfaces, stats->mixedOnlySurfaces);
	ri.Printf(PRINT_ALL, "\nPatch grids: base %d | overlay %d | mixed (original blend kept) %d", stats->gridBaseSurfaces, stats->gridOverlaySurfaces, stats->gridMixedSurfaces);
	ri.Printf(PRINT_ALL, "\nFallbacks: unsupported shader %d | unsupported geometry %d | malformed %d", stats->unsupportedShaders, stats->unsupportedGeometry, stats->malformedSurfaces);
	if(stats->totalTriangles > 0) {
		float bypassPercent = 100.0f * (stats->baseTriangles + stats->overlayTriangles) / stats->totalTriangles;
		ri.Printf(PRINT_ALL, "\nPure-alpha triangles bypassing overlay blending: %.1f%%", bypassPercent);
	}
	ri.Printf(PRINT_ALL, "\n===============================================\n");
}

/*
===============
R_LoadSurfaces
===============
*/
static void R_LoadSurfaces(lump_t* surfs, lump_t* verts, lump_t* indexLump) {
	dsurface_t* in;
	msurface_t* out;
	drawVert_t* dv;
	int* indexes;
	int count;
	int numFaces, numMeshes, numTriSurfs, numFlares;
	int i;
	float* hdrVertColors = NULL;

	numFaces = 0;
	numMeshes = 0;
	numTriSurfs = 0;
	numFlares = 0;

	if(surfs->filelen % sizeof(*in)) ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);
	count = surfs->filelen / sizeof(*in);

	dv = (void*)(fileBase + verts->fileofs);
	if(verts->filelen % sizeof(*dv)) ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);

	indexes = (void*)(fileBase + indexLump->fileofs);
	if(indexLump->filelen % sizeof(*indexes)) ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);

	out = ri.Hunk_Alloc(count * sizeof(*out), h_low);

	s_worldData.surfaces = out;
	s_worldData.numsurfaces = count;
	s_worldData.surfacesViewCount = ri.Hunk_Alloc(count * sizeof(*s_worldData.surfacesViewCount), h_low);
	s_worldData.surfacesDlightBits = ri.Hunk_Alloc(count * sizeof(*s_worldData.surfacesDlightBits), h_low);

	// Two passes, allocate surfaces first, then load them full of data
	// This ensures surfaces are close together to reduce L2 cache misses when using VAOs,
	// which don't actually use the verts and indexes
	in = (void*)(fileBase + surfs->fileofs);
	out = s_worldData.surfaces;
	for(i = 0; i < count; i++, in++, out++) {
		out->displacementParts = NULL;
		out->numDisplacementParts = 0;
		switch(LittleLong(in->surfaceType)) {
			case MST_PATCH: out->data = ri.Hunk_Alloc(sizeof(srfBspSurface_t), h_low); break;
			case MST_TRIANGLE_SOUP: out->data = ri.Hunk_Alloc(sizeof(srfBspSurface_t), h_low); break;
			case MST_PLANAR: out->data = ri.Hunk_Alloc(sizeof(srfBspSurface_t), h_low); break;
			case MST_FLARE: out->data = ri.Hunk_Alloc(sizeof(srfFlare_t), h_low); break;
			default: break;
		}
	}

	in = (void*)(fileBase + surfs->fileofs);
	out = s_worldData.surfaces;
	for(i = 0; i < count; i++, in++, out++) {
		switch(LittleLong(in->surfaceType)) {
			case MST_PATCH:
				ParseMesh(in, dv, hdrVertColors, out);
				numMeshes++;
				break;
			case MST_TRIANGLE_SOUP:
				ParseTriSurf(in, dv, hdrVertColors, out, indexes);
				numTriSurfs++;
				break;
			case MST_PLANAR:
				ParseFace(in, dv, hdrVertColors, out, indexes);
				numFaces++;
				break;
			case MST_FLARE:
				ParseFlare(in, dv, out, indexes);
				numFlares++;
				break;
			default: ri.Error(ERR_DROP, "Bad surfaceType");
		}
	}

	if(hdrVertColors) {
		ri.FS_FreeFile(hdrVertColors);
	}

#ifdef PATCH_STITCHING
	R_StitchAllPatches();
#endif

	R_FixSharedVertexLodError();

#ifdef PATCH_STITCHING
	R_MovePatchSurfacesToHunk();
#endif

	R_ComputeSurfaceFogFlags();
	R_PrecomputeCullInfo();

	ri.Printf(PRINT_ALL, "...loaded %d faces, %i meshes, %i trisurfs, %i flares\n", numFaces, numMeshes, numTriSurfs, numFlares);

	// Run last so the console report summarizes fully prepared BSP surfaces.
	{
		displacementStats_t displacementStats;
		R_OptimizeDisplacementSurfaces(&displacementStats);
	}
}

/*
=================
R_BuildBrushBounds

Build an AABB from the axial planes of one BSP brush. Q3 BSP stores the
axial bevel planes on every brush; using the plane equations instead of
model bounds keeps disconnected brushes in func_sky as
separate regions.
=================
*/
static bool R_BuildBrushBounds(const dbrush_t* brushes, int brushCount, const dbrushside_t* sides, int sideCount, int brushIndex, vec3_t bounds[2]) {
	const dbrush_t* brush;
	int firstSide, numSides, i, axis;
	bool haveMin[3] = {false, false, false};
	bool haveMax[3] = {false, false, false};

	if(brushIndex < 0 || brushIndex >= brushCount) return false;
	brush = &brushes[brushIndex];
	firstSide = LittleLong(brush->firstSide);
	numSides = LittleLong(brush->numSides);
	if(firstSide < 0 || numSides < 6 || firstSide > sideCount - numSides) return false;

	for(axis = 0; axis < 3; axis++) {
		bounds[0][axis] = -1.0e30f;
		bounds[1][axis] = 1.0e30f;
	}

	for(i = 0; i < numSides; i++) {
		int planeNum = LittleLong(sides[firstSide + i].planeNum);
		const cplane_t* plane;
		float coord;

		if(planeNum < 0 || planeNum >= s_worldData.numplanes) return false;
		plane = &s_worldData.planes[planeNum];
		// Не полагаемся на PlaneTypeForNormal: он может считать -X/-Y/-Z
		// неосевыми. Проверяем сам нормальный вектор.
		for(axis = 0; axis < 3; axis++) {
			int other1 = (axis + 1) % 3;
			int other2 = (axis + 2) % 3;
			float normal = plane->normal[axis];
			if((normal < 0.999f && normal > -0.999f) || plane->normal[other1] < -0.001f || plane->normal[other1] > 0.001f || plane->normal[other2] < -0.001f || plane->normal[other2] > 0.001f) continue;
			coord = plane->dist / normal;
			if(normal > 0.0f) {
				if(coord < bounds[1][axis]) bounds[1][axis] = coord;
				haveMax[axis] = true;
			} else {
				if(coord > bounds[0][axis]) bounds[0][axis] = coord;
				haveMin[axis] = true;
			}
		}
	}

	for(axis = 0; axis < 3; axis++) {
		if(!haveMin[axis] || !haveMax[axis] || bounds[0][axis] > bounds[1][axis]) return false;
	}
	return true;
}

/*
=================
R_LoadSubmodels
=================
*/
static void R_LoadSubmodels(lump_t* l, lump_t* brushesLump, lump_t* brushSidesLump) {
	dmodel_t* in;
	dbrush_t* brushes;
	dbrushside_t* sides;
	bmodel_t* out;
	int i, j, count, brushCount, sideCount;

	in = (void*)(fileBase + l->fileofs);
	if(l->filelen % sizeof(*in)) ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);
	count = l->filelen / sizeof(*in);

	brushes = (void*)(fileBase + brushesLump->fileofs);
	if(brushesLump->filelen % sizeof(*brushes)) ri.Error(ERR_DROP, "LoadMap: funny brush lump size in %s", s_worldData.name);
	brushCount = brushesLump->filelen / sizeof(*brushes);

	sides = (void*)(fileBase + brushSidesLump->fileofs);
	if(brushSidesLump->filelen % sizeof(*sides)) ri.Error(ERR_DROP, "LoadMap: funny brushside lump size in %s", s_worldData.name);
	sideCount = brushSidesLump->filelen / sizeof(*sides);

	s_worldData.numBModels = count;
	s_worldData.bmodels = out = ri.Hunk_Alloc(count * sizeof(*out), h_low);

	for(i = 0; i < count; i++, in++, out++) {
		model_t* model;
		int firstBrush, numBrushes;

		model = R_AllocModel();

		assert(model != NULL);  // this should never happen
		if(model == NULL) {
			ri.Error(ERR_DROP, "R_LoadSubmodels: R_AllocModel() failed");
		}

		model->type = MOD_BRUSH;
		model->bmodel = out;
		Com_sprintf(model->name, sizeof(model->name), "*%d", i);

		for(j = 0; j < 3; j++) {
			out->bounds[0][j] = LittleFloat(in->mins[j]);
			out->bounds[1][j] = LittleFloat(in->maxs[j]);
		}

		out->firstSurface = LittleLong(in->firstSurface);
		out->numSurfaces = LittleLong(in->numSurfaces);
		firstBrush = LittleLong(in->firstBrush);
		numBrushes = LittleLong(in->numBrushes);
		out->firstBrush = firstBrush;
		out->numBrushes = 0;
		out->brushBounds = NULL;

		if(firstBrush >= 0 && numBrushes > 0 && firstBrush <= brushCount - numBrushes) {
			out->numBrushes = numBrushes;
			out->brushBounds = ri.Hunk_Alloc(numBrushes * sizeof(*out->brushBounds), h_low);
			for(j = 0; j < numBrushes; j++) {
				if(!R_BuildBrushBounds(brushes, brushCount, sides, sideCount, firstBrush + j, out->brushBounds[j])) {
					int axis;
					// Отрицательные границы помечают только этот brush как invalid.
					for(axis = 0; axis < 3; axis++) {
						out->brushBounds[j][0][axis] = 1.0e30f;
						out->brushBounds[j][1][axis] = -1.0e30f;
					}
				}
			}
		} else if(numBrushes > 0) {
			ri.Printf(PRINT_WARNING, "WARNING: inline model *%d has invalid brush range; func_sky will use model bounds\n", i);
		}

		if(i == 0) {
			// Add this for limiting VAO surface creation
			s_worldData.numWorldSurfaces = out->numSurfaces;
		}
	}
}

//==================================================================

/*
=================
R_SetParent
=================
*/
static void R_SetParent(mnode_t* node, mnode_t* parent) {
	//  set parent
	node->parent = parent;

	// handle leaf nodes
	if(node->isLeaf) {
		// add node surfaces to bounds
		if(node->nummarksurfaces > 0) {
			int c;
			msurface_t* surf;
			surfaceType_t surfaceType;

			for(c = 0; c < node->nummarksurfaces; c++) {
				surf = s_worldData.surfaces + *(s_worldData.marksurfaces + node->firstmarksurface + c);
				surfaceType = *surf->data;
				if(surfaceType == SF_FACE || surfaceType == SF_GRID || surfaceType == SF_TRIANGLES) {
					AddPointToBounds(surf->cullinfo.bounds[0], node->surfMins, node->surfMaxs);
					AddPointToBounds(surf->cullinfo.bounds[1], node->surfMins, node->surfMaxs);
				}
			}
		}

		// go back
		return;
	}

	// recurse to child nodes
	R_SetParent(node->children[0], node);
	R_SetParent(node->children[1], node);

	// surface bounds
	AddPointToBounds(node->children[0]->surfMins, node->surfMins, node->surfMaxs);
	AddPointToBounds(node->children[0]->surfMaxs, node->surfMins, node->surfMaxs);
	AddPointToBounds(node->children[1]->surfMins, node->surfMins, node->surfMaxs);
	AddPointToBounds(node->children[1]->surfMaxs, node->surfMins, node->surfMaxs);
}

/*
=================
R_LoadNodesAndLeafs
=================
*/
static void R_LoadNodesAndLeafs(lump_t* nodeLump, lump_t* leafLump) {
	int i, j, p;
	dnode_t* in;
	dleaf_t* inLeaf;
	mnode_t* out;
	int numNodes, numLeafs;

	in = (void*)(fileBase + nodeLump->fileofs);
	if(nodeLump->filelen % sizeof(dnode_t) || leafLump->filelen % sizeof(dleaf_t)) {
		ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);
	}
	numNodes = nodeLump->filelen / sizeof(dnode_t);
	numLeafs = leafLump->filelen / sizeof(dleaf_t);

	out = ri.Hunk_Alloc((numNodes + numLeafs) * sizeof(*out), h_low);

	s_worldData.nodes = out;
	s_worldData.numnodes = numNodes + numLeafs;
	s_worldData.numDecisionNodes = numNodes;

	// load nodes
	for(i = 0; i < numNodes; i++, in++, out++) {
		for(j = 0; j < 3; j++) {
			out->mins[j] = LittleLong(in->mins[j]);
			out->maxs[j] = LittleLong(in->maxs[j]);
		}

		// surface bounds
		VectorCopy(out->mins, out->surfMins);
		VectorCopy(out->maxs, out->surfMaxs);

		p = LittleLong(in->planeNum);
		out->plane = s_worldData.planes + p;

		out->contents = CONTENTS_NODE;  // differentiate from leafs
		out->isLeaf = false;            // differentiate from leafs

		for(j = 0; j < 2; j++) {
			p = LittleLong(in->children[j]);
			if(p >= 0)
				out->children[j] = s_worldData.nodes + p;
			else
				out->children[j] = s_worldData.nodes + numNodes + (-1 - p);
		}
	}

	// load leafs
	inLeaf = (void*)(fileBase + leafLump->fileofs);
	for(i = 0; i < numLeafs; i++, inLeaf++, out++) {
		for(j = 0; j < 3; j++) {
			out->mins[j] = LittleLong(inLeaf->mins[j]);
			out->maxs[j] = LittleLong(inLeaf->maxs[j]);
		}

		// surface bounds
		ClearBounds(out->surfMins, out->surfMaxs);

		out->isLeaf = true;

		out->cluster = LittleLong(inLeaf->cluster);
		out->area = LittleLong(inLeaf->area);

		if(out->cluster >= s_worldData.numClusters) {
			s_worldData.numClusters = out->cluster + 1;
		}

		out->firstmarksurface = LittleLong(inLeaf->firstLeafSurface);
		out->nummarksurfaces = LittleLong(inLeaf->numLeafSurfaces);
	}

	// chain descendants
	R_SetParent(s_worldData.nodes, NULL);

	for(i = numNodes, out = s_worldData.nodes + numNodes; i < s_worldData.numnodes; i++, out++) {
		out->hasSkySurface = false;
		for(j = 0; j < out->nummarksurfaces; j++) {
			msurface_t* surf = s_worldData.surfaces + s_worldData.marksurfaces[out->firstmarksurface + j];
			if(surf->shader && surf->shader->isSky) {
				out->hasSkySurface = true;
				break;
			}
		}
	}
}

//=============================================================================

/*
=================
R_LoadShaders
=================
*/
static void R_LoadShaders(lump_t* l) {
	int i, count;
	dshader_t *in, *out;

	in = (void*)(fileBase + l->fileofs);
	if(l->filelen % sizeof(*in)) ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);
	count = l->filelen / sizeof(*in);
	out = ri.Hunk_Alloc(count * sizeof(*out), h_low);

	s_worldData.shaders = out;
	s_worldData.numShaders = count;

	Com_Memcpy(out, in, count * sizeof(*out));

	for(i = 0; i < count; i++) {
		out[i].surfaceFlags = LittleLong(out[i].surfaceFlags);
		out[i].contentFlags = LittleLong(out[i].contentFlags);
	}
}

/*
=================
R_LoadMarksurfaces
=================
*/
static void R_LoadMarksurfaces(lump_t* l) {
	int i, j, count;
	int* in;
	int* out;

	in = (void*)(fileBase + l->fileofs);
	if(l->filelen % sizeof(*in)) ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);
	count = l->filelen / sizeof(*in);
	out = ri.Hunk_Alloc(count * sizeof(*out), h_low);

	s_worldData.marksurfaces = out;
	s_worldData.nummarksurfaces = count;

	for(i = 0; i < count; i++) {
		j = LittleLong(in[i]);
		out[i] = j;
	}
}

/*
=================
R_LoadPlanes
=================
*/
static void R_LoadPlanes(lump_t* l) {
	int i, j;
	cplane_t* out;
	dplane_t* in;
	int count;
	int bits;

	in = (void*)(fileBase + l->fileofs);
	if(l->filelen % sizeof(*in)) ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);
	count = l->filelen / sizeof(*in);
	out = ri.Hunk_Alloc(count * 2 * sizeof(*out), h_low);

	s_worldData.planes = out;
	s_worldData.numplanes = count;

	for(i = 0; i < count; i++, in++, out++) {
		bits = 0;
		for(j = 0; j < 3; j++) {
			out->normal[j] = LittleFloat(in->normal[j]);
			if(out->normal[j] < 0) {
				bits |= 1 << j;
			}
		}

		out->dist = LittleFloat(in->dist);
		out->type = PlaneTypeForNormal(out->normal);
		out->signbits = bits;
	}
}

/*
=================
R_LoadFogs

=================
*/
static void R_LoadFogs(lump_t* l, lump_t* brushesLump, lump_t* sidesLump) {
	int i;
	fog_t* out;
	dfog_t* fogs;
	dbrush_t *brushes, *brush;
	dbrushside_t* sides;
	int count, brushesCount, sidesCount;
	int sideNum;
	int planeNum;
	shader_t* shader;
	float d;
	int firstSide;

	fogs = (void*)(fileBase + l->fileofs);
	if(l->filelen % sizeof(*fogs)) {
		ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);
	}
	count = l->filelen / sizeof(*fogs);

	// create fog strucutres for them
	s_worldData.numfogs = count + 1;
	s_worldData.fogs = ri.Hunk_Alloc(s_worldData.numfogs * sizeof(*out), h_low);
	out = s_worldData.fogs + 1;

	if(!count) {
		return;
	}

	brushes = (void*)(fileBase + brushesLump->fileofs);
	if(brushesLump->filelen % sizeof(*brushes)) {
		ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);
	}
	brushesCount = brushesLump->filelen / sizeof(*brushes);

	sides = (void*)(fileBase + sidesLump->fileofs);
	if(sidesLump->filelen % sizeof(*sides)) {
		ri.Error(ERR_DROP, "LoadMap: funny lump size in %s", s_worldData.name);
	}
	sidesCount = sidesLump->filelen / sizeof(*sides);

	for(i = 0; i < count; i++, fogs++) {
		out->originalBrushNumber = LittleLong(fogs->brushNum);

		if((unsigned)out->originalBrushNumber >= brushesCount) {
			ri.Error(ERR_DROP, "fog brushNumber out of range");
		}
		brush = brushes + out->originalBrushNumber;

		firstSide = LittleLong(brush->firstSide);

		if((unsigned)firstSide > sidesCount - 6) {
			ri.Error(ERR_DROP, "fog brush sideNumber out of range");
		}

		// brushes are always sorted with the axial sides first
		sideNum = firstSide + 0;
		planeNum = LittleLong(sides[sideNum].planeNum);
		out->bounds[0][0] = -s_worldData.planes[planeNum].dist;

		sideNum = firstSide + 1;
		planeNum = LittleLong(sides[sideNum].planeNum);
		out->bounds[1][0] = s_worldData.planes[planeNum].dist;

		sideNum = firstSide + 2;
		planeNum = LittleLong(sides[sideNum].planeNum);
		out->bounds[0][1] = -s_worldData.planes[planeNum].dist;

		sideNum = firstSide + 3;
		planeNum = LittleLong(sides[sideNum].planeNum);
		out->bounds[1][1] = s_worldData.planes[planeNum].dist;

		sideNum = firstSide + 4;
		planeNum = LittleLong(sides[sideNum].planeNum);
		out->bounds[0][2] = -s_worldData.planes[planeNum].dist;

		sideNum = firstSide + 5;
		planeNum = LittleLong(sides[sideNum].planeNum);
		out->bounds[1][2] = s_worldData.planes[planeNum].dist;

		// get information from the shader for fog parameters
		shader = R_FindShader(fogs->shader, LIGHTMAP_NONE, true);

		out->parms = shader->fogParms;

		out->colorInt = ColorBytes4(shader->fogParms.color[0], shader->fogParms.color[1], shader->fogParms.color[2], 1.0);

		d = shader->fogParms.depthForOpaque < 1 ? 1 : shader->fogParms.depthForOpaque;
		out->tcScale = 1.0f / (d * 8);

		// set the gradient vector
		sideNum = LittleLong(fogs->visibleSide);

		if(sideNum == -1) {
			out->hasSurface = false;
		} else {
			out->hasSurface = true;
			planeNum = LittleLong(sides[firstSide + sideNum].planeNum);
			VectorSubtract(vec3_origin, s_worldData.planes[planeNum].normal, out->surface);
			out->surface[3] = -s_worldData.planes[planeNum].dist;
		}

		out++;
	}
}

/*
================
R_LoadEntities
================
*/
void R_LoadEntities(lump_t* l) {
	char *p, *token, *s;
	char keyname[MAX_TOKEN_CHARS];
	char value[MAX_TOKEN_CHARS];
	world_t* w;

	w = &s_worldData;

	p = (char*)(fileBase + l->fileofs);

	// store for reference by the cgame
	w->entityString = ri.Hunk_Alloc(l->filelen + 1, h_low);
	strcpy(w->entityString, p);
	w->entityParsePoint = w->entityString;

	token = COM_ParseExt(&p, true);
	if(!*token || *token != '{') {
		return;
	}

	// only parse the world spawn
	while(1) {
		// parse key
		token = COM_ParseExt(&p, true);

		if(!*token || *token == '}') {
			break;
		}
		Q_strncpyz(keyname, token, sizeof(keyname));

		// parse value
		token = COM_ParseExt(&p, true);

		if(!*token || *token == '}') {
			break;
		}
		Q_strncpyz(value, token, sizeof(value));

		// check for remapping of shaders
		s = "remapshader";
		if(!Q_strncmp(keyname, s, strlen(s))) {
			s = strchr(value, ';');
			if(!s) {
				ri.Printf(PRINT_WARNING, "WARNING: no semi colon in shaderremap '%s'\n", value);
				break;
			}
			*s++ = 0;
			R_RemapShader(value, s, "0");
			continue;
		}
	}
}

/*
=================
R_GetEntityToken
=================
*/
bool R_GetEntityToken(char* buffer, int size) {
	const char* s;

	s = COM_Parse(&s_worldData.entityParsePoint);
	Q_strncpyz(buffer, s, size);
	if(!s_worldData.entityParsePoint && !s[0]) {
		s_worldData.entityParsePoint = s_worldData.entityString;
		return false;
	} else {
		return true;
	}
}

#ifndef MAX_SPAWN_VARS
#define MAX_SPAWN_VARS 64
#endif

// derived from G_ParseSpawnVars() in g_spawn.c
bool R_ParseSpawnVars(char* spawnVarChars, int maxSpawnVarChars, int* numSpawnVars, char* spawnVars[MAX_SPAWN_VARS][2]) {
	char keyname[MAX_TOKEN_CHARS];
	char com_token[MAX_TOKEN_CHARS];
	int numSpawnVarChars = 0;

	*numSpawnVars = 0;

	// parse the opening brace
	if(!R_GetEntityToken(com_token, sizeof(com_token))) {
		// end of spawn string
		return false;
	}
	if(com_token[0] != '{') {
		ri.Printf(PRINT_ALL, "R_ParseSpawnVars: found %s when expecting {\n", com_token);
		return false;
	}

	// go through all the key / value pairs
	while(1) {
		int keyLength, tokenLength;

		// parse key
		if(!R_GetEntityToken(keyname, sizeof(keyname))) {
			ri.Printf(PRINT_ALL, "R_ParseSpawnVars: EOF without closing brace\n");
			return false;
		}

		if(keyname[0] == '}') {
			break;
		}

		// parse value
		if(!R_GetEntityToken(com_token, sizeof(com_token))) {
			ri.Printf(PRINT_ALL, "R_ParseSpawnVars: EOF without closing brace\n");
			return false;
		}

		if(com_token[0] == '}') {
			ri.Printf(PRINT_ALL, "R_ParseSpawnVars: closing brace without data\n");
			return false;
		}

		if(*numSpawnVars == MAX_SPAWN_VARS) {
			ri.Printf(PRINT_ALL, "R_ParseSpawnVars: MAX_SPAWN_VARS\n");
			return false;
		}

		keyLength = strlen(keyname) + 1;
		tokenLength = strlen(com_token) + 1;

		if(numSpawnVarChars + keyLength + tokenLength > maxSpawnVarChars) {
			ri.Printf(PRINT_ALL, "R_ParseSpawnVars: MAX_SPAWN_VAR_CHARS\n");
			return false;
		}

		strcpy(spawnVarChars + numSpawnVarChars, keyname);
		spawnVars[*numSpawnVars][0] = spawnVarChars + numSpawnVarChars;
		numSpawnVarChars += keyLength;

		strcpy(spawnVarChars + numSpawnVarChars, com_token);
		spawnVars[*numSpawnVars][1] = spawnVarChars + numSpawnVarChars;
		numSpawnVarChars += tokenLength;

		(*numSpawnVars)++;
	}

	return true;
}

/*
=================
R_ParseEntityKeys

Читает следующий блок энтити "{ key value ... }" из энтити-лампы.
Возвращает количество ключей, -1 если данные закончились / блок битый.
=================
*/
int R_ParseEntityKeys(char** p, char keys[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME], char values[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME]) {
	const char* token;
	int num = 0;

	token = COM_ParseExt(p, true);
	if(!*token) return -1;
	if(*token != '{') return -1;

	while(1) {
		token = COM_ParseExt(p, true);
		if(!*token || *token == '}') break;
		Q_strncpyz(keys[num < MAX_MAP_ENTITY_KEYS ? num : MAX_MAP_ENTITY_KEYS - 1], token, MAX_MAP_ENTITY_VALUENAME);

		token = COM_ParseExt(p, true);
		if(!*token || *token == '}') break;
		Q_strncpyz(values[num < MAX_MAP_ENTITY_KEYS ? num : MAX_MAP_ENTITY_KEYS - 1], token, MAX_MAP_ENTITY_VALUENAME);

		// лишние ключи читаем до закрывающей скобки, но не храним: блок никогда не рвётся посередине
		if(num < MAX_MAP_ENTITY_KEYS) num++;
	}

	return num;
}

const char* R_EntityValue(int numKeys, char keys[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME], char values[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME], const char* key) {
	int i;

	for(i = 0; i < numKeys; i++) {
		if(!Q_stricmp(keys[i], key)) return values[i];
	}

	return NULL;
}

// ключа нет — вектор остаётся с дефолтом вызывающего кода
static void R_ParseEntityVec3(const char* s, vec3_t out) {
	if(!s) return;
	sscanf(s, "%f %f %f", &out[0], &out[1], &out[2]);
}

static void R_ParseEntityAngles(int numKeys, char keys[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME], char values[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME], vec3_t angles) {
	const char* v;

	VectorClear(angles);
	v = R_EntityValue(numKeys, keys, values, "angles");
	if(v) {
		R_ParseEntityVec3(v, angles);
		return;
	}

	v = R_EntityValue(numKeys, keys, values, "angle");
	if(!v) return;

	// Quake map convention: `angle` is yaw; -1 / -2 are up / down.
	if(atof(v) == -1.0f)
		angles[0] = -90.0f;
	else if(atof(v) == -2.0f)
		angles[0] = 90.0f;
	else
		angles[1] = atof(v);
}

static int R_FindInlineModelHandle(int modelIndex) {
	int i;
	if(modelIndex <= 0 || modelIndex >= s_worldData.numBModels) return 0;
	for(i = 1; i < tr.numModels; i++) {
		model_t* model = tr.models[i];
		if(model && model->type == MOD_BRUSH && model->bmodel == &s_worldData.bmodels[modelIndex]) return model->index;
	}
	return 0;
}

/*
=================
R_GetPortalInteriorPointFromOtherFaces

Find a point on the solid side of a portal face using the other visible faces
of the inline brush model. Portal/caulk-only models may not expose those faces;
in that case the caller falls back to the BSP submodel bounds center.
=================
*/
static bool R_GetPortalInteriorPointFromOtherFaces(const bmodel_t* bmodel, int excludedSurface, vec3_t point) {
	float totalArea = 0.0f;
	int i;

	VectorClear(point);
	for(i = 0; i < bmodel->numSurfaces; i++) {
		msurface_t* surf;
		srfBspSurface_t* bsp;
		int j;

		if(i == excludedSurface) continue;
		surf = &s_worldData.surfaces[bmodel->firstSurface + i];
		if(!surf->shader || surf->shader->isPortal || !surf->data) continue;
		if(!(*(surf->data) == SF_FACE || *(surf->data) == SF_GRID || *(surf->data) == SF_TRIANGLES)) continue;

		bsp = (srfBspSurface_t*)surf->data;
		if(!bsp->indexes || bsp->numIndexes < 3) continue;

		// Use area-weighted triangle centers so tessellation density cannot
		// pull the interior reference toward one particularly subdivided face.
		for(j = 0; j + 2 < bsp->numIndexes; j += 3) {
			vec3_t edge1, edge2, cross, triCenter;
			int i0 = bsp->indexes[j + 0];
			int i1 = bsp->indexes[j + 1];
			int i2 = bsp->indexes[j + 2];
			float area;

			if(i0 < 0 || i1 < 0 || i2 < 0 || i0 >= bsp->numVerts || i1 >= bsp->numVerts || i2 >= bsp->numVerts) continue;
			VectorSubtract(bsp->verts[i1].xyz, bsp->verts[i0].xyz, edge1);
			VectorSubtract(bsp->verts[i2].xyz, bsp->verts[i0].xyz, edge2);
			CrossProduct(edge1, edge2, cross);
			area = VectorLength(cross) * 0.5f;
			if(area <= 0.000001f) continue;

			VectorAdd(bsp->verts[i0].xyz, bsp->verts[i1].xyz, triCenter);
			VectorAdd(triCenter, bsp->verts[i2].xyz, triCenter);
			VectorScale(triCenter, 1.0f / 3.0f, triCenter);
			VectorMA(point, area, triCenter, point);
			totalArea += area;
		}
	}

	if(totalArea <= 0.000001f) return false;
	VectorScale(point, 1.0f / totalArea, point);
	return true;
}

static bool R_GetPortalFaceForModel(int modelIndex, portalInfo_t* portal) {
	bmodel_t* bmodel;
	int i;
	vec3_t boundsCenter;

	if(modelIndex <= 0 || modelIndex >= s_worldData.numBModels) return false;
	bmodel = &s_worldData.bmodels[modelIndex];

	// The dmodel bounds include the complete inline brush extent, including
	// sides compiled with caulk/nodraw and therefore absent from draw surfaces.
	// This is essential for thin portal brushes: the portal face may be the
	// only rendered face, in which case averaging rendered vertices puts the
	// supposed brush center exactly on the portal plane (and yields distance 0).
	VectorAdd(bmodel->bounds[0], bmodel->bounds[1], boundsCenter);
	VectorScale(boundsCenter, 0.5f, boundsCenter);

	for(i = 0; i < bmodel->numSurfaces; i++) {
		msurface_t* surf = &s_worldData.surfaces[bmodel->firstSurface + i];
		vec3_t faceCenter, planeNormal, faceToBrush, otherFacesCenter;
		float normalLength, side;
		bool hasOtherFacesCenter;
		int j;

		if(!surf->shader || !surf->shader->isPortal) continue;
		if(!(surf->cullinfo.type & CULLINFO_PLANE)) continue;
		normalLength = VectorLength(surf->cullinfo.plane.normal);
		if(normalLength <= 0.0001f) continue;
		VectorScale(surf->cullinfo.plane.normal, 1.0f / normalLength, planeNormal);

		// Use the actual face vertices for the aperture center, not the center
		// of its axis-aligned bounding box (which can be offset on rotated faces).
		if(surf->data && (*(surf->data) == SF_FACE || *(surf->data) == SF_GRID || *(surf->data) == SF_TRIANGLES)) {
			srfBspSurface_t* bsp = (srfBspSurface_t*)surf->data;
			float totalArea = 0.0f;

			if(bsp->numVerts <= 0) continue;
			VectorClear(faceCenter);

			// Area-weighted triangle centroid is the actual center of the planar
			// portal face even when its BSP vertices are not evenly distributed.
			for(j = 0; bsp->indexes && j + 2 < bsp->numIndexes; j += 3) {
				vec3_t edge1, edge2, cross, triCenter;
				int i0 = bsp->indexes[j + 0];
				int i1 = bsp->indexes[j + 1];
				int i2 = bsp->indexes[j + 2];
				float area;

				if(i0 < 0 || i1 < 0 || i2 < 0 || i0 >= bsp->numVerts || i1 >= bsp->numVerts || i2 >= bsp->numVerts) continue;
				VectorSubtract(bsp->verts[i1].xyz, bsp->verts[i0].xyz, edge1);
				VectorSubtract(bsp->verts[i2].xyz, bsp->verts[i0].xyz, edge2);
				CrossProduct(edge1, edge2, cross);
				area = VectorLength(cross) * 0.5f;
				if(area <= 0.000001f) continue;

				VectorAdd(bsp->verts[i0].xyz, bsp->verts[i1].xyz, triCenter);
				VectorAdd(triCenter, bsp->verts[i2].xyz, triCenter);
				VectorScale(triCenter, 1.0f / 3.0f, triCenter);
				VectorMA(faceCenter, area, triCenter, faceCenter);
				totalArea += area;
			}

			if(totalArea > 0.000001f) {
				VectorScale(faceCenter, 1.0f / totalArea, faceCenter);
			} else {
				for(j = 0; j < bsp->numVerts; j++) VectorAdd(faceCenter, bsp->verts[j].xyz, faceCenter);
				VectorScale(faceCenter, 1.0f / (float)bsp->numVerts, faceCenter);
			}
		} else {
			faceCenter[0] = (surf->cullinfo.bounds[0][0] + surf->cullinfo.bounds[1][0]) * 0.5f;
			faceCenter[1] = (surf->cullinfo.bounds[0][1] + surf->cullinfo.bounds[1][1]) * 0.5f;
			faceCenter[2] = (surf->cullinfo.bounds[0][2] + surf->cullinfo.bounds[1][2]) * 0.5f;
		}

		// Snap the centroid back to the exact BSP face plane to remove vertex
		// averaging error before using it as the portal transform origin.
		{
			float planeDist = surf->cullinfo.plane.dist / normalLength;
			float offPlane = DotProduct(faceCenter, planeNormal) - planeDist;
			VectorMA(faceCenter, -offPlane, planeNormal, faceCenter);
		}

		// Prefer a witness from the other actual brush faces when available.
		// If the map compiler omitted those faces (for example, they use caulk),
		// use the full dmodel bounds center instead. Do not average portal-face
		// vertices into this point: for a portal-only draw model that collapses
		// the center onto the very plane whose side we are trying to determine.
		hasOtherFacesCenter = R_GetPortalInteriorPointFromOtherFaces(bmodel, i, otherFacesCenter);
		if(hasOtherFacesCenter)
			VectorSubtract(otherFacesCenter, faceCenter, faceToBrush);
		else
			VectorSubtract(boundsCenter, faceCenter, faceToBrush);
		side = DotProduct(faceToBrush, planeNormal);

		// The other-face witness can be ambiguous for multi-brush models. Fall
		// back to the bounds center if that provides a clear side of the plane.
		if(fabs(side) <= 0.01f) {
			VectorSubtract(boundsCenter, faceCenter, faceToBrush);
			side = DotProduct(faceToBrush, planeNormal);
		}
		if(fabs(side) <= 0.01f) {
			ri.Printf(PRINT_WARNING, "portal face in brush model *%d has ambiguous inward side (signed center distance %.3f); ignored\n", modelIndex, side);
			continue;
		}

		// localNormal points into the brush, from the portal face toward the
		// interior witness selected above.
		if(side < 0.0f)
			VectorScale(planeNormal, -1.0f, portal->localNormal);
		else
			VectorCopy(planeNormal, portal->localNormal);
		VectorCopy(faceCenter, portal->localOrigin);
		return true;
	}

	return false;
}

/*
=================
R_LoadMapEntitySystems

Загружаем renderer-owned entity systems из entity lump.

  misc_skybox — 3D-скайбокс: "origin" "x y z", "scale" "n"
  func_sky    — каждый brush из model "*N" задаёт область, поверхности которой
                получают isSky и рисуются только в проходе 3D-неба
  light       — рантайм-источники освещения динамических энтити
=================
*/
void R_LoadMapEntitySystems(void) {
	world_t* w;
	char* p;
	static char keys[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME];
	static char values[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME];
	int numKeys, i, pass;
	int numSkyAreas, numPortals;
	int numLights;

	w = &s_worldData;

	p = w->entityString;
	if(!p) return;

	numSkyAreas = 0;
	numPortals = 0;
	numLights = 0;
	w->numPortals = 0;
	w->portals = NULL;
	w->numSkyAreas = 0;
	w->skyAreas = NULL;

	w->hasSkybox = false;
	w->skyboxScale = 16.0f;
	VectorClear(w->skyboxOrigin);

	w->numLightEnts = 0;
	w->lightEnts = NULL;


	for(pass = 0; pass < 2; pass++) {
		p = w->entityString;

		if(pass == 1) {
			if(numSkyAreas > 0) w->skyAreas = ri.Hunk_Alloc(numSkyAreas * sizeof(skyArea_t), h_low);
			if(numPortals > 0) w->portals = ri.Hunk_Alloc(numPortals * sizeof(portalInfo_t), h_low);
			// таблица light-энтити для рантайм-освещения динамических моделей
			if(numLights > 0) w->lightEnts = ri.Hunk_Alloc(numLights * sizeof(lightEnt_t), h_low);
		}

		while((numKeys = R_ParseEntityKeys(&p, keys, values)) >= 0) {
			const char* classname;
			const char* v;

			classname = R_EntityValue(numKeys, keys, values, "classname");
			if(!classname) continue;

			if(!Q_stricmp(classname, "worldspawn")) continue;

			if(!Q_stricmp(classname, "misc_skybox")) {
				float scale = 16.0f;

				if(!w->hasSkybox) {
					R_ParseEntityVec3(R_EntityValue(numKeys, keys, values, "origin"), w->skyboxOrigin);
					v = R_EntityValue(numKeys, keys, values, "scale");
					if(v) scale = atof(v);
					w->skyboxScale = scale > 0.0f ? scale : 16.0f;
					w->hasSkybox = true;
					ri.Printf(PRINT_ALL, "...3D skybox at %.0f %.0f %.0f, scale %.4f\n", w->skyboxOrigin[0], w->skyboxOrigin[1], w->skyboxOrigin[2], w->skyboxScale);
				}
				continue;
			}

			if(!Q_stricmp(classname, "light") || !Q_stricmp(classname, "lightJunior")) {
				// Runtime light entities. Keep Q3Map2's photon value and color
				// normalization: `_light` takes precedence over `light`, `scale`
				// multiplies the photons, and `_color` takes precedence over `color`.
				if(pass == 0) {
					numLights++;
				} else if(w->numLightEnts < numLights && w->numLightEnts < MAX_MAP_LIGHT_ENTS) {
					lightEnt_t* le = &w->lightEnts[w->numLightEnts];
					const char* originValue = R_EntityValue(numKeys, keys, values, "origin");
					const char* lightValue;
					const char* scaleValue;
					const char* colorValue;
					float maxColor;
					float lightScale;

					if(!originValue) continue;  // без позиции источник бесполезен

					R_ParseEntityVec3(originValue, le->origin);

					lightValue = R_EntityValue(numKeys, keys, values, "_light");
					le->brightness = lightValue ? atof(lightValue) : 0.0f;
					if(le->brightness == 0.0f) {
						lightValue = R_EntityValue(numKeys, keys, values, "light");
						le->brightness = lightValue ? atof(lightValue) : 0.0f;
					}
					if(le->brightness == 0.0f) le->brightness = 300.0f;

					scaleValue = R_EntityValue(numKeys, keys, values, "scale");
					lightScale = scaleValue ? atof(scaleValue) : 1.0f;
					if(lightScale == 0.0f) lightScale = 1.0f;
					le->brightness *= lightScale;

					colorValue = R_EntityValue(numKeys, keys, values, "_color");
					if(!colorValue) colorValue = R_EntityValue(numKeys, keys, values, "color");
					if(colorValue) {
						sscanf(colorValue, "%f %f %f", &le->color[0], &le->color[1], &le->color[2]);
						// цвет может быть задан в 0-255 — приводим к 0-1
						if(le->color[0] > 1.0f || le->color[1] > 1.0f || le->color[2] > 1.0f) {
							le->color[0] /= 255.0f;
							le->color[1] /= 255.0f;
							le->color[2] /= 255.0f;
						}
						// нормализуем по максимальной компоненте: оттенок сохраняется,
						// яркость несёт ключ "light"
						maxColor = MAX(MAX(le->color[0], le->color[1]), le->color[2]);
						if(maxColor > 0.0f) {
							VectorScale(le->color, 1.0f / maxColor, le->color);
						} else {
							VectorSet(le->color, 1.0f, 1.0f, 1.0f);
						}
					} else {
						VectorSet(le->color, 1.0f, 1.0f, 1.0f);
					}

					w->numLightEnts++;
				}
				continue;
			}

			if(pass == 0) {
				// первый проход — подсчёт ёмкости массивов для Hunk_Alloc
				if(!Q_stricmp(classname, "func_sky")) {
					const char* modelValue = R_EntityValue(numKeys, keys, values, "model");
					int modelIndex = (modelValue && modelValue[0] == '*') ? atoi(modelValue + 1) : 0;
					int brushRegions = (modelIndex > 0 && modelIndex < w->numBModels) ? w->bmodels[modelIndex].numBrushes : 0;
					numSkyAreas += brushRegions > 0 ? brushRegions : 1;
				} else if(!Q_stricmp(classname, "func_portal_in") || !Q_stricmp(classname, "func_portal_out") || !Q_stricmp(classname, "func_portal_mirror")) {
					numPortals++;
				}
				continue;
			}

			if(!Q_stricmp(classname, "func_sky") && w->numSkyAreas < numSkyAreas) {
				int modelIndex, brushIndex, addedRegions = 0;
				bmodel_t* skyModel;

				v = R_EntityValue(numKeys, keys, values, "model");
				modelIndex = (v && v[0] == '*') ? atoi(v + 1) : 0;
				if(modelIndex <= 0 || modelIndex >= w->numBModels) {
					ri.Printf(PRINT_WARNING, "WARNING: func_sky with bad or missing model key, ignored\n");
					continue;
				}

				skyModel = &w->bmodels[modelIndex];

				// Каждый collision brush func_sky — отдельная область. Промежутки
				// между разнесёнными brush не заполняются общей AABB модели.
				for(brushIndex = 0; skyModel->brushBounds && brushIndex < skyModel->numBrushes && w->numSkyAreas < numSkyAreas; brushIndex++) {
					int axis;
					bool valid = true;
					for(axis = 0; axis < 3; axis++) {
						if(skyModel->brushBounds[brushIndex][0][axis] > skyModel->brushBounds[brushIndex][1][axis]) {
							valid = false;
							break;
						}
					}
					if(!valid) continue;

					{
						skyArea_t* area = &w->skyAreas[w->numSkyAreas++];
						VectorCopy(skyModel->brushBounds[brushIndex][0], area->bounds[0]);
						VectorCopy(skyModel->brushBounds[brushIndex][1], area->bounds[1]);
						addedRegions++;
					}
				}

				// Если brush bounds отсутствуют, используем границы inline-модели.
				if(addedRegions == 0 && w->numSkyAreas < numSkyAreas) {
					skyArea_t* area = &w->skyAreas[w->numSkyAreas++];
					VectorCopy(skyModel->bounds[0], area->bounds[0]);
					VectorCopy(skyModel->bounds[1], area->bounds[1]);
				}
			} else if((!Q_stricmp(classname, "func_portal_in") || !Q_stricmp(classname, "func_portal_out") || !Q_stricmp(classname, "func_portal_mirror")) && w->numPortals < numPortals) {
				portalInfo_t* portal = &w->portals[w->numPortals];
				int modelIndex;
				const char* modelValue;
				bool isReflected = !Q_stricmp(classname, "func_portal_mirror");
				bool isInput = !Q_stricmp(classname, "func_portal_in") || isReflected;

				memset(portal, 0, sizeof(*portal));
				portal->isInput = isInput;
				portal->isReflected = isReflected;
				portal->targetIndex = -1;
				modelValue = R_EntityValue(numKeys, keys, values, "model");
				modelIndex = (modelValue && modelValue[0] == '*') ? atoi(modelValue + 1) : 0;
				portal->modelIndex = modelIndex;
				portal->modelHandle = R_FindInlineModelHandle(modelIndex);
				R_ParseEntityVec3(R_EntityValue(numKeys, keys, values, "origin"), portal->origin);
				R_ParseEntityAngles(numKeys, keys, values, portal->angles);

				if(!isReflected) {
					v = R_EntityValue(numKeys, keys, values, "targetname");
					if(v) Q_strncpyz(portal->targetName, v, sizeof(portal->targetName));
					v = R_EntityValue(numKeys, keys, values, "target");
					if(v) Q_strncpyz(portal->target, v, sizeof(portal->target));
				}

				if(!portal->modelHandle || !R_GetPortalFaceForModel(modelIndex, portal)) {
					ri.Printf(PRINT_WARNING, "%s with model '%s' has no brush model or no planar 'portal' face; ignored\n", classname, modelValue ? modelValue : "(missing)");
					continue;
				}

				w->numPortals++;
			}
		}

		// сброс счётчиков заполнения перед вторым проходом
		if(pass == 0) {
			w->numSkyAreas = 0;
			w->numPortals = 0;
			w->numLightEnts = 0;
		}
	}

	// Resolve each ordinary input endpoint to the named output endpoint. Mirror
	// endpoints are self-contained: their destination is the same face with its
	// normal reversed, so they do not need a func_portal_out.
	for(i = 0; i < w->numPortals; i++) {
		portalInfo_t* in = &w->portals[i];
		int j;
		if(!in->isInput || in->isReflected || !in->target[0]) continue;
		for(j = 0; j < w->numPortals; j++) {
			portalInfo_t* out = &w->portals[j];
			if(!out->isInput && out->targetName[0] && !Q_stricmp(in->target, out->targetName)) {
				in->targetIndex = j;
				break;
			}
		}
		if(in->targetIndex < 0) ri.Printf(PRINT_WARNING, "func_portal_in target '%s' has no matching func_portal_out targetname\n", in->target);
	}

	if(numLights > w->numLightEnts) {
		ri.Printf(PRINT_WARNING, "WARNING: %d light entities exceed MAX_MAP_LIGHT_ENTS (%d), the rest ignored\n", numLights - w->numLightEnts, MAX_MAP_LIGHT_ENTS);
	}

	if(w->numLightEnts) {
		ri.Printf(PRINT_ALL, "...%d runtime light entities loaded\n", w->numLightEnts);
	}

	if(w->numSkyAreas || w->numPortals) {
		ri.Printf(PRINT_ALL, "...loaded %d sky areas, %d portal endpoints\n", w->numSkyAreas, w->numPortals);
	}
}

/*
=================
R_PointInSkyArea

Проверяет, находится ли точка внутри одной из отдельных brush-областей
func_sky. Разнесённые brush не объединяются общей AABB.
=================
*/
bool R_PointInSkyArea(const world_t* world, const vec3_t point) {
	int i, axis;
	if(!world || !point || !world->skyAreas) return false;
	for(i = 0; i < world->numSkyAreas; i++) {
		const skyArea_t* area = &world->skyAreas[i];
		for(axis = 0; axis < 3; axis++) {
			if(point[axis] < area->bounds[0][axis] || point[axis] > area->bounds[1][axis]) break;
		}
		if(axis == 3) return true;
	}
	return false;
}

/*
=================
R_TriangleBoxOverlapAxis

Separating-axis test for one axis of a triangle against an AABB. The triangle
vertices are already translated so the box center is at the origin.
=================
*/
static bool R_TriangleBoxOverlapAxis(const vec3_t axis, const vec3_t v0, const vec3_t v1, const vec3_t v2, const vec3_t halfSize) {
	float p0, p1, p2, minProjection, maxProjection;
	float radius, axisLengthSquared;

	axisLengthSquared = DotProduct(axis, axis);
	if(axisLengthSquared <= 1.0e-12f) return true;  // параллельные/нулевые оси не разделяют фигуры

	p0 = DotProduct(v0, axis);
	p1 = DotProduct(v1, axis);
	p2 = DotProduct(v2, axis);
	minProjection = MIN(p0, MIN(p1, p2));
	maxProjection = MAX(p0, MAX(p1, p2));

	radius = halfSize[0] * (float)fabs(axis[0]) + halfSize[1] * (float)fabs(axis[1]) + halfSize[2] * (float)fabs(axis[2]);
	// Маленький допуск сохраняет касающиеся границы поверхности и объёма.
	radius += 0.01f * (float)sqrt(axisLengthSquared);

	return !(minProjection > radius || maxProjection < -radius);
}

/*
=================
R_TriangleIntersectsSkyBounds

Exact triangle-vs-AABB overlap using the 13 separating axes: 3 box axes,
triangle normal, and 9 edge/box-axis cross products.
=================
*/
static bool R_TriangleIntersectsSkyBounds(const vec3_t a, const vec3_t b, const vec3_t c, const vec3_t bounds[2]) {
	vec3_t center, halfSize, v0, v1, v2;
	vec3_t edges[3], axis, boxAxis;
	int i, j;

	for(i = 0; i < 3; i++) {
		center[i] = (bounds[0][i] + bounds[1][i]) * 0.5f;
		halfSize[i] = (bounds[1][i] - bounds[0][i]) * 0.5f;
		v0[i] = a[i] - center[i];
		v1[i] = b[i] - center[i];
		v2[i] = c[i] - center[i];
	}

	// 3 координатные оси AABB.
	for(i = 0; i < 3; i++) {
		float minValue = MIN(v0[i], MIN(v1[i], v2[i]));
		float maxValue = MAX(v0[i], MAX(v1[i], v2[i]));
		if(minValue > halfSize[i] + 0.01f || maxValue < -halfSize[i] - 0.01f) return false;
	}

	VectorSubtract(v1, v0, edges[0]);
	VectorSubtract(v2, v1, edges[1]);
	VectorSubtract(v0, v2, edges[2]);

	// 9 осей: каждое ребро треугольника x каждая ось AABB.
	for(i = 0; i < 3; i++) {
		for(j = 0; j < 3; j++) {
			VectorClear(boxAxis);
			boxAxis[j] = 1.0f;
			CrossProduct(edges[i], boxAxis, axis);
			if(!R_TriangleBoxOverlapAxis(axis, v0, v1, v2, halfSize)) return false;
		}
	}

	// Нормаль плоскости треугольника.
	CrossProduct(edges[0], edges[1], axis);
	if(!R_TriangleBoxOverlapAxis(axis, v0, v1, v2, halfSize)) return false;

	return true;
}

/*
=================
R_SurfaceIntersectsSkyBounds

Returns true when any actual triangle of the BSP surface intersects a sky
brush. It deliberately does not rely only on surface AABB overlap.
=================
*/
static bool R_SurfaceIntersectsSkyBounds(const srfBspSurface_t* bsp, const vec3_t surfaceBounds[2], const vec3_t skyBounds[2]) {
	int i;
	bool testedTriangle = false;

	if(bsp && bsp->verts && bsp->indexes && bsp->numIndexes >= 3) {
		for(i = 0; i + 2 < bsp->numIndexes; i += 3) {
			int i0 = bsp->indexes[i + 0];
			int i1 = bsp->indexes[i + 1];
			int i2 = bsp->indexes[i + 2];

			if(i0 < 0 || i1 < 0 || i2 < 0 || i0 >= bsp->numVerts || i1 >= bsp->numVerts || i2 >= bsp->numVerts) continue;

			testedTriangle = true;
			if(R_TriangleIntersectsSkyBounds(bsp->verts[i0].xyz, bsp->verts[i1].xyz, bsp->verts[i2].xyz, skyBounds)) return true;
		}
	}

	if(testedTriangle) return false;

	// Редкий fallback для поверхностей без пригодных треугольных индексов:
	// используем пересечение их bounds, а не требуем попадания всех вершин.
	for(i = 0; i < 3; i++) {
		if(surfaceBounds[1][i] < skyBounds[0][i] || surfaceBounds[0][i] > skyBounds[1][i]) return false;
	}
	return true;
}

/*
=================
R_AssignSkyFlagsToWorldSurfaces

Поверхности, пересекающие любой brush func_sky, получают isSky. Обычный
проход мира исключает такие поверхности, а проход VPF_SKYBOX3D принимает
только их (плюс shader sky surfaces для sky-портала).
=================
*/
void R_AssignSkyFlagsToWorldSurfaces(void) {
	world_t* w = &s_worldData;
	int i, areaIndex;

	for(i = 0; i < w->numsurfaces; i++) w->surfaces[i].isSky = false;

	for(i = 0; i < w->numWorldSurfaces; i++) {
		msurface_t* surf = &w->surfaces[i];
		surfaceType_t surfaceType;
		srfBspSurface_t* bspSurf;

		if(!surf->data) continue;
		surfaceType = *surf->data;
		if(surfaceType != SF_FACE && surfaceType != SF_GRID && surfaceType != SF_TRIANGLES) continue;

		bspSurf = (srfBspSurface_t*)surf->data;
		if(!bspSurf->verts || bspSurf->numVerts <= 0) continue;

		for(areaIndex = 0; areaIndex < w->numSkyAreas; areaIndex++) {
			if(R_SurfaceIntersectsSkyBounds(bspSurf, surf->cullinfo.bounds, w->skyAreas[areaIndex].bounds)) {
				surf->isSky = true;
				break;
			}
		}
	}
}

void R_CreateBaseCubemap(void) {
	tr.cubemap = ri.Hunk_Alloc(sizeof(*tr.cubemap), h_low);
	memset(tr.cubemap, 0, sizeof(*tr.cubemap));
	cubemap_t* cubemap = tr.cubemap;

	VectorClear(cubemap->origin);
}

void R_AssignCubemapsToWorldSurfaces(void) {
	world_t* w;
	int i;

	w = &s_worldData;

	for(i = 0; i < w->numsurfaces; i++) {
		msurface_t* surf = &w->surfaces[i];

		surf->useCubemap = false;
		surf->cubemapBound = 0.0f;

		if(!R_ShaderRequiresCubemap(surf->shader) && !surf->shader->isWater) continue;

		bool cubemapCorrection = surf->shader->surfaceFlags & SURF_CUBEMAP_WATER;

		if((surf->cullinfo.type & CULLINFO_SPHERE) || (surf->cullinfo.type & CULLINFO_BOX)) {
			surf->useCubemap = R_CubemapForShader(r_cubeReflectionsMaterials->integer || surf->shader->surfaceFlags & SURF_CUBEMAP_WATER);

			if(surf->cullinfo.type & CULLINFO_BOX) {
				vec3_t size;

				VectorSubtract(surf->cullinfo.bounds[1], surf->cullinfo.bounds[0], size);

				surf->cubemapOrigin[0] = (surf->cullinfo.bounds[0][0] + surf->cullinfo.bounds[1][0]) * 0.5f;
				surf->cubemapOrigin[1] = (surf->cullinfo.bounds[0][1] + surf->cullinfo.bounds[1][1]) * 0.5f;
				surf->cubemapOrigin[2] = (surf->cullinfo.bounds[0][2] + surf->cullinfo.bounds[1][2]) * 0.5f;

				if(cubemapCorrection) surf->cubemapBound = (size[0] + size[1]) * 0.16f;
			} else if(surf->cullinfo.type & CULLINFO_SPHERE) {
				VectorCopy(surf->cullinfo.localOrigin, surf->cubemapOrigin);
				if(cubemapCorrection) surf->cubemapBound = surf->cullinfo.radius * 0.32f;
			}
		}
	}
}

/*
=================
R_AssignWaterPlanesToWorldSurfaces

Find flat surfaces marked with the `water` shader keyword. Their plane can be
oriented arbitrarily; the reflection pass transforms it through the current
brush-entity matrix at draw time. Curved water keeps the cubemap fallback.
=================
*/
static void R_AssignWaterPlanesToWorldSurfaces(void) {
	world_t* w = &s_worldData;
	int i, numWater = 0;

	for(i = 0; i < w->numsurfaces; i++) {
		msurface_t* surf = &w->surfaces[i];
		const cullinfo_t* ci = &surf->cullinfo;
		cplane_t plane;
		vec3_t center;
		float normalLength;
		bool planar = false;

		surf->isWaterPlane = false;
		Com_Memset(&surf->waterPlane, 0, sizeof(surf->waterPlane));
		VectorClear(surf->waterCenter);

		if(!surf->shader || !surf->shader->isWater) continue;
		if(!(ci->type & CULLINFO_BOX)) continue;

		if(ci->type & CULLINFO_PLANE) {
			plane = ci->plane;
			planar = true;
		} else if(surf->data && (*(surf->data) == SF_TRIANGLES || *(surf->data) == SF_GRID)) {
			srfBspSurface_t* bsp = (srfBspSurface_t*)surf->data;
			vec4_t p;
			int v;

			if(bsp->numVerts < 3) continue;
			PlaneFromPoints(p, bsp->verts[0].xyz, bsp->verts[1].xyz, bsp->verts[2].xyz);
			VectorCopy(p, plane.normal);
			plane.dist = p[3];
			planar = true;
			for(v = 3; v < bsp->numVerts; v++) {
				if(fabs(DotProduct(bsp->verts[v].xyz, plane.normal) - plane.dist) > 1.0f) {
					planar = false;
					break;
				}
			}
		}

		if(!planar) continue;
		normalLength = VectorNormalize(plane.normal);
		if(normalLength <= 0.0001f) continue;
		plane.dist /= normalLength;
		SetPlaneSignbits(&plane);
		plane.type = PlaneTypeForNormal(plane.normal);

		center[0] = (ci->bounds[0][0] + ci->bounds[1][0]) * 0.5f;
		center[1] = (ci->bounds[0][1] + ci->bounds[1][1]) * 0.5f;
		center[2] = (ci->bounds[0][2] + ci->bounds[1][2]) * 0.5f;
		VectorMA(center, plane.dist - DotProduct(center, plane.normal), plane.normal, surf->waterCenter);

		surf->waterPlane = plane;
		surf->isWaterPlane = true;
		numWater++;
	}

	ri.Printf(PRINT_DEVELOPER, "R_AssignWaterPlanesToWorldSurfaces: %d planar water surfaces\n", numWater);
}

void R_RenderMissingCubemaps(void) {
	int i;
	imgFlags_t flags = IMGFLAG_NO_COMPRESSION | IMGFLAG_CLAMPTOEDGE | IMGFLAG_MIPMAP | IMGFLAG_NOLIGHTSCALE | IMGFLAG_CUBEMAP;

	if(!tr.cubemap->image) {
		tr.cubemap->image = R_CreateImage("*cubeMap", NULL, r_cubeReflectionsResolution->integer, r_cubeReflectionsResolution->integer, IMGTYPE_COLORALPHA, flags, GL_RGBA8);

		for(i = 0; i < 6; i++) {
			RE_ClearScene();
			R_RenderCubemapSide(i, false);
			R_IssuePendingRenderCommands();
			R_InitNextFrame();
		}
	}
}

void R_CalcVertexLightDirs(void) {
	int i, k;
	msurface_t* surface;

	for(k = 0, surface = &s_worldData.surfaces[0]; k < s_worldData.numsurfaces /* s_worldData.numWorldSurfaces */; k++, surface++) {
		srfBspSurface_t* bspSurf = (srfBspSurface_t*)surface->data;

		switch(bspSurf->surfaceType) {
			case SF_FACE:
			case SF_GRID:
			case SF_TRIANGLES:
				for(i = 0; i < bspSurf->numVerts; i++) {
					vec3_t lightDir;
					vec3_t normal;

					R_VaoUnpackNormal(normal, bspSurf->verts[i].normal);
					R_LightDirForPoint(bspSurf->verts[i].xyz, lightDir, normal, &s_worldData);
					R_VaoPackNormal(bspSurf->verts[i].lightdir, lightDir);
				}

				break;

			default: break;
		}
	}
}

/*
=================
R_OcclusionSurfaceBounds

AABB поверхности по её вершинам. cullinfo.bounds годится не для всех типов
(он валиден только при CULLINFO_BOX), поэтому считаем сами — один раз на загрузке.
=================
*/
static bool R_OcclusionSurfaceBounds(const msurface_t* surf, vec3_t bounds[2]) {
	const srfBspSurface_t* bsp;
	int i;

	if(!surf->data) return false;
	if(*surf->data != SF_FACE && *surf->data != SF_GRID && *surf->data != SF_TRIANGLES) return false;

	bsp = (const srfBspSurface_t*)surf->data;
	if(!bsp->verts || bsp->numVerts <= 0) return false;

	ClearBounds(bounds[0], bounds[1]);
	for(i = 0; i < bsp->numVerts; i++) AddPointToBounds(bsp->verts[i].xyz, bounds[0], bounds[1]);
	return true;
}

/*
=================
R_LoadOcclusionSystem

func_occlusion — brush-энтити для Hardware Occlusion Queries. Без ключей и флагов.
Генерировать их не нужно: они уже стоят на карте.

  - Каждый func_occlusion получает свою группу (бит 0, 1, 2, ... в порядке энтити-лампы,
    максимум OCC_MAX_GROUPS = 256). Все brush одного func_occlusion — одна группа.
  - Каждый brush даёт один AABB. Поверхность мира получает бит группы, только если она ЦЕЛИКОМ
    лежит внутри одного из AABB группы (частичное касание бит не даёт).
  - Небесные поверхности (только если на карте есть misc_skybox) -> OCC_OBJ_SKY.
  - Плоская вода (shader water) на мировых поверхностях -> отдельные объекты
    OCC_OBJ_SPECIAL0+n со своим AABB. Поверхности brush-энтити (inline models) сюда не входят:
    они двигаются, их AABB в мировых координатах не постоянен.

Все AABB складываются в один VAO (мировые координаты, 36 индексов на бокс), каждая группа/объект —
непрерывный диапазон индексов, поэтому один запрос = один glDrawElements.
=================
*/
void R_LoadOcclusionSystem(void) {
	static char keys[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME];
	static char values[MAX_MAP_ENTITY_KEYS][MAX_MAP_ENTITY_VALUENAME];
	static vec3_t boxes[OCC_MAX_BOXES][2];
	world_t* w = &s_worldData;
	int numBoxes = 0;
	int i, g, b, numKeys;
	int skyBoxes = 0, numSpecial = 0;
	char* p;

	for(i = 0; i < w->numsurfaces; i++) {
		OccGroupMask_Clear(&w->surfaces[i].occlusionMask);
		w->surfaces[i].occlusionSlot = -1;
	}

	w->numOccBoxes = 0;
	w->occBoxes = NULL;
	w->numOccGroups = 0;
	w->numOccSpecial = 0;
	w->occVao = NULL;
	Com_Memset(&w->occSky, 0, sizeof(w->occSky));

	R_OcclusionResetState();

	if(!glRefConfig.occlusionQuery) return;

	// 1. группы func_occlusion: один func_occlusion = одна группа, каждый brush = один AABB
	p = w->entityString;
	while(p && (numKeys = R_ParseEntityKeys(&p, keys, values)) >= 0) {
		const char* classname = R_EntityValue(numKeys, keys, values, "classname");
		const char* v;
		int modelIndex, first;
		occRange_t* range;
		const bmodel_t* bmodel;

		if(!classname || Q_stricmp(classname, "func_occlusion")) continue;

		if(w->numOccGroups >= OCC_MAX_GROUPS) {
			ri.Printf(PRINT_WARNING, "WARNING: more than %d func_occlusion entities, extra ones ignored\n", OCC_MAX_GROUPS);
			break;
		}

		v = R_EntityValue(numKeys, keys, values, "model");
		modelIndex = (v && v[0] == '*') ? atoi(v + 1) : 0;
		if(modelIndex <= 0 || modelIndex >= w->numBModels) {
			ri.Printf(PRINT_WARNING, "WARNING: func_occlusion with bad or missing model key, ignored\n");
			continue;
		}

		bmodel = &w->bmodels[modelIndex];
		range = &w->occGroups[w->numOccGroups];
		first = numBoxes;

		for(b = 0; bmodel->brushBounds && b < bmodel->numBrushes && numBoxes < OCC_MAX_BOXES; b++) {
			int axis;
			bool valid = true;
			for(axis = 0; axis < 3; axis++) {
				if(bmodel->brushBounds[b][0][axis] > bmodel->brushBounds[b][1][axis]) valid = false;
			}
			if(!valid) continue;
			VectorCopy(bmodel->brushBounds[b][0], boxes[numBoxes][0]);
			VectorCopy(bmodel->brushBounds[b][1], boxes[numBoxes][1]);
			numBoxes++;
		}

		// модель без пригодных brush-данных: один AABB по bounds inline-модели
		if(numBoxes == first && numBoxes < OCC_MAX_BOXES) {
			VectorCopy(bmodel->bounds[0], boxes[numBoxes][0]);
			VectorCopy(bmodel->bounds[1], boxes[numBoxes][1]);
			numBoxes++;
		}

		if(numBoxes == first) continue;

		range->firstBox = first;
		range->numBoxes = numBoxes - first;
		w->numOccGroups++;
	}

	// 2. бит группы на каждую поверхность мира, целиком лежащую внутри хотя бы одного AABB группы
	if(w->numOccGroups > 0) {
		for(i = 0; i < w->numWorldSurfaces; i++) {
			msurface_t* surf = &w->surfaces[i];
			vec3_t sb[2];

			// Небо — отдельная система (OCC_OBJ_SKY), группами его не скрываем.
			if(surf->isSky || (surf->shader && surf->shader->isSky)) continue;
			if(!R_OcclusionSurfaceBounds(surf, sb)) continue;

			for(g = 0; g < w->numOccGroups; g++) {
				const occRange_t* range = &w->occGroups[g];

				for(b = 0; b < range->numBoxes; b++) {
					const vec3_t* box = boxes[range->firstBox + b];
					int axis;

					// поверхность должна ЦЕЛИКОМ лежать в одном AABB группы (допуск 0.01 для граней вровень с боксом);
					// AABB поверхности внутри бокса <=> все её вершины внутри
					for(axis = 0; axis < 3; axis++) {
						if(sb[0][axis] < box[0][axis] - 0.01f || sb[1][axis] > box[1][axis] + 0.01f) break;
					}

					if(axis == 3) {
						OccGroupMask_Set(&surf->occlusionMask, g);
						break;
					}
				}
			}
		}
	}

	// 3. небесные поверхности: нужны, только если есть что экономить — 3D-скайбокс
	if(w->hasSkybox) {
		int skyFirst = numBoxes;

		for(i = 0; i < w->numWorldSurfaces && numBoxes < OCC_MAX_BOXES; i++) {
			msurface_t* surf = &w->surfaces[i];
			vec3_t sb[2];

			/*
			 * OCC_OBJ_SKY occludes the expensive skybox pass from the MAIN
			 * world view. Its boxes must therefore describe only the actual
			 * sky apertures (sky-shader surfaces outside func_sky).
			 *
			 * surf->isSky means the surface belongs to the mini-world inside
			 * func_sky. There can be thousands of those surfaces; they are not
			 * windows into the skybox and must never become occlusion boxes.
			 * Counting them here was the reason six visible windows could trip
			 * OCC_MAX_SKY_BOXES.
			 */
			if(surf->isSky || !surf->shader || !surf->shader->isSky) continue;
			if(!R_OcclusionSurfaceBounds(surf, sb)) continue;

			if(skyBoxes >= OCC_MAX_SKY_BOXES) {
				// слишком много небесных поверхностей: проверка неба потеряла бы смысл — небо рисуется всегда
				ri.Printf(PRINT_WARNING, "WARNING: more than %d sky aperture surfaces, 3D skybox occlusion disabled\n", OCC_MAX_SKY_BOXES);
				numBoxes = skyFirst;
				skyBoxes = 0;
				break;
			}

			for(g = 0; g < 3; g++) {
				boxes[numBoxes][0][g] = sb[0][g] - OCC_BOX_PAD;
				boxes[numBoxes][1][g] = sb[1][g] + OCC_BOX_PAD;
			}
			numBoxes++;
			skyBoxes++;
		}

		if(skyBoxes > 0) {
			w->occSky.firstBox = skyFirst;
			w->occSky.numBoxes = skyBoxes;
		}
	}

	// 4. отдельные поверхности воды (зеркала используют общий portal pass)
	for(i = 0; i < w->numsurfaces && numSpecial < OCC_MAX_SPECIAL && numBoxes < OCC_MAX_BOXES; i++) {
		msurface_t* surf = &w->surfaces[i];
		vec3_t sb[2];

		if(!surf->shader) continue;
		if(!(surf->shader->isPortal || (i < w->numWorldSurfaces && surf->isWaterPlane))) continue;
		if(!R_OcclusionSurfaceBounds(surf, sb)) continue;

		for(g = 0; g < 3; g++) {
			boxes[numBoxes][0][g] = sb[0][g] - OCC_BOX_PAD;
			boxes[numBoxes][1][g] = sb[1][g] + OCC_BOX_PAD;
		}

		w->occSpecial[numSpecial].firstBox = numBoxes;
		w->occSpecial[numSpecial].numBoxes = 1;
		w->occSpecialSurf[numSpecial] = surf;
		surf->occlusionSlot = numSpecial;
		numSpecial++;
		numBoxes++;
	}
	w->numOccSpecial = numSpecial;

	if(numBoxes == 0) return;

	// 5. боксы в мировых координатах -> один VAO
	{
		// ri.Malloc, а не temp-память хипа: R_CreateVao внутри делает Hunk_Alloc
		float* verts = ri.Malloc(numBoxes * 8 * 3 * sizeof(float));
		glIndex_t* indexes = ri.Malloc(numBoxes * 36 * sizeof(glIndex_t));
		// 12 треугольников на бокс; culling при запросах выключен, обход не важен
		static const byte boxIndexes[36] = {
		    0, 2, 6, 0, 6, 4,  // -X
		    1, 5, 7, 1, 7, 3,  // +X
		    0, 4, 5, 0, 5, 1,  // -Y
		    2, 3, 7, 2, 7, 6,  // +Y
		    0, 1, 3, 0, 3, 2,  // -Z
		    4, 6, 7, 4, 7, 5   // +Z
		};
		vec3_t(*store)[2];
		int c, t;

		int groupBoxes = w->numOccGroups ? w->occGroups[w->numOccGroups - 1].firstBox + w->occGroups[w->numOccGroups - 1].numBoxes : 0;

		for(b = 0; b < numBoxes; b++) {
			float pad = (b < groupBoxes) ? OCC_GROUP_PAD : 0.0f;
			for(c = 0; c < 8; c++) {
				float* out = verts + (b * 8 + c) * 3;
				out[0] = (c & 1) ? boxes[b][1][0] + pad : boxes[b][0][0] - pad;
				out[1] = (c & 2) ? boxes[b][1][1] + pad : boxes[b][0][1] - pad;
				out[2] = (c & 4) ? boxes[b][1][2] + pad : boxes[b][0][2] - pad;
			}
			for(t = 0; t < 36; t++) indexes[b * 36 + t] = (glIndex_t)(b * 8 + boxIndexes[t]);
		}

		w->occVao = R_CreateVao("occlusion_boxes", (byte*)verts, numBoxes * 8 * 3 * sizeof(float), (byte*)indexes, numBoxes * 36 * sizeof(glIndex_t), VAO_USAGE_STATIC);
		w->occVao->attribs[ATTR_INDEX_POSITION].enabled = 1;
		w->occVao->attribs[ATTR_INDEX_POSITION].count = 3;
		w->occVao->attribs[ATTR_INDEX_POSITION].type = GL_FLOAT;
		w->occVao->attribs[ATTR_INDEX_POSITION].normalized = GL_FALSE;
		w->occVao->attribs[ATTR_INDEX_POSITION].stride = 3 * sizeof(float);
		w->occVao->attribs[ATTR_INDEX_POSITION].offset = 0;
		Vao_SetVertexPointers(w->occVao);

		ri.Free(indexes);
		ri.Free(verts);

		// боксы остаются на CPU для проверок "камера внутри" и фрустума в бэкенде
		store = ri.Hunk_Alloc(numBoxes * sizeof(*store), h_low);
		Com_Memcpy(store, boxes, numBoxes * sizeof(*store));
		w->occBoxes = store;
		w->numOccBoxes = numBoxes;
	}

	// диапазоны индексов: боксы лежат в VAO в том же порядке, что и в occBoxes
	for(g = 0; g < w->numOccGroups; g++) {
		w->occGroups[g].firstIndex = w->occGroups[g].firstBox * 36;
		w->occGroups[g].numIndexes = w->occGroups[g].numBoxes * 36;
	}
	w->occSky.firstIndex = w->occSky.firstBox * 36;
	w->occSky.numIndexes = w->occSky.numBoxes * 36;
	for(g = 0; g < w->numOccSpecial; g++) {
		w->occSpecial[g].firstIndex = w->occSpecial[g].firstBox * 36;
		w->occSpecial[g].numIndexes = w->occSpecial[g].numBoxes * 36;
	}

	ri.Printf(PRINT_ALL, "...loaded %d occlusion groups, %d sky boxes, %d water surfaces (%d boxes)\n", w->numOccGroups, skyBoxes, numSpecial, numBoxes);
}

/* FNV-1a checksum: invalidates the sun-grid cache whenever the BSP changes. */
static unsigned int R_BSPCacheChecksum(const byte* data, long size) {
	unsigned int hash = 2166136261u;
	long i;

	for(i = 0; i < size; i++) {
		hash ^= data[i];
		hash *= 16777619u;
	}
	return hash;
}

/*
=================
RE_LoadWorldMap

Called directly from cgame
=================
*/
void RE_LoadWorldMap(const char* name) {
	int i;
	long bspFileSize;
	unsigned int bspChecksum;
	dheader_t* header;
	union {
		byte* b;
		void* v;
	} buffer;
	byte* startMarker;
	char cfgName[MAX_QEXTENDEDPATH];

	if(tr.worldMapLoaded) {
		ri.Error(ERR_DROP, "ERROR: attempted to redundantly load world map");
	}

	/* Cached draw lists may still be referenced by queued backend commands. */
	if(tr.registered) R_IssuePendingRenderCommands();
	R_ResetWorldSurfaceCaches();

	// set default map light scale
	tr.sunShadowScale = 0.5f;

	// set default sun direction to be used if it isn't
	// overridden by a shader
	tr.sunDirection[0] = 0.45f;
	tr.sunDirection[1] = 0.3f;
	tr.sunDirection[2] = 0.9f;

	VectorNormalize(tr.sunDirection);
	VectorCopy(tr.sunDirection, tr.sunDirectionBase);
	VectorClear(tr.sunLight);
	VectorClear(tr.sunLightBase);

	// reset last cascade sun direction so last shadow cascade is rerendered
	VectorClear(tr.lastCascadeSunDirection);

	tr.worldMapLoaded = true;

	// load it
	bspFileSize = ri.FS_ReadFile(name, &buffer.v);
	if(!buffer.b || bspFileSize <= 0) {
		ri.Error(ERR_DROP, "RE_LoadWorldMap: %s not found", name);
	}
	bspChecksum = R_BSPCacheChecksum(buffer.b, bspFileSize);

	// clear tr.world so if the level fails to load, the next
	// try will not look at the partially loaded version
	tr.world = NULL;
	COM_StripExtension(name, cfgName, sizeof(cfgName));
	ri.Cmd_ExecuteText(EXEC_INSERT, va("exec mapbase.cfg; exec %s.cfg;", cfgName));

	Com_Memset(&s_worldData, 0, sizeof(s_worldData));
	Q_strncpyz(s_worldData.name, name, sizeof(s_worldData.name));

	Q_strncpyz(s_worldData.baseName, COM_SkipPath(s_worldData.name), sizeof(s_worldData.name));
	COM_StripExtension(s_worldData.baseName, s_worldData.baseName, sizeof(s_worldData.baseName));

	startMarker = ri.Hunk_Alloc(0, h_low);
	c_gridVerts = 0;

	header = (dheader_t*)buffer.b;
	fileBase = (byte*)header;

	i = LittleLong(header->version);
	if(i != BSP_VERSION) {
		ri.Error(ERR_DROP, "RE_LoadWorldMap: %s has wrong version number (%i should be %i)", name, i, BSP_VERSION);
	}

	// swap all the lumps
	for(i = 0; i < sizeof(dheader_t) / 4; i++) {
		((int*)header)[i] = LittleLong(((int*)header)[i]);
	}

	// load into heap
	R_LoadEntities(&header->lumps[LUMP_ENTITIES]);
	R_LoadShaders(&header->lumps[LUMP_SHADERS]);
	R_LoadLightmaps(&header->lumps[LUMP_LIGHTMAPS], &header->lumps[LUMP_SURFACES]);
	R_LoadPlanes(&header->lumps[LUMP_PLANES]);
	R_LoadFogs(&header->lumps[LUMP_FOGS], &header->lumps[LUMP_BRUSHES], &header->lumps[LUMP_BRUSHSIDES]);
	R_LoadSurfaces(&header->lumps[LUMP_SURFACES], &header->lumps[LUMP_DRAWVERTS], &header->lumps[LUMP_DRAWINDEXES]);
	R_LoadMarksurfaces(&header->lumps[LUMP_LEAFSURFACES]);
	R_LoadNodesAndLeafs(&header->lumps[LUMP_NODES], &header->lumps[LUMP_LEAFS]);
	R_LoadSubmodels(&header->lumps[LUMP_MODELS], &header->lumps[LUMP_BRUSHES], &header->lumps[LUMP_BRUSHSIDES]);
	R_LoadVisibility(&header->lumps[LUMP_VISIBILITY]);

	// misc_skybox / func_sky / light-энтити и разметка world-поверхностей флагом isSky
	R_LoadMapEntitySystems();
	R_AssignSkyFlagsToWorldSurfaces();
	R_LoadSoundZones(&s_worldData);  // func_soundscape

	// Collision traces used to bake the entity sunlight grid need an active world.
	// Apply q3map_sun plus runtime angle overrides before generating the grid.
	tr.world = &s_worldData;
	R_UpdateSkySun();
	R_BuildEntitySunGrid(&s_worldData, bspChecksum);

	// determine vertex light directions (the sunlight grid is now available)
	R_CalcVertexLightDirs();

	// load cubemaps
	if(r_cubeReflections->integer) {
		R_CreateBaseCubemap();
		R_AssignCubemapsToWorldSurfaces();
	}

	// planar water reflections (independent of the cubemaps)
	R_AssignWaterPlanesToWorldSurfaces();

	// func_occlusion: группы, маски поверхностей, боксы неба/зеркал/воды (после разметки isSky и water planes)
	R_LoadOcclusionSystem();

	s_worldData.dataSize = (byte*)ri.Hunk_Alloc(0, h_low) - startMarker;

	// только теперь мир считается загруженным; кэш рантайм-освещения энтити
	// сбрасываем — слоты не должны наследовать свет предыдущей карты
	tr.world = &s_worldData;
	R_ResetEntityLighting();

	// make sure the VAO glState entry is safe
	R_BindNullVao();

	// Render all cubemaps
	if(r_cubeReflections->integer && glRefConfig.framebufferObject) R_RenderMissingCubemaps();

	ri.FS_FreeFile(buffer.v);
}
