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
#include "tr_fbo.h"
#include "tr_dsa.h"

backEndData_t* backEndData;
backEndState_t backEnd;

static float s_flipMatrix[16] = {// convert from our coordinate system (looking down X)
                                 // to OpenGL's coordinate system (looking down -Z)
                                 0,
                                 0,
                                 -1,
                                 0,
                                 -1,
                                 0,
                                 0,
                                 0,
                                 0,
                                 1,
                                 0,
                                 0,
                                 0,
                                 0,
                                 0,
                                 1};

/*
** GL_BindToTMU
*/
void GL_BindToTMU(image_t* image, int tmu) {
	GLuint texture = (tmu == TB_COLORMAP) ? tr.defaultImage->texnum : 0;
	GLenum target = GL_TEXTURE_2D;

	if(image) {
		if(image->flags & IMGFLAG_CUBEMAP) target = GL_TEXTURE_CUBE_MAP;

		image->frameUsed = tr.frameCount;
		texture = image->texnum;
	} else {
		ri.Printf(PRINT_WARNING, "GL_BindToTMU: NULL image\n");
	}

	GL_BindMultiTexture(GL_TEXTURE0 + tmu, target, texture);
}

/*
** GL_Cull
*/
void GL_Cull(int cullType) {
	if(glState.faceCulling == cullType) {
		return;
	}

	if(cullType == CT_TWO_SIDED) {
		qglDisable(GL_CULL_FACE);
	} else {
		bool cullFront = (cullType == CT_FRONT_SIDED);

		if(glState.faceCulling == CT_TWO_SIDED) qglEnable(GL_CULL_FACE);

		if(glState.faceCullFront != cullFront) qglCullFace(cullFront ? GL_FRONT : GL_BACK);

		glState.faceCullFront = cullFront;
	}

	glState.faceCulling = cullType;
}

/*
** GL_State
**
** This routine is responsible for setting the most commonly changed state
** in Q3.
*/
void GL_State(unsigned long stateBits) {
	unsigned long diff = stateBits ^ glState.glStateBits;

	if(!diff) {
		return;
	}

	//
	// check depthFunc bits
	//
	if(diff & GLS_DEPTHFUNC_BITS) {
		if(stateBits & GLS_DEPTHFUNC_EQUAL) {
			qglDepthFunc(GL_EQUAL);
		} else if(stateBits & GLS_DEPTHFUNC_GREATER) {
			qglDepthFunc(GL_GREATER);
		} else {
			qglDepthFunc(GL_LEQUAL);
		}
	}

	//
	// check blend bits
	//
	if(diff & (GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS)) {
		uint32_t oldState = glState.glStateBits & (GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS);
		uint32_t newState = stateBits & (GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS);
		uint32_t storedState = glState.storedGlState & (GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS);

		if(oldState == 0) {
			qglEnable(GL_BLEND);
		} else if(newState == 0) {
			qglDisable(GL_BLEND);
		}

		if(newState != 0 && storedState != newState) {
			GLenum srcFactor = GL_ONE, dstFactor = GL_ONE;

			glState.storedGlState &= ~(GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS);
			glState.storedGlState |= newState;

			switch(stateBits & GLS_SRCBLEND_BITS) {
				case GLS_SRCBLEND_ZERO: srcFactor = GL_ZERO; break;
				case GLS_SRCBLEND_ONE: srcFactor = GL_ONE; break;
				case GLS_SRCBLEND_DST_COLOR: srcFactor = GL_DST_COLOR; break;
				case GLS_SRCBLEND_ONE_MINUS_DST_COLOR: srcFactor = GL_ONE_MINUS_DST_COLOR; break;
				case GLS_SRCBLEND_SRC_ALPHA: srcFactor = GL_SRC_ALPHA; break;
				case GLS_SRCBLEND_ONE_MINUS_SRC_ALPHA: srcFactor = GL_ONE_MINUS_SRC_ALPHA; break;
				case GLS_SRCBLEND_DST_ALPHA: srcFactor = GL_DST_ALPHA; break;
				case GLS_SRCBLEND_ONE_MINUS_DST_ALPHA: srcFactor = GL_ONE_MINUS_DST_ALPHA; break;
				case GLS_SRCBLEND_ALPHA_SATURATE: srcFactor = GL_SRC_ALPHA_SATURATE; break;
				default: ri.Error(ERR_DROP, "GL_State: invalid src blend state bits"); break;
			}

			switch(stateBits & GLS_DSTBLEND_BITS) {
				case GLS_DSTBLEND_ZERO: dstFactor = GL_ZERO; break;
				case GLS_DSTBLEND_ONE: dstFactor = GL_ONE; break;
				case GLS_DSTBLEND_SRC_COLOR: dstFactor = GL_SRC_COLOR; break;
				case GLS_DSTBLEND_ONE_MINUS_SRC_COLOR: dstFactor = GL_ONE_MINUS_SRC_COLOR; break;
				case GLS_DSTBLEND_SRC_ALPHA: dstFactor = GL_SRC_ALPHA; break;
				case GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA: dstFactor = GL_ONE_MINUS_SRC_ALPHA; break;
				case GLS_DSTBLEND_DST_ALPHA: dstFactor = GL_DST_ALPHA; break;
				case GLS_DSTBLEND_ONE_MINUS_DST_ALPHA: dstFactor = GL_ONE_MINUS_DST_ALPHA; break;
				default: ri.Error(ERR_DROP, "GL_State: invalid dst blend state bits"); break;
			}

			qglBlendFunc(srcFactor, dstFactor);
		}
	}

	//
	// check depthmask
	//
	if(diff & GLS_DEPTHMASK_TRUE) {
		if(stateBits & GLS_DEPTHMASK_TRUE) {
			qglDepthMask(GL_TRUE);
		} else {
			qglDepthMask(GL_FALSE);
		}
	}

	//
	// fill/line mode
	//
	if(diff & GLS_POLYMODE_LINE) {
		if(stateBits & GLS_POLYMODE_LINE) {
			qglPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
		} else {
			qglPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
		}
	}

	//
	// depthtest
	//
	if(diff & GLS_DEPTHTEST_DISABLE) {
		if(stateBits & GLS_DEPTHTEST_DISABLE) {
			qglDisable(GL_DEPTH_TEST);
		} else {
			qglEnable(GL_DEPTH_TEST);
		}
	}

	glState.glStateBits = stateBits;
}

void GL_SetProjectionMatrix(mat4_t matrix) {
	Mat4Copy(matrix, glState.projection);
	Mat4Multiply(glState.projection, glState.modelview, glState.modelviewProjection);
}

void GL_SetModelviewMatrix(mat4_t matrix) {
	Mat4Copy(matrix, glState.modelview);
	Mat4Multiply(glState.projection, glState.modelview, glState.modelviewProjection);
}

/*
================
RB_Hyperspace

A player has predicted a teleport, but hasn't arrived yet
================
*/
static void RB_Hyperspace(void) {
	float c;

	if(!backEnd.isHyperspace) {
		// do initialization shit
	}

	c = (backEnd.refdef.time & 255) / 255.0f;
	qglClearColor(c, c, c, 1);
	qglClear(GL_COLOR_BUFFER_BIT);
	qglClearColor(0.0f, 0.0f, 0.0f, 1.0f);

	backEnd.isHyperspace = true;
}

static void SetViewportAndScissor(void) {
	GL_SetProjectionMatrix(backEnd.viewParms.projectionMatrix);

	// Keep the projection viewport unchanged, but allow portal child views to
	// draw only inside the screen-space rectangle of their source aperture.
	qglViewport(backEnd.viewParms.viewportX, backEnd.viewParms.viewportY, backEnd.viewParms.viewportWidth, backEnd.viewParms.viewportHeight);
	if(backEnd.viewParms.scissorWidth > 0 && backEnd.viewParms.scissorHeight > 0) {
		qglScissor(backEnd.viewParms.scissorX, backEnd.viewParms.scissorY, backEnd.viewParms.scissorWidth, backEnd.viewParms.scissorHeight);
	} else {
		qglScissor(backEnd.viewParms.viewportX, backEnd.viewParms.viewportY, backEnd.viewParms.viewportWidth, backEnd.viewParms.viewportHeight);
	}
}

/*
=================
RB_BeginDrawingView

Any mirrored or portaled views have already been drawn, so prepare
to actually render the visible surfaces for this view
=================
*/
void RB_BeginDrawingView(void) {
	int clearBits = 0;

	glState.finishCalled = true;

	// we will need to change the projection matrix before drawing
	// 2D images again
	backEnd.projection2D = false;

	if(glRefConfig.framebufferObject) {
		FBO_t* fbo = backEnd.viewParms.targetFbo;

		if(fbo == NULL) fbo = tr.renderFbo;

		if(tr.cubemap && tr.cubemap->image && tr.renderCubeFbo && fbo == tr.renderCubeFbo) {
			cubemap_t* cubemap = tr.cubemap;
			FBO_AttachImage(fbo, cubemap->image, GL_COLOR_ATTACHMENT0_EXT, backEnd.viewParms.targetFboLayer);
		}

		if(tr.dlightShadowFbo && fbo == tr.dlightShadowFbo) {
			FBO_AttachImage(fbo, tr.shadowCubemaps[backEnd.viewParms.targetFboCubemapIndex], GL_DEPTH_ATTACHMENT, backEnd.viewParms.targetFboLayer);
		}

		FBO_Bind(fbo);
	}

	//
	// set the modelview matrix for the viewer
	//
	SetViewportAndScissor();

	// ensures that depth writes are enabled for the depth clear
	GL_State(GLS_DEFAULT);
	// clear relevant buffers
	clearBits = GL_DEPTH_BUFFER_BIT;

	// clear to black for cube maps
	if(tr.renderCubeFbo && backEnd.viewParms.targetFbo == tr.renderCubeFbo) {
		clearBits |= GL_COLOR_BUFFER_BIT;
	}

	// and for the planar water reflection
	if(tr.waterReflectionFbo && backEnd.viewParms.targetFbo == tr.waterReflectionFbo) {
		clearBits |= GL_COLOR_BUFFER_BIT;
	}

	// 3D skybox: второй проход рисуется поверх первого (картинка неба и мини-мира уже в буфере)
	if(backEnd.viewParms.flags & VPF_KEEPCOLOR) clearBits &= ~GL_COLOR_BUFFER_BIT;

	qglClear(clearBits);

	if((backEnd.refdef.rdflags & RDF_HYPERSPACE)) {
		RB_Hyperspace();
		return;
	} else {
		backEnd.isHyperspace = false;
	}

	// we will only draw a sun if there was sky rendered in this view
	backEnd.skyRenderedThisView = false;

	// clip to the plane of the portal
	if(backEnd.viewParms.isPortal) {
#if 0
		float	plane[4];
		GLdouble	plane2[4];

		plane[0] = backEnd.viewParms.portalPlane.normal[0];
		plane[1] = backEnd.viewParms.portalPlane.normal[1];
		plane[2] = backEnd.viewParms.portalPlane.normal[2];
		plane[3] = backEnd.viewParms.portalPlane.dist;

		plane2[0] = DotProduct (backEnd.viewParms.or.axis[0], plane);
		plane2[1] = DotProduct (backEnd.viewParms.or.axis[1], plane);
		plane2[2] = DotProduct (backEnd.viewParms.or.axis[2], plane);
		plane2[3] = DotProduct (plane, backEnd.viewParms.or.origin) - plane[3];
#endif
		GL_SetModelviewMatrix(s_flipMatrix);
	}
}

/*
==================
RB_RenderDrawSurfList
==================
*/
/*
 * Replay a recorded world run: the index ranges are already in the VaoCache, so
 * the whole run is drawn with one RB_EndSurface per segment and no per-surface work.
 */
static void RB_ReplayWorldRun(const worldRun_t* run, shader_t* shader, int fogNum, bool useCubemap, const vec3_t cubemapOrigin, float cubemapBound) {
	int s;

	for(s = 0; s < run->numSegs; s++) {
		const worldRunSeg_t* seg = &run->segs[s];

		RB_BeginSurface(shader, fogNum, useCubemap, cubemapOrigin, cubemapBound);
		VaoCache_BindVao();

		tess.firstIndex = seg->firstIndex;
		tess.numIndexes = seg->numIndexes;
		tess.numVertexes = seg->numVertexes;
		tess.useCacheVao = true;
		tess.useInternalVao = false;
		tess.replayVao = true;

		RB_EndSurface();
	}

	// restore a clean "begun" state: a following same-sort transient surface may still be appended
	RB_BeginSurface(shader, fogNum, useCubemap, cubemapOrigin, cubemapBound);
}

void RB_RenderDrawSurfList(worldSurfaceCache_t* worldCache, drawSurf_t* worldDrawSurfs, int numWorldDrawSurfs, drawSurf_t* drawSurfs, int numDrawSurfs) {
	shader_t *shader = NULL, *oldShader;
	int fogNum, oldFogNum;
	int entityNum, oldEntityNum;
	int dlighted, oldDlighted;
	bool useCubemap, oldUseCubemap;
	vec3_t cubemapOrigin;
	float cubemapBound;
	bool depthRange, oldDepthRange, isCrosshair, wasCrosshair;
	int i;
	int worldIndex = 0;
	int transientIndex = 0;
	int totalDrawSurfs = numWorldDrawSurfs + numDrawSurfs;
	drawSurf_t* drawSurf;
	uint64_t oldSort = ~(uint64_t)0;
	double originalTime;
	FBO_t* fbo = NULL;

#ifdef PROFILER_ENABLED
	double drawListStartUs = s_traceActive ? RB_MicrosNow() : 0.0;
#endif

	// save original time for entity shader offsets
	originalTime = backEnd.refdef.floatTime;

	fbo = glState.currentFBO;

	// draw everything
	oldEntityNum = -1;
	backEnd.currentEntity = &tr.worldEntity;
	oldShader = NULL;
	oldFogNum = -1;
	oldDepthRange = false;
	wasCrosshair = false;
	oldDlighted = false;
	oldUseCubemap = false;

	backEnd.pc.c_surfaces += totalDrawSurfs;

	for(i = 0; i < totalDrawSurfs; i++) {
		worldRun_t* run = NULL;

		/* Merge two already-sorted arrays without copying either one. Equal
		 * sort keys keep BSP first, matching the original append order. */
		if(worldIndex < numWorldDrawSurfs && (transientIndex >= numDrawSurfs || worldDrawSurfs[worldIndex].sort <= drawSurfs[transientIndex].sort)) {
			/* A run has one sort key, so it is never split by transient surfaces: they
			 * either all sort before it or (equal key) come after the whole run. */
			if(worldCache && worldCache->runAt && worldIndex < worldCache->runAtCapacity && worldCache->runAt[worldIndex]) {
				run = &worldCache->runs[worldCache->runAt[worldIndex] - 1];
			}
			drawSurf = &worldDrawSurfs[worldIndex++];
		} else {
			drawSurf = &drawSurfs[transientIndex++];
		}
		backEnd.currentDlightBits = drawSurf->hasDlightBits ? &drawSurf->dlightBits : NULL;

		if(drawSurf->sort == oldSort && drawSurf->useCubemap == oldUseCubemap) {
			if(backEnd.depthFill && shader && (shader->sort != SS_OPAQUE && shader->sort != SS_PORTAL)) continue;

			// fast path, same as previous sort
			rb_surfaceTable[*drawSurf->surface](drawSurf->surface);
			continue;
		}
		oldSort = drawSurf->sort;
		R_DecomposeSort(drawSurf->sort, &entityNum, &shader, &fogNum, &dlighted);
		useCubemap = drawSurf->useCubemap;
		VectorCopy(drawSurf->cubemapOrigin, cubemapOrigin);
		cubemapBound = drawSurf->cubemapBound;

		//
		// change the tess parameters if needed
		// a "entityMergable" shader is a shader that can have surfaces from separate
		// entities merged into a single batch, like smoke and blood puff sprites
		if(shader != NULL && (shader != oldShader || fogNum != oldFogNum || dlighted != oldDlighted || useCubemap != oldUseCubemap || (entityNum != oldEntityNum && !shader->entityMergable))) {
			if(oldShader != NULL) {
				RB_EndSurface();
			}
			RB_BeginSurface(shader, fogNum, useCubemap, cubemapOrigin, cubemapBound);
			backEnd.pc.c_surfBatches++;
			oldShader = shader;
			oldFogNum = fogNum;
			oldDlighted = dlighted;
			oldUseCubemap = useCubemap;
		}

		// A run's segments must contain only the run's own surfaces. If an entity-mergable
		// batch is still queued, flush it now, while the previous entity's matrix is current.
		if(run && shader != NULL && r_worldRunReplay->integer && tess.numIndexes) {
			RB_EndSurface();
			RB_BeginSurface(shader, fogNum, useCubemap, cubemapOrigin, cubemapBound);
		}

		if(backEnd.depthFill && shader && (shader->sort != SS_OPAQUE && shader->sort != SS_PORTAL)) continue;

		//
		// change the modelview matrix if needed
		//
		if(entityNum != oldEntityNum) {
			depthRange = isCrosshair = false;

			if(entityNum != REFENTITYNUM_WORLD) {
				backEnd.currentEntity = &backEnd.refdef.entities[entityNum];

				// FIXME: e.shaderTime must be passed as int to avoid fp-precision loss issues
				backEnd.refdef.floatTime = originalTime - (double)backEnd.currentEntity->e.shaderTime;

				// we have to reset the shaderTime as well otherwise image animations start
				// from the wrong frame
				tess.shaderTime = backEnd.refdef.floatTime - tess.shader->timeOffset;

				// set up the transformation matrix
				R_RotateForEntity(backEnd.currentEntity, &backEnd.viewParms, &backEnd.or);

				// set up the dynamic lighting if needed
				if(DlightMask_Any(&backEnd.currentEntity->needDlights)) {
					R_TransformDlights(backEnd.refdef.num_dlights, backEnd.refdef.dlights, &backEnd.or);
				}

				if(backEnd.currentEntity->e.renderfx & RF_DEPTHHACK) {
					// hack the depth range to prevent view model from poking into walls
					depthRange = true;

					if(backEnd.currentEntity->e.renderfx & RF_CROSSHAIR) isCrosshair = true;
				}
			} else {
				backEnd.currentEntity = &tr.worldEntity;
				backEnd.refdef.floatTime = originalTime;
				backEnd.or = backEnd.viewParms.world;
				// we have to reset the shaderTime as well otherwise image animations on
				// the world (like water) continue with the wrong frame
				tess.shaderTime = backEnd.refdef.floatTime - tess.shader->timeOffset;
				R_TransformDlights(backEnd.refdef.num_dlights, backEnd.refdef.dlights, &backEnd.or);
			}

			GL_SetModelviewMatrix(backEnd.or.modelMatrix);

			//
			// change depthrange. Also change projection matrix so first person weapon does not look like coming
			// out of the screen.
			//
			if(oldDepthRange != depthRange || wasCrosshair != isCrosshair) {
				if(depthRange) {
					if(!oldDepthRange) qglDepthRange(0, 0.3);
				} else {
					qglDepthRange(0, 1);
				}

				oldDepthRange = depthRange;
				wasCrosshair = isCrosshair;
			}

			oldEntityNum = entityNum;
		}

		if(run && shader != NULL && r_worldRunReplay->integer) {
			if(R_WorldRunReplayable(run, tess.shader)) {
				RB_ReplayWorldRun(run, shader, fogNum, useCubemap, cubemapOrigin, cubemapBound);
				backEnd.pc.c_runReplays++;
				backEnd.pc.c_runReplaySurfs += run->count;
				worldIndex += run->count - 1;
				i += run->count - 1;
				continue;
			}

			// first draw (or VaoCache was recycled): draw normally and record where the batch lands
			R_WorldRunBeginRecord(run, tess.shader);
			tess.recordRun = run;
			backEnd.pc.c_runRecords++;
		}

		// add the triangles for this surface
		rb_surfaceTable[*drawSurf->surface](drawSurf->surface);
	}

	backEnd.refdef.floatTime = originalTime;

	// draw the contents of the last shader batch
	if(oldShader != NULL) {
		RB_EndSurface();
	}

	if(glRefConfig.framebufferObject) FBO_Bind(fbo);

	// go back to the world modelview matrix

	GL_SetModelviewMatrix(backEnd.viewParms.world.modelMatrix);

	qglDepthRange(0, 1);
	backEnd.currentDlightBits = NULL;

#ifdef PROFILER_ENABLED
	if(s_traceActive) {
		s_traceDrawListUs += RB_MicrosNow() - drawListStartUs;
		s_traceDrawListCalls++;
	}
#endif
}

/*
============================================================================

RENDER BACK END FUNCTIONS

============================================================================
*/

/*
================
RB_SetGL2D

================
*/
void RB_SetGL2D(void) {
	mat4_t matrix;
	int width, height;

	if(backEnd.projection2D && backEnd.last2DFBO == glState.currentFBO) return;

	backEnd.projection2D = true;
	backEnd.last2DFBO = glState.currentFBO;

	if(glState.currentFBO) {
		width = glState.currentFBO->width;
		height = glState.currentFBO->height;
	} else {
		width = glConfig.vidWidth;
		height = glConfig.vidHeight;
	}

	// set 2D virtual screen size
	qglViewport(0, 0, width, height);
	qglScissor(0, 0, width, height);

	Mat4Ortho(0, width, height, 0, 0, 1, matrix);
	GL_SetProjectionMatrix(matrix);
	Mat4Identity(matrix);
	GL_SetModelviewMatrix(matrix);

	GL_State(GLS_DEPTHTEST_DISABLE | GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA);

	GL_Cull(CT_TWO_SIDED);

	// set time for 2D shaders
	backEnd.refdef.time = ri.Milliseconds();
	backEnd.refdef.floatTime = backEnd.refdef.time * 0.001;
}

/*
=============
RE_StretchRaw

FIXME: not exactly backend
Stretches a raw 32 bit power of 2 bitmap image over the given screen rectangle.
Used for cinematics.
=============
*/
void RE_StretchRaw(int x, int y, int w, int h, int cols, int rows, const byte* data, int client, bool dirty) {
	int i, j;
	int start, end;
	vec4_t quadVerts[4];
	vec2_t texCoords[4];

	if(!tr.registered) {
		return;
	}
	R_IssuePendingRenderCommands();

	if(tess.numIndexes) {
		RB_EndSurface();
	}

	// we definitely want to sync every frame for the cinematics
	qglFinish();

	start = 0;
	if(r_speeds->integer) {
		start = ri.Milliseconds();
	}

	// make sure rows and cols are powers of 2
	for(i = 0; (1 << i) < cols; i++) {
	}
	for(j = 0; (1 << j) < rows; j++) {
	}
	if((1 << i) != cols || (1 << j) != rows) {
		ri.Error(ERR_DROP, "Draw_StretchRaw: size not a power of 2: %i by %i", cols, rows);
	}

	RE_UploadCinematic(w, h, cols, rows, data, client, dirty);
	GL_BindToTMU(tr.scratchImage[client], TB_COLORMAP);

	if(r_speeds->integer) {
		end = ri.Milliseconds();
		ri.Printf(PRINT_ALL, "qglTexSubImage2D %i, %i: %i msec\n", cols, rows, end - start);
	}

	if(glRefConfig.framebufferObject) {
		FBO_Bind(tr.renderFbo);
	}

	RB_SetGL2D();

	VectorSet4(quadVerts[0], x, y, 0.0f, 1.0f);
	VectorSet4(quadVerts[1], x + w, y, 0.0f, 1.0f);
	VectorSet4(quadVerts[2], x + w, y + h, 0.0f, 1.0f);
	VectorSet4(quadVerts[3], x, y + h, 0.0f, 1.0f);

	VectorSet2(texCoords[0], 0.5f / cols, 0.5f / rows);
	VectorSet2(texCoords[1], (cols - 0.5f) / cols, 0.5f / rows);
	VectorSet2(texCoords[2], (cols - 0.5f) / cols, (rows - 0.5f) / rows);
	VectorSet2(texCoords[3], 0.5f / cols, (rows - 0.5f) / rows);

	GLSL_BindProgram(&tr.textureColorShader);

	GLSL_SetUniformMat4(&tr.textureColorShader, UNIFORM_MODELVIEWPROJECTIONMATRIX, glState.modelviewProjection);
	GLSL_SetUniformVec4(&tr.textureColorShader, UNIFORM_COLOR, colorWhite);

	RB_InstantQuad2(quadVerts, texCoords);
}

void RE_UploadCinematic(int w, int h, int cols, int rows, const byte* data, int client, bool dirty) {
	byte* buffer;
	GLuint texture;

	if(!tr.scratchImage[client]) {
		ri.Printf(PRINT_WARNING, "RE_UploadCinematic: scratch images not initialized\n");
		return;
	}

	texture = tr.scratchImage[client]->texnum;

	// if the scratchImage isn't in the format we want, specify it as a new texture
	if(cols != tr.scratchImage[client]->width || rows != tr.scratchImage[client]->height) {
		tr.scratchImage[client]->width = tr.scratchImage[client]->uploadWidth = cols;
		tr.scratchImage[client]->height = tr.scratchImage[client]->uploadHeight = rows;

		if(qglesMajorVersion >= 1) {
			buffer = ri.Hunk_AllocateTempMemory(3 * cols * rows);

			R_ConvertTextureFormat(data, cols, rows, GL_RGB, GL_UNSIGNED_BYTE, buffer);
			qglTextureImage2DEXT(texture, GL_TEXTURE_2D, 0, GL_RGB, cols, rows, 0, GL_RGB, GL_UNSIGNED_BYTE, buffer);

			ri.Hunk_FreeTempMemory(buffer);
		} else {
			qglTextureImage2DEXT(texture, GL_TEXTURE_2D, 0, GL_RGB8, cols, rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
		}

		qglTextureParameterfEXT(texture, GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		qglTextureParameterfEXT(texture, GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		qglTextureParameterfEXT(texture, GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		qglTextureParameterfEXT(texture, GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	} else {
		if(dirty) {
			// otherwise, just subimage upload it so that drivers can tell we are going to be changing
			// it and don't try and do a texture compression
			if(qglesMajorVersion >= 1) {
				buffer = ri.Hunk_AllocateTempMemory(3 * cols * rows);

				R_ConvertTextureFormat(data, cols, rows, GL_RGB, GL_UNSIGNED_BYTE, buffer);
				qglTextureSubImage2DEXT(texture, GL_TEXTURE_2D, 0, 0, 0, cols, rows, GL_RGB, GL_UNSIGNED_BYTE, buffer);

				ri.Hunk_FreeTempMemory(buffer);
			} else {
				qglTextureSubImage2DEXT(texture, GL_TEXTURE_2D, 0, 0, 0, cols, rows, GL_RGBA, GL_UNSIGNED_BYTE, data);
			}
		}
	}
}

/*
=============
RB_SetColor

=============
*/
const void* RB_SetColor(const void* data) {
	const setColorCommand_t* cmd;

	cmd = (const setColorCommand_t*)data;

	backEnd.color2D[0] = cmd->color[0] * 255;
	backEnd.color2D[1] = cmd->color[1] * 255;
	backEnd.color2D[2] = cmd->color[2] * 255;
	backEnd.color2D[3] = cmd->color[3] * 255;

	return (const void*)(cmd + 1);
}

/*
=============
RB_StretchPic
=============
*/
const void* RB_StretchPic(const void* data) {
	const stretchPicCommand_t* cmd;
	shader_t* shader;
	int numVerts, numIndexes;

	cmd = (const stretchPicCommand_t*)data;

	if(glRefConfig.framebufferObject) FBO_Bind(tr.renderFbo);

	RB_SetGL2D();

	shader = cmd->shader;
	if(shader != tess.shader) {
		if(tess.numIndexes) {
			RB_EndSurface();
		}
		backEnd.currentEntity = &backEnd.entity2D;
		RB_BeginSurface(shader, 0, false, vec3_origin, 0.0f);
	}

	RB_CHECKOVERFLOW(4, 6);
	numVerts = tess.numVertexes;
	numIndexes = tess.numIndexes;

	tess.numVertexes += 4;
	tess.numIndexes += 6;

	tess.indexes[numIndexes] = numVerts + 3;
	tess.indexes[numIndexes + 1] = numVerts + 0;
	tess.indexes[numIndexes + 2] = numVerts + 2;
	tess.indexes[numIndexes + 3] = numVerts + 2;
	tess.indexes[numIndexes + 4] = numVerts + 0;
	tess.indexes[numIndexes + 5] = numVerts + 1;

	{
		uint16_t color[4];

		VectorScale4(backEnd.color2D, 257, color);

		VectorCopy4(color, tess.color[numVerts]);
		VectorCopy4(color, tess.color[numVerts + 1]);
		VectorCopy4(color, tess.color[numVerts + 2]);
		VectorCopy4(color, tess.color[numVerts + 3]);
	}

	tess.xyz[numVerts][0] = cmd->x;
	tess.xyz[numVerts][1] = cmd->y;
	tess.xyz[numVerts][2] = 0;

	tess.texCoords[numVerts][0] = cmd->s1;
	tess.texCoords[numVerts][1] = cmd->t1;

	tess.xyz[numVerts + 1][0] = cmd->x + cmd->w;
	tess.xyz[numVerts + 1][1] = cmd->y;
	tess.xyz[numVerts + 1][2] = 0;

	tess.texCoords[numVerts + 1][0] = cmd->s2;
	tess.texCoords[numVerts + 1][1] = cmd->t1;

	tess.xyz[numVerts + 2][0] = cmd->x + cmd->w;
	tess.xyz[numVerts + 2][1] = cmd->y + cmd->h;
	tess.xyz[numVerts + 2][2] = 0;

	tess.texCoords[numVerts + 2][0] = cmd->s2;
	tess.texCoords[numVerts + 2][1] = cmd->t2;

	tess.xyz[numVerts + 3][0] = cmd->x;
	tess.xyz[numVerts + 3][1] = cmd->y + cmd->h;
	tess.xyz[numVerts + 3][2] = 0;

	tess.texCoords[numVerts + 3][0] = cmd->s1;
	tess.texCoords[numVerts + 3][1] = cmd->t2;

	return (const void*)(cmd + 1);
}

/*
==============================================================================

HARDWARE OCCLUSION QUERIES (func_occlusion)

Кадр N (бэкенд): мир уже нарисован -> AABB-боксы рисуются в глубину без записи
цвета/глубины, на каждый объект один запрос (небо -> группы -> вода).
Кадр N+1 (начало кадра): результаты читаются и превращаются в битовую маску
скрытых групп, флаг "небо не видно" и флаги скрытой воды. Фронтенд кадра N+1
фильтрует по ним поверхности так же, как по occlusionMask.

Правила, которые держат картинку без дыр:
  - объект, чей бокс вне фрустума или внутри которого камера, НЕ тестируется и считается видимым (неизвестно = рисуем);
  - объект скрывается только после OCC_KEEP_FRAMES+1 подряд кадров "не виден", а проявляется сразу по первому положительному результату;
  - фильтр действует ТОЛЬКО на основной вид игрока (R_SetupViewRules): зеркала, отражения, кубмапы, тени и скайбокс смотрят из других камер, для них результат игрока неверен.
==============================================================================
*/

#define OCC_CAMERA_MARGIN 8.0f  // камера ближе этого к боксу = внутри (ближняя плоскость отсекает грани)

void R_OcclusionResetState(void) {
	occlusionState_t* occ = &tr.occlusion;
	int i;

	OccGroupMask_Clear(&occ->hiddenMask);
	occ->skyHidden = false;
	Com_Memset(occ->specialHidden, 0, sizeof(occ->specialHidden));

	for(i = 0; i < OCC_NUM_OBJECTS; i++) {
		occ->keep[i] = OCC_KEEP_FRAMES + 1;
		occ->stateFrame[i] = 0;
	}

	for(i = 0; i < OCC_QUERY_SLOTS; i++) occ->slotPending[i] = false;
	occ->nextSlot = 0;
	occ->lastIssueFrame = -1;
}

static void R_OcclusionUpdateMasks(void) {
	occlusionState_t* occ = &tr.occlusion;
	const world_t* w = tr.world;
	int i;

	OccGroupMask_Clear(&occ->hiddenMask);
	for(i = 0; i < w->numOccGroups; i++) {
		if(!occ->keep[OCC_OBJ_GROUP0 + i]) OccGroupMask_Set(&occ->hiddenMask, i);
	}

	occ->skyHidden = w->hasSkybox && w->occSky.numBoxes > 0 && !occ->keep[OCC_OBJ_SKY];

	for(i = 0; i < w->numOccSpecial; i++) {
		occ->specialHidden[i] = !occ->keep[OCC_OBJ_SPECIAL0 + i];
	}
}

/*
Читает результаты слота. block = true ждёт GPU (r_occlusionAsync 0), иначе, если GPU ещё
не закончил, возвращает false и оставляет прежнее состояние. Результат применяется,
только если он новее состояния объекта (объект мог быть уже помечен видимым без запроса).
*/
static bool R_OcclusionCollect(int slot, bool block) {
	occlusionState_t* occ = &tr.occlusion;
	int obj;

	if(!occ->slotPending[slot]) return true;

	if(!block) {
		GLint available = 0;
		qglGetQueryObjectiv(occ->queries[slot][occ->slotLast[slot]], GL_QUERY_RESULT_AVAILABLE, &available);
		if(!available) return false;
	}

	for(obj = 0; obj < OCC_NUM_OBJECTS; obj++) {
		GLuint samples = 0;

		if(!occ->slotIssued[slot][obj]) continue;

		qglGetQueryObjectuiv(occ->queries[slot][obj], GL_QUERY_RESULT, &samples);

		if(occ->slotFrame[slot] <= occ->stateFrame[obj]) continue;
		occ->stateFrame[obj] = occ->slotFrame[slot];

		if(samples > 0) {
			occ->keep[obj] = OCC_KEEP_FRAMES + 1;
		} else if(occ->keep[obj] > 0) {
			occ->keep[obj]--;
		}
	}

	occ->slotPending[slot] = false;
	return true;
}

/*
Начало кадра (RE_BeginFrame). Предыдущий кадр уже целиком выполнен бэкендом.
*/
void R_OcclusionBeginFrame(void) {
	occlusionState_t* occ = &tr.occlusion;
	const world_t* w = tr.world;
	bool want;
	int k;

	want = r_occlusion && r_occlusion->integer && glRefConfig.occlusionQuery && occ->queriesReady && w && w->occVao && (w->numOccGroups > 0 || w->occSky.numBoxes > 0 || w->numOccSpecial > 0);

	if(!want) {
		if(occ->active) {
			occ->active = false;
			R_OcclusionResetState();
		}
		return;
	}

	if(!occ->active) {
		R_OcclusionResetState();
		occ->active = true;
	}

	// самый старый слот первым: nextSlot — тот, что будет перезаписан следующим
	for(k = 0; k < OCC_QUERY_SLOTS; k++) {
		if(!R_OcclusionCollect((occ->nextSlot + k) % OCC_QUERY_SLOTS, false)) break;
	}

	R_OcclusionUpdateMasks();
}

bool R_OcclusionSkyHidden(void) { return tr.occlusion.active && tr.occlusion.skyHidden; }

bool R_OcclusionWaterHidden(const msurface_t* surf) {
	if(surf->occlusionSlot < 0 || !(tr.viewParms.flags & VPF_OCCLUSIONTEST)) return false;
	return tr.occlusion.specialHidden[surf->occlusionSlot] != 0;
}

bool R_OcclusionPortalHidden(const surfaceType_t* surface) {
	const world_t* w = tr.world;
	int i;

	if(!(tr.viewParms.flags & VPF_OCCLUSIONTEST) || !w) return false;

	for(i = 0; i < w->numOccSpecial; i++) {
		if(w->occSpecialSurf[i]->data == surface) return tr.occlusion.specialHidden[i] != 0;
	}
	return false;
}

/*
Нужно ли вообще тестировать объект в этом кадре: камера не внутри ни одного из его боксов
(иначе видны только задние грани, результат бессмыслен) и хотя бы один бокс в фрустуме.
*/
static bool RB_OcclusionRangeTestable(const world_t* w, const occRange_t* range, const vec3_t eye, int numPlanes) {
	bool anyInFrustum = false;
	int i, j;

	for(i = 0; i < range->numBoxes; i++) {
		const vec3_t* box = w->occBoxes[range->firstBox + i];

		if(eye[0] >= box[0][0] - OCC_CAMERA_MARGIN && eye[0] <= box[1][0] + OCC_CAMERA_MARGIN && eye[1] >= box[0][1] - OCC_CAMERA_MARGIN && eye[1] <= box[1][1] + OCC_CAMERA_MARGIN && eye[2] >= box[0][2] - OCC_CAMERA_MARGIN && eye[2] <= box[1][2] + OCC_CAMERA_MARGIN) {
			return false;
		}

		if(!anyInFrustum) {
			for(j = 0; j < numPlanes; j++) {
				if(BoxOnPlaneSide((float*)box[0], (float*)box[1], &backEnd.viewParms.frustum[j]) == 2) break;
			}
			if(j == numPlanes) anyInFrustum = true;
		}
	}

	return anyInFrustum;
}

static void RB_OcclusionTestObject(const world_t* w, int obj, const occRange_t* range, int slot, int frame, const vec3_t eye, int numPlanes) {
	occlusionState_t* occ = &tr.occlusion;

	if(range->numBoxes <= 0) return;

	if(!RB_OcclusionRangeTestable(w, range, eye, numPlanes)) {
		// результат неизвестен — считаем видимым, более старые результаты не должны это перебить
		occ->keep[obj] = OCC_KEEP_FRAMES + 1;
		occ->stateFrame[obj] = frame;
		return;
	}

	qglBeginQuery(glRefConfig.occlusionQueryTarget, occ->queries[slot][obj]);
	qglDrawElements(GL_TRIANGLES, range->numIndexes, GL_INDEX_TYPE, BUFFER_OFFSET(range->firstIndex * sizeof(glIndex_t)));
	qglEndQuery(glRefConfig.occlusionQueryTarget);

	occ->slotIssued[slot][obj] = 1;
	occ->slotLast[slot] = obj;
}

/*
Вызывается из RB_DrawSurfs сразу после отрисовки мира основного вида (глубина заполнена).
*/
void RB_OcclusionTest(void) {
	occlusionState_t* occ = &tr.occlusion;
	const world_t* w = tr.world;
	const viewParms_t* vp = &backEnd.viewParms;
	int frame = vp->frameCount;
	int slot, numPlanes, i;
	vec3_t eye;
	mat4_t mvp;

	if(!occ->active || !w || !w->occVao) return;
	if(!(vp->flags & VPF_OCCLUSIONTEST) || (backEnd.refdef.rdflags & RDF_NOWORLDMODEL)) return;

	// одна серия запросов на кадр, даже если мир рисуется несколькими сценами
	if(occ->lastIssueFrame == frame) return;
	occ->lastIssueFrame = frame;

	slot = occ->nextSlot;
	occ->nextSlot = (slot + 1) % OCC_QUERY_SLOTS;
	occ->slotPending[slot] = false;  // результат, который не успели прочитать за 2 кадра, выбрасываем
	occ->slotFrame[slot] = frame;
	occ->slotLast[slot] = -1;
	Com_Memset(occ->slotIssued[slot], 0, sizeof(occ->slotIssued[slot]));

	VectorCopy(vp->or.origin, eye);
	numPlanes = (vp->flags & VPF_FARPLANEFRUSTUM) ? 5 : 4;

	Mat4Multiply(backEnd.viewParms.projectionMatrix, backEnd.viewParms.world.modelMatrix, mvp);

	// цвет и глубина не пишутся, depth test обычный (LEQUAL), без culling: бокс считается видимым
	// с любой стороны
	GL_State(0);
	GL_Cull(CT_TWO_SIDED);
	qglDepthRange(0, 1);
	qglColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

	GLSL_BindProgram(&tr.occlusionShader);
	GLSL_SetUniformMat4(&tr.occlusionShader, UNIFORM_MODELVIEWPROJECTIONMATRIX, mvp);
	R_BindVao(w->occVao);

	// 1. небо первым: 3D-скайбокс — самый тяжёлый проход кадра
	if(w->hasSkybox) RB_OcclusionTestObject(w, OCC_OBJ_SKY, &w->occSky, slot, frame, eye, numPlanes);

	// 2. все AABB групп func_occlusion
	for(i = 0; i < w->numOccGroups; i++) {
		RB_OcclusionTestObject(w, OCC_OBJ_GROUP0 + i, &w->occGroups[i], slot, frame, eye, numPlanes);
	}

	// 3. отдельные водные поверхности — только те, что не отсёк ни один AABB группы
	for(i = 0; i < w->numOccSpecial; i++) {
		const msurface_t* surf = w->occSpecialSurf[i];

		if(OccGroupMask_IsFullyHidden(&surf->occlusionMask, &occ->hiddenMask)) {
			// поверхность уже скрыта группой и в кадре не рисуется: состояние неизвестно -> видимое
			occ->keep[OCC_OBJ_SPECIAL0 + i] = OCC_KEEP_FRAMES + 1;
			occ->stateFrame[OCC_OBJ_SPECIAL0 + i] = frame;
			continue;
		}

		RB_OcclusionTestObject(w, OCC_OBJ_SPECIAL0 + i, &w->occSpecial[i], slot, frame, eye, numPlanes);
	}

	qglColorMask(!backEnd.colorMask[0], !backEnd.colorMask[1], !backEnd.colorMask[2], !backEnd.colorMask[3]);

	occ->slotPending[slot] = occ->slotLast[slot] >= 0;

	// r_occlusionAsync 0: ждём GPU прямо сейчас (простой конвейера, но самый свежий результат)
	if(occ->slotPending[slot] && r_occlusionAsync && !r_occlusionAsync->integer) R_OcclusionCollect(slot, true);
}

/*
=============
RB_DrawSurfs

=============
*/
const void* RB_DrawSurfs(const void* data) {
	const drawSurfsCommand_t* cmd;
	bool isDlightShadowView;
	bool isShadowView;

	// finish any 2D drawing if needed
	if(tess.numIndexes) {
		RB_EndSurface();
	}

	cmd = (const drawSurfsCommand_t*)data;

#ifdef PROFILER_ENABLED
	double viewStartUs = 0.0;
	int snapSurfaces = 0, snapBatches = 0, snapShaders = 0, snapBinds = 0, snapReplays = 0, snapReplaySurfs = 0, snapRecords = 0, snapIndexes = 0;
	int viewFlags = cmd->viewParms.flags;
	const char* viewFbo = cmd->viewParms.targetFbo ? cmd->viewParms.targetFbo->name : "screen";
	double snapDrawListUs = s_traceDrawListUs;
	if(s_traceActive) {
		viewStartUs = RB_MicrosNow();
		snapSurfaces = backEnd.pc.c_surfaces;
		snapBatches = backEnd.pc.c_surfBatches;
		snapShaders = backEnd.pc.c_shaders;
		snapBinds = backEnd.pc.c_glslShaderBinds;
		snapReplays = backEnd.pc.c_runReplays;
		snapReplaySurfs = backEnd.pc.c_runReplaySurfs;
		snapRecords = backEnd.pc.c_runRecords;
		snapIndexes = backEnd.pc.c_totalIndexes;
	}
#endif

	backEnd.refdef = cmd->refdef;
	backEnd.viewParms = cmd->viewParms;

	isShadowView = !!(backEnd.viewParms.flags & VPF_DEPTHSHADOW);
	isDlightShadowView = isShadowView && backEnd.viewParms.targetFbo == tr.dlightShadowFbo;

	// clear the z buffer, set the modelview, etc
	RB_BeginDrawingView();

	if(glRefConfig.framebufferObject && (backEnd.viewParms.flags & VPF_DEPTHCLAMP) && glRefConfig.depthClamp) {
		qglEnable(GL_DEPTH_CLAMP);
	}

	if(glRefConfig.framebufferObject && !(backEnd.refdef.rdflags & RDF_NOWORLDMODEL) && !isDlightShadowView && (isShadowView || (r_depthPrepass->integer && (backEnd.viewParms.flags & VPF_USESUNLIGHT)))) {
		FBO_t* oldFbo = glState.currentFBO;
		vec4_t viewInfo;

		VectorSet4(viewInfo, backEnd.viewParms.zFar, backEnd.viewParms.zFar, r_shadowReceiverBias ? Com_Clamp(0.0f, 8.0f, r_shadowReceiverBias->value) : 0.1f, 0.0f);

		backEnd.depthFill = true;
		qglColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

		if(isShadowView) {
			qglEnable(GL_POLYGON_OFFSET_FILL);
			qglPolygonOffset(2.0f, 4.0f);
		}

		RB_RenderDrawSurfList(cmd->worldCache, cmd->worldCache ? cmd->worldCache->drawSurfs : NULL, cmd->worldCache ? cmd->worldCache->numDrawSurfs : 0, cmd->drawSurfs, cmd->numDrawSurfs);

		if(isShadowView) {
			qglDisable(GL_POLYGON_OFFSET_FILL);
		}

		qglColorMask(!backEnd.colorMask[0], !backEnd.colorMask[1], !backEnd.colorMask[2], !backEnd.colorMask[3]);
		backEnd.depthFill = false;

		if(!isShadowView) {
			if(r_shadows->integer && backEnd.viewParms.flags & VPF_USESUNLIGHT) {
				if(tr.msaaResolveFbo) {
					// If we're using multisampling, resolve the depth first
					FBO_FastBlit(tr.renderFbo, NULL, tr.msaaResolveFbo, NULL, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
				} else if(tr.renderFbo == NULL && tr.renderDepthImage) {
					// If we're rendering directly to the screen, copy the depth to a texture
					// This is incredibly slow on Intel Graphics, so just skip it on there
					if(!glRefConfig.intelGraphics) qglCopyTextureSubImage2DEXT(tr.renderDepthImage->texnum, GL_TEXTURE_2D, 0, 0, 0, 0, 0, glConfig.vidWidth, glConfig.vidHeight);
				}

				vec4_t quadVerts[4];
				vec2_t texCoords[4];
				vec4_t box;

				FBO_Bind(tr.screenShadowFbo);

				box[0] = backEnd.viewParms.viewportX * tr.screenShadowFbo->width / (float)glConfig.vidWidth;
				box[1] = backEnd.viewParms.viewportY * tr.screenShadowFbo->height / (float)glConfig.vidHeight;
				box[2] = backEnd.viewParms.viewportWidth * tr.screenShadowFbo->width / (float)glConfig.vidWidth;
				box[3] = backEnd.viewParms.viewportHeight * tr.screenShadowFbo->height / (float)glConfig.vidHeight;

				qglViewport(box[0], box[1], box[2], box[3]);
				qglScissor(box[0], box[1], box[2], box[3]);

				box[0] = backEnd.viewParms.viewportX / (float)glConfig.vidWidth;
				box[1] = backEnd.viewParms.viewportY / (float)glConfig.vidHeight;
				box[2] = box[0] + backEnd.viewParms.viewportWidth / (float)glConfig.vidWidth;
				box[3] = box[1] + backEnd.viewParms.viewportHeight / (float)glConfig.vidHeight;

				texCoords[0][0] = box[0];
				texCoords[0][1] = box[3];
				texCoords[1][0] = box[2];
				texCoords[1][1] = box[3];
				texCoords[2][0] = box[2];
				texCoords[2][1] = box[1];
				texCoords[3][0] = box[0];
				texCoords[3][1] = box[1];

				box[0] = -1.0f;
				box[1] = -1.0f;
				box[2] = 1.0f;
				box[3] = 1.0f;

				VectorSet4(quadVerts[0], box[0], box[3], 0, 1);
				VectorSet4(quadVerts[1], box[2], box[3], 0, 1);
				VectorSet4(quadVerts[2], box[2], box[1], 0, 1);
				VectorSet4(quadVerts[3], box[0], box[1], 0, 1);

				GL_State(GLS_DEPTHTEST_DISABLE);

				GLSL_BindProgram(&tr.shadowmaskShader);

				GL_BindToTMU(tr.renderDepthImage, TB_COLORMAP);

				GL_BindToTMU(tr.sunShadowDepthImage[0], TB_SHADOWMAP);
				GL_BindToTMU(tr.sunShadowDepthImage[1], TB_SHADOWMAP2);
				GL_BindToTMU(tr.sunShadowDepthImage[2], TB_SHADOWMAP3);
				GL_BindToTMU(tr.sunShadowDepthImage[3], TB_SHADOWMAP4);

				GLSL_SetUniformMat4(&tr.shadowmaskShader, UNIFORM_SHADOWMVP, backEnd.refdef.sunShadowMvp[0]);
				GLSL_SetUniformMat4(&tr.shadowmaskShader, UNIFORM_SHADOWMVP2, backEnd.refdef.sunShadowMvp[1]);
				GLSL_SetUniformMat4(&tr.shadowmaskShader, UNIFORM_SHADOWMVP3, backEnd.refdef.sunShadowMvp[2]);
				GLSL_SetUniformMat4(&tr.shadowmaskShader, UNIFORM_SHADOWMVP4, backEnd.refdef.sunShadowMvp[3]);

				GLSL_SetUniformVec3(&tr.shadowmaskShader, UNIFORM_VIEWORIGIN, backEnd.refdef.vieworg);
				{
					vec3_t viewVector;

					float zmax = backEnd.viewParms.zFar;
					float ymax = zmax * tan(backEnd.viewParms.fovY * M_PI / 360.0f);
					float xmax = zmax * tan(backEnd.viewParms.fovX * M_PI / 360.0f);

					VectorScale(backEnd.refdef.viewaxis[0], zmax, viewVector);
					GLSL_SetUniformVec3(&tr.shadowmaskShader, UNIFORM_VIEWFORWARD, viewVector);
					VectorScale(backEnd.refdef.viewaxis[1], xmax, viewVector);
					GLSL_SetUniformVec3(&tr.shadowmaskShader, UNIFORM_VIEWLEFT, viewVector);
					VectorScale(backEnd.refdef.viewaxis[2], ymax, viewVector);
					GLSL_SetUniformVec3(&tr.shadowmaskShader, UNIFORM_VIEWUP, viewVector);

					GLSL_SetUniformVec4(&tr.shadowmaskShader, UNIFORM_VIEWINFO, viewInfo);
				}

				RB_InstantQuad2(quadVerts, texCoords);  //, color, shaderProgram, invTexRes);
			}
		}

		// reset viewport and scissor
		FBO_Bind(oldFbo);
		SetViewportAndScissor();
	}

	if(glRefConfig.framebufferObject && (backEnd.viewParms.flags & VPF_DEPTHCLAMP) && glRefConfig.depthClamp) {
		qglDisable(GL_DEPTH_CLAMP);
	}

	if(isDlightShadowView) {
		qglColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
		RB_RenderDrawSurfList(cmd->worldCache, cmd->worldCache ? cmd->worldCache->drawSurfs : NULL, cmd->worldCache ? cmd->worldCache->numDrawSurfs : 0, cmd->drawSurfs, cmd->numDrawSurfs);
		qglColorMask(!backEnd.colorMask[0], !backEnd.colorMask[1], !backEnd.colorMask[2], !backEnd.colorMask[3]);
	} else if(!isShadowView) {
		RB_RenderDrawSurfList(cmd->worldCache, cmd->worldCache ? cmd->worldCache->drawSurfs : NULL, cmd->worldCache ? cmd->worldCache->numDrawSurfs : 0, cmd->drawSurfs, cmd->numDrawSurfs);

		// func_occlusion: мир основного вида уже в глубине — ставим запросы по AABB
		if(backEnd.viewParms.flags & VPF_OCCLUSIONTEST) RB_OcclusionTest();
	}

	{
		bool skyboxActive = tr.world && tr.world->hasSkybox && r_3dsky->integer && !(backEnd.refdef.rdflags & RDF_NOWORLDMODEL) && !(backEnd.viewParms.flags & VPF_SKYSKIPPED);
		bool occlusionPass = skyboxActive ? (backEnd.viewParms.flags & VPF_SKYDRAWN) != 0 : !(backEnd.viewParms.flags & VPF_SKYBOX3D);

		if(glRefConfig.framebufferObject && r_sunRays->integer && occlusionPass) {
			FBO_t* oldFbo = glState.currentFBO;
			FBO_Bind(tr.sunRaysFbo);

			qglClearColor(0.0f, 0.0f, 0.0f, 1.0f);
			qglClear(GL_COLOR_BUFFER_BIT);

			if(glRefConfig.occlusionQuery) {
				tr.sunFlareQueryActive[tr.sunFlareQueryIndex] = true;
				qglBeginQuery(glRefConfig.occlusionQueryTarget, tr.sunFlareQuery[tr.sunFlareQueryIndex]);
			}

			if(backEnd.viewParms.flags & VPF_SKYDRAWN) backEnd.skyRenderedThisView = true;

			RB_DrawSun(r_sunRaysStrength->value, tr.sunShader);

			if(glRefConfig.occlusionQuery) {
				qglEndQuery(glRefConfig.occlusionQueryTarget);
			}

			FBO_Bind(oldFbo);
		}
	}

	if(glRefConfig.framebufferObject && tr.renderCubeFbo && backEnd.viewParms.targetFbo == tr.renderCubeFbo) {
		cubemap_t* cubemap = tr.cubemap;

		FBO_Bind(NULL);
		if(cubemap && cubemap->image) qglGenerateTextureMipmapEXT(cubemap->image->texnum, GL_TEXTURE_CUBE_MAP);
	}

	// planar water reflection: mipmaps are used for the roughness blur
	if(glRefConfig.framebufferObject && tr.waterReflectionFbo && backEnd.viewParms.targetFbo == tr.waterReflectionFbo) {
		FBO_Bind(NULL);
		if(tr.waterReflectionImage) qglGenerateTextureMipmapEXT(tr.waterReflectionImage->texnum, GL_TEXTURE_2D);
	}

	// FIXME? backEnd.viewParms doesn't get properly initialized for 2D drawing.
	// reflected render passes set isReflected = true. Clear it here to prevent it from leaking
	// to 2D drawing and causing the loading screen to be culled.
	backEnd.viewParms.isReflected = false;
	backEnd.viewParms.flags = 0;

#ifdef PROFILER_ENABLED
	if(s_traceActive) {
		char flagsStr[128];
		double viewUs = RB_MicrosNow() - viewStartUs;
		s_traceViewsUs += viewUs;
		RB_TraceFlagsString(viewFlags, flagsStr, sizeof(flagsStr));
		ri.Printf(PRINT_ALL, "[backend] view %d: %.2f ms (drawlist %.2f) | world %d + transient %d | surfs drawn %d, batches %d, shaders(draws) %d, glsl binds %d | replay runs %d (%d surfs), recorded runs %d | tris*passes %d | fbo=%s | %s\n", s_traceViewNum++, viewUs / 1000.0, (s_traceDrawListUs - snapDrawListUs) / 1000.0, cmd->worldCache ? cmd->worldCache->numDrawSurfs : 0, cmd->numDrawSurfs, backEnd.pc.c_surfaces - snapSurfaces, backEnd.pc.c_surfBatches - snapBatches, backEnd.pc.c_shaders - snapShaders, backEnd.pc.c_glslShaderBinds - snapBinds, backEnd.pc.c_runReplays - snapReplays, backEnd.pc.c_runReplaySurfs - snapReplaySurfs, backEnd.pc.c_runRecords - snapRecords, (backEnd.pc.c_totalIndexes - snapIndexes) / 3, viewFbo, flagsStr);
	}
#endif

	R_ReleaseWorldSurfaceCache(cmd->worldCache);

	return (const void*)(cmd + 1);
}

/*
=============
RB_DrawBuffer

=============
*/
const void* RB_DrawBuffer(const void* data) {
	const drawBufferCommand_t* cmd;

	cmd = (const drawBufferCommand_t*)data;

	// finish any 2D drawing if needed
	if(tess.numIndexes) RB_EndSurface();

	if(glRefConfig.framebufferObject) FBO_Bind(NULL);

	qglDrawBuffer(cmd->buffer);

	// clear screen
	if(glRefConfig.framebufferObject && tr.renderFbo) FBO_Bind(tr.renderFbo);

	qglClearColor(0, 0, 0, 1);
	qglClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	return (const void*)(cmd + 1);
}

/*
=============
RB_ClearDepth

=============
*/
const void* RB_ClearDepth(const void* data) {
	const clearDepthCommand_t* cmd = data;

	// finish any 2D drawing if needed
	if(tess.numIndexes) RB_EndSurface();

	if(glRefConfig.framebufferObject) {
		FBO_Bind(tr.renderFbo);
	}

	qglClear(GL_DEPTH_BUFFER_BIT);

	// if we're doing MSAA, clear the depth texture for the resolve buffer
	if(tr.msaaResolveFbo) {
		FBO_Bind(tr.msaaResolveFbo);
		qglClear(GL_DEPTH_BUFFER_BIT);
	}

	return (const void*)(cmd + 1);
}

/*
=============
RB_PresentToScreen

=============
*/
static void RB_PresentToScreen(void) {
	if(!glRefConfig.framebufferObject) return;

	const FBO_t* src = NULL;

	if(tr.renderFbo && tr.renderFbo->colorImage[0]) {
		// texture-backed render FBO
		src = tr.renderFbo;
	} else if(tr.msaaResolveFbo) {
		// Resolving an RGB16F MSAA FBO to the screen messes with the brightness, so resolve to an RGB16F FBO first
		FBO_FastBlit(tr.renderFbo, NULL, tr.msaaResolveFbo, NULL, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		src = tr.msaaResolveFbo;
	}

	if(src) {
		FBO_FastBlit(src, NULL, NULL, NULL, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		return;
	}

	if(tr.renderFbo) {
		FBO_FastBlit(tr.renderFbo, NULL, NULL, NULL, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}
}

/*
=============
RB_SwapBuffers

=============
*/
#ifdef PROFILER_ENABLED
static int s_backEndFrameStart;
#endif

const void* RB_SwapBuffers(const void* data) {
	const swapBuffersCommand_t* cmd;
	PROFILER_TIMER(stageStart);

	// finish any 2D drawing if needed
	if(tess.numIndexes) {
		RB_EndSurface();
	}

	cmd = (const swapBuffersCommand_t*)data;

#ifdef PROFILER_ENABLED
	tr.perfStats.backEndSubmitMsec = ri.Milliseconds() - s_backEndFrameStart;
#endif

#ifdef PROFILER_ENABLED
	if(s_traceActive) {
		double totalUs = RB_MicrosNow() - s_traceFrameStartUs;
		ri.Printf(PRINT_ALL, "[backend] frame submit %.2f ms = views %.2f (of which drawlists %.2f in %d calls) + everything else %.2f (2D/UI, postprocess, occlusion, gamma, readbacks)\n", totalUs / 1000.0, s_traceViewsUs / 1000.0, s_traceDrawListUs / 1000.0, s_traceDrawListCalls, (totalUs - s_traceViewsUs) / 1000.0);
		ri.Printf(PRINT_ALL, "[backend] other commands: 2D stretchpic %.2f ms (%d cmds) | set color %.2f (%d) | clear depth %.2f (%d) | postprocess %.2f (%d) | gamma %.2f (%d) | draw buffer %.2f (%d)\n", s_traceCmdUs[RC_STRETCH_PIC] / 1000.0, s_traceCmdCount[RC_STRETCH_PIC], s_traceCmdUs[RC_SET_COLOR] / 1000.0, s_traceCmdCount[RC_SET_COLOR], s_traceCmdUs[RC_CLEARDEPTH] / 1000.0, s_traceCmdCount[RC_CLEARDEPTH], s_traceCmdUs[RC_POSTPROCESS] / 1000.0, s_traceCmdCount[RC_POSTPROCESS], s_traceCmdUs[RC_GAMMA] / 1000.0, s_traceCmdCount[RC_GAMMA], s_traceCmdUs[RC_DRAW_BUFFER] / 1000.0, s_traceCmdCount[RC_DRAW_BUFFER]);
		ri.Printf(PRINT_ALL, "[backend] postprocess CPU: tonemap %.2f | lut %.2f | bloom %.2f | movement blur %.2f | camera blur %.2f | sun rays %.2f | render scale %.2f ms || sun-flare query wait (GPU sync) %.2f ms\n", s_tracePPUs[0] / 1000.0, s_tracePPUs[1] / 1000.0, s_tracePPUs[2] / 1000.0, s_tracePPUs[3] / 1000.0, s_tracePPUs[4] / 1000.0, s_tracePPUs[5] / 1000.0, s_tracePPUs[6] / 1000.0, rbTraceSunQueryUs / 1000.0);
		{
			// Real GPU time per command (GL_TIME_ELAPSED). The frame is drained first, so reading the results never stalls.
			double gpuTotalUs = 0.0;
			int q;
			qglFinish();
			for(q = 0; q < s_traceNumQueries; q++) {
				GLuint ns = 0;
				qglGetQueryObjectuiv(s_traceQueries[q], GL_QUERY_RESULT, &ns);
				gpuTotalUs += ns / 1000.0;
				if(s_traceQueryCmd[q] == RC_DRAW_SURFS)
					ri.Printf(PRINT_ALL, "[gpu] view %d: %.2f ms\n", s_traceQueryView[q], ns / 1000000.0);
				else
					ri.Printf(PRINT_ALL, "[gpu] %s: %.2f ms\n", s_traceQueryCmd[q] == RC_POSTPROCESS ? "postprocess" : "gamma", ns / 1000000.0);
			}
			ri.Printf(PRINT_ALL, "[gpu] total of timed commands: %.2f ms (2D/UI and the final blit are not included)\n", gpuTotalUs / 1000.0);
		}
		s_traceActive = false;
		ri.Cvar_Set("r_backendViews", "0");
	}
#endif

	PROFILER_BEGIN(stageStart);
	RB_PresentToScreen();
	PROFILER_END(stageStart, backEndPresentMsec);

	PROFILER_BEGIN(stageStart);
	if(!glState.finishCalled) {
		qglFinish();
	}
	PROFILER_END(stageStart, backEndFinishMsec);

	PROFILER_BEGIN(stageStart);
	GLimp_EndFrame();
	PROFILER_END(stageStart, backEndSwapMsec);

	backEnd.projection2D = false;

	return (const void*)(cmd + 1);
}

/*
=============
RB_PostProcess
=============
*/
const void* RB_PostProcess(const void* data) {
	const postProcessCommand_t* cmd = data;
	FBO_t *srcFbo, *dstFbo;
	ivec4_t srcBox, dstBox;
	bool autoExposure;
	bool screenEffectsAllowed;

	// finish any 2D drawing if needed
	if(tess.numIndexes) RB_EndSurface();

	if(!glRefConfig.framebufferObject) {
		// do nothing
		return (const void*)(cmd + 1);
	}

	if(cmd) {
		backEnd.refdef = cmd->refdef;
		backEnd.viewParms = cmd->viewParms;
	}

	srcFbo = tr.renderFbo;
	dstFbo = tr.renderFbo;
	screenEffectsAllowed = !(backEnd.viewParms.flags & (VPF_CUBEMAP | VPF_WATERREFLECTION | VPF_SKYBOX3D));

	if(tr.msaaResolveFbo) {
		// Resolve the MSAA before anything else
		// Can't resolve just part of the MSAA FBO, so multiple views will suffer a performance hit here
		FBO_FastBlit(tr.renderFbo, NULL, tr.msaaResolveFbo, NULL, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
		srcFbo = tr.msaaResolveFbo;
	}

	dstBox[0] = backEnd.viewParms.viewportX;
	dstBox[1] = backEnd.viewParms.viewportY;
	dstBox[2] = backEnd.viewParms.viewportWidth;
	dstBox[3] = backEnd.viewParms.viewportHeight;

	srcBox[0] = backEnd.viewParms.viewportX;
	srcBox[1] = backEnd.viewParms.viewportY;
	srcBox[2] = backEnd.viewParms.viewportWidth;
	srcBox[3] = backEnd.viewParms.viewportHeight;

	if(srcFbo) {
		/* Bloom is accumulated in scene-linear space before tone mapping. */
		RB_Bloom(srcFbo, srcBox, srcFbo, srcBox);


		// Tone mapping is a post-process choice, independent of the precision
		// used by the scene render target (r_hdr). It can also be used on RGBA8.
		if(r_toneMapping->integer) {
			autoExposure = r_autoExposure->integer;

			// Use an intermediate FBO because it can't blit to the same FBO directly
			// and can't read from an MSAA dstFbo later.
			RB_ToneMap(srcFbo, srcBox, tr.screenScratchFbo, srcBox, autoExposure);
			FBO_FastBlit(tr.screenScratchFbo, srcBox, srcFbo, srcBox, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		}

		if(RB_LUT(srcFbo, srcBox, tr.screenScratchFbo, srcBox)) {
			FBO_FastBlit(tr.screenScratchFbo, srcBox, srcFbo, srcBox, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		}

		RB_MovementBlur(srcFbo, srcBox, srcFbo, srcBox);
		RB_CameraMotionBlur(srcFbo, srcBox, srcFbo, srcBox);
	}

	if(r_sunRays->integer) RB_SunRays(srcFbo, srcBox, srcFbo, srcBox);

	if(srcFbo && screenEffectsAllowed) RB_Vignette(srcFbo, srcBox);

	// RB_BokehBlur(srcFbo, srcBox, srcFbo, srcBox, backEnd.refdef.blurFactor); // TODO: blur pass or blur ui

	if(srcFbo != dstFbo) FBO_FastBlit(srcFbo, srcBox, dstFbo, dstBox, GL_COLOR_BUFFER_BIT, GL_NEAREST);

	if(r_renderScale && r_renderScale->integer < 100 && dstFbo && tr.screenScratchFbo) {
		ivec4_t fullBox, scaledBox;

		scaledBox[0] = backEnd.viewParms.viewportX;
		scaledBox[1] = backEnd.viewParms.viewportY;
		scaledBox[2] = backEnd.viewParms.viewportWidth;
		scaledBox[3] = backEnd.viewParms.viewportHeight;

		fullBox[0] = backEnd.refdef.x;
		fullBox[1] = glConfig.vidHeight - (backEnd.refdef.y + backEnd.refdef.height);
		fullBox[2] = backEnd.refdef.width;
		fullBox[3] = backEnd.refdef.height;

		FBO_FastBlit(dstFbo, scaledBox, tr.screenScratchFbo, fullBox, GL_COLOR_BUFFER_BIT, GL_LINEAR);
		FBO_FastBlit(tr.screenScratchFbo, fullBox, dstFbo, fullBox, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	}

	// if(0) {
	//	ivec4_t dstBox2;
	//	VectorSet4(dstBox2, 0, glConfig.vidHeight - 128, 128, 128);
	//	FBO_BlitFromTexture(tr.sunShadowDepthImage[0], NULL, NULL, dstFbo, dstBox2, NULL, NULL, 0);
	//	VectorSet4(dstBox2, 128, glConfig.vidHeight - 128, 128, 128);
	//	FBO_BlitFromTexture(tr.sunShadowDepthImage[1], NULL, NULL, dstFbo, dstBox2, NULL, NULL, 0);
	//	VectorSet4(dstBox2, 256, glConfig.vidHeight - 128, 128, 128);
	//	FBO_BlitFromTexture(tr.sunShadowDepthImage[2], NULL, NULL, dstFbo, dstBox2, NULL, NULL, 0);
	//	VectorSet4(dstBox2, 384, glConfig.vidHeight - 128, 128, 128);
	//	FBO_BlitFromTexture(tr.sunShadowDepthImage[3], NULL, NULL, dstFbo, dstBox2, NULL, NULL, 0);
	// }

	// if(0) {
	//	ivec4_t dstBox2;
	//	VectorSet4(dstBox2, 256, glConfig.vidHeight - 256, 256, 256);
	//	FBO_BlitFromTexture(tr.renderDepthImage, NULL, NULL, dstFbo, dstBox2, NULL, NULL, 0);
	//	VectorSet4(dstBox2, 512, glConfig.vidHeight - 256, 256, 256);
	//	FBO_BlitFromTexture(tr.screenShadowImage, NULL, NULL, dstFbo, dstBox2, NULL, NULL, 0);
	// }

	// if(0) {
	//	ivec4_t dstBox2;
	//	VectorSet4(dstBox2, 256, glConfig.vidHeight - 256, 256, 256);
	//	FBO_BlitFromTexture(tr.sunRaysImage, NULL, NULL, dstFbo, dstBox2, NULL, NULL, 0);
	// }

	return (const void*)(cmd + 1);
}

/*
=============
RB_GammaCommand
=============
*/
const void* RB_GammaCommand(const void* data) {
	const gammaCommand_t* cmd = data;
	ivec4_t box;

	// finish any 2D drawing if needed
	if(tess.numIndexes) RB_EndSurface();

	if(!glRefConfig.framebufferObject) {
		// do nothing
		return (const void*)(cmd + 1);
	}

	if(r_gamma->value != 1.0f) {
		VectorSet4(box, 0, 0, glConfig.vidWidth, glConfig.vidHeight);

		RB_Gamma(tr.renderFbo, box, tr.screenScratchFbo, box);

		FBO_FastBlit(tr.screenScratchFbo, box, tr.renderFbo, box, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}

	return (const void*)(cmd + 1);
}

/*
====================
RB_ExecuteRenderCommands
====================
*/
void RB_ExecuteRenderCommands(const void* data) {
	int t1, t2;

	t1 = ri.Milliseconds();
#ifdef PROFILER_ENABLED
	s_backEndFrameStart = t1;
	if(!r_backendViews->integer) {
		s_traceArmFrame = 0;
	} else if(!s_traceActive && s_traceArmFrame == 0) {
		// r_backendViews N (N > 1): wait N frames so the console can be closed before the capture
		s_traceArmFrame = tr.frameCount + (r_backendViews->integer > 1 ? r_backendViews->integer : 0) + 1;
	}
	if(r_backendViews->integer && !s_traceActive && tr.frameCount >= s_traceArmFrame) {
		s_traceArmFrame = 0;
		s_traceNumQueries = 0;
		rbTraceSunQueryUs = 0.0;
		Com_Memset(s_tracePPUs, 0, sizeof(s_tracePPUs));
		s_traceActive = true;
		s_traceViewNum = 0;
		s_traceViewsUs = 0.0;
		s_traceDrawListUs = 0.0;
		s_traceDrawListCalls = 0;
		Com_Memset(s_traceCmdUs, 0, sizeof(s_traceCmdUs));
		Com_Memset(s_traceCmdCount, 0, sizeof(s_traceCmdCount));
		s_traceFrameStartUs = RB_MicrosNow();
	}
#endif

	while(1) {
#ifdef PROFILER_ENABLED
		int traceCmdId;
		double traceCmdStartUs;
		bool traceGpuTimed = false;
#endif
		data = PADP(data, sizeof(void*));

#ifdef PROFILER_ENABLED
		traceCmdId = *(const int*)data;
		traceCmdStartUs = s_traceActive ? RB_MicrosNow() : 0.0;
		if(s_traceActive && (traceCmdId == RC_DRAW_SURFS || traceCmdId == RC_POSTPROCESS || traceCmdId == RC_GAMMA) && s_traceNumQueries < TRACE_MAX_GPU_QUERIES) {
			if(!s_traceQueriesInit) {
				qglGenQueries(TRACE_MAX_GPU_QUERIES, s_traceQueries);
				s_traceQueriesInit = true;
			}
			qglBeginQuery(GL_TIME_ELAPSED, s_traceQueries[s_traceNumQueries]);
			s_traceQueryCmd[s_traceNumQueries] = traceCmdId;
			s_traceQueryView[s_traceNumQueries] = (traceCmdId == RC_DRAW_SURFS) ? s_traceViewNum : -1;
			traceGpuTimed = true;
		}
#endif

		switch(*(const int*)data) {
			case RC_SET_COLOR: data = RB_SetColor(data); break;
			case RC_STRETCH_PIC: data = RB_StretchPic(data); break;
			case RC_DRAW_SURFS: data = RB_DrawSurfs(data); break;
			case RC_DRAW_BUFFER: data = RB_DrawBuffer(data); break;
			case RC_SWAP_BUFFERS: data = RB_SwapBuffers(data); break;
			case RC_SCREENSHOT: data = RB_TakeScreenshotCmd(data); break;
			case RC_VIDEOFRAME: data = RB_TakeVideoFrameCmd(data); break;
			case RC_CLEARDEPTH: data = RB_ClearDepth(data); break;
			case RC_POSTPROCESS: data = RB_PostProcess(data); break;
			case RC_GAMMA: data = RB_GammaCommand(data); break;
			case RC_END_OF_LIST:
			default:
				// finish any 2D drawing if needed
				if(tess.numIndexes) RB_EndSurface();

				// stop rendering
				t2 = ri.Milliseconds();
				backEnd.pc.msec = t2 - t1;
				return;
		}

#ifdef PROFILER_ENABLED
		if(traceGpuTimed) {
			qglEndQuery(GL_TIME_ELAPSED);
			s_traceNumQueries++;
		}
		if(s_traceActive && traceCmdId > 0 && traceCmdId < 16) {
			s_traceCmdUs[traceCmdId] += RB_MicrosNow() - traceCmdStartUs;
			s_traceCmdCount[traceCmdId]++;
		}
#endif
	}
}
