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
// tr_models.c -- model loading and caching

#include "tr_local.h"


/*
====================
R_RegisterIQM
====================
*/
qhandle_t R_RegisterIQM(const char* name, model_t* mod) {
	union {
		unsigned* u;
		void* v;
	} buf;
	bool loaded = false;
	int filesize;

	filesize = ri.FS_ReadFile(name, (void**)&buf.v);
	if(!buf.u) {
		mod->type = MOD_BAD;
		return 0;
	}

	loaded = R_LoadIQM(mod, buf.u, filesize, name);

	ri.FS_FreeFile(buf.v);

	if(!loaded) {
		ri.Printf(PRINT_WARNING, "R_RegisterIQM: couldn't load iqm file %s\n", name);
		mod->type = MOD_BAD;
		return 0;
	}

	return mod->index;
}

//===============================================================================

/*
** R_GetModelByHandle
*/
model_t* R_GetModelByHandle(qhandle_t index) {
	model_t* mod;

	// out of range gets the defualt model
	if(index < 1 || index >= tr.numModels) {
		return tr.models[0];
	}

	mod = tr.models[index];

	return mod;
}

//===============================================================================

/*
** R_AllocModel
*/
model_t* R_AllocModel(void) {
	model_t* mod;

	if(tr.numModels == MAX_MOD_KNOWN) {
		return NULL;
	}

	mod = ri.Hunk_Alloc(sizeof(*tr.models[tr.numModels]), h_low);
	mod->index = tr.numModels;
	tr.models[tr.numModels] = mod;
	tr.numModels++;

	return mod;
}

/*
====================
RE_RegisterModel

Loads in a model for the given name

Zero will be returned if the model fails to load.
An entry will be retained for failed models as an
optimization to prevent disk rescanning if they are
asked for again.
====================
*/
qhandle_t RE_RegisterModel(const char* name) {
	static const char* errorModel = "models/error.iqm";
	model_t* mod;
	qhandle_t hModel = 0;
	char localName[MAX_QEXTENDEDPATH];
	const char* ext;

	if(!name || !name[0]) {
		ri.Printf(PRINT_ALL, "RE_RegisterModel: NULL name\n");
		return 0;
	}

	if(strlen(name) >= MAX_QEXTENDEDPATH) {
		ri.Printf(PRINT_ALL, "Model name exceeds MAX_QEXTENDEDPATH\n");
		return 0;
	}

	// Return cached models. Failed entries fall back to the IQM error model.
	for(hModel = 1; hModel < tr.numModels; hModel++) {
		mod = tr.models[hModel];
		if(!strcmp(mod->name, name)) {
			if(mod->type == MOD_BAD) {
				if(Q_stricmp(name, errorModel) != 0) return RE_RegisterModel(errorModel);
				return 0;
			}
			return hModel;
		}
	}

	// Handle zero is reserved for the error model.
	if(Q_stricmp(name, errorModel) == 0) {
		mod = tr.models[0];
		if(mod->type == MOD_BAD) {
			R_IssuePendingRenderCommands();
			Q_strncpyz(mod->name, name, sizeof(mod->name));
			R_RegisterIQM(name, mod);
			if(mod->type == MOD_BAD) ri.Printf(PRINT_WARNING, "RE_RegisterModel: failed to load '%s'\n", name);
		}
		return 0;
	}

	mod = R_AllocModel();
	if(!mod) {
		ri.Printf(PRINT_WARNING, "RE_RegisterModel: R_AllocModel() failed for '%s'\n", name);
		return 0;
	}

	Q_strncpyz(mod->name, name, sizeof(mod->name));
	R_IssuePendingRenderCommands();
	mod->type = MOD_BAD;

	Q_strncpyz(localName, name, sizeof(localName));
	ext = COM_GetExtension(localName);
	if(*ext && Q_stricmp(ext, "iqm") == 0) {
		hModel = R_RegisterIQM(localName, mod);
	} else if(!*ext) {
		if(strlen(localName) + 5 < sizeof(localName)) {
			Q_strcat(localName, sizeof(localName), ".iqm");
			hModel = R_RegisterIQM(localName, mod);
		}
	}

	if(hModel) return mod->index;

	if(Q_stricmp(name, errorModel) != 0) {
		RE_RegisterModel(errorModel);
		if(tr.models[0]->type != MOD_BAD) {
			ri.Printf(PRINT_DEVELOPER, "WARNING: %s not found, using %s instead\n", name, errorModel);
		} else {
			ri.Printf(PRINT_WARNING, "WARNING: %s not found and %s missing, model invisible\n", name, errorModel);
		}
	}
	return 0;
}

static bool R_NameContainsNoCase(const char* s, const char* sub) {
	size_t n = strlen(sub);

	for(; *s; s++) {
		if(!Q_stricmpn(s, sub, n)) return true;
	}
	return false;
}

/*
====================
RE_RegisterModelEx

Loads a model and binds an external IQM animation to it.
The cache key is the composite "<model>:<anim>", so the same model can be
registered with different animations without clobbering each other.
====================
*/
qhandle_t RE_RegisterModelEx(const char* name, const char* animName) {
	model_t* mod;
	qhandle_t hModel;
	iqmAnimation_t* anim;
	int i;
	char compositeName[MAX_QEXTENDEDPATH * 2 + 2];
	char modelName[MAX_QEXTENDEDPATH];

	if(!name || !name[0]) {
		ri.Printf(PRINT_ALL, "RE_RegisterModelEx: NULL name\n");
		return 0;
	}

	if(!animName || !animName[0]) {
		// no animation requested: fall back to the regular path
		return RE_RegisterModel(name);
	}

	if(strlen(name) >= MAX_QEXTENDEDPATH) {
		ri.Printf(PRINT_ALL, "RE_RegisterModelEx: model name exceeds MAX_QEXTENDEDPATH\n");
		return 0;
	}

	Com_sprintf(compositeName, sizeof(compositeName), "%s:%s", name, animName);

	//
	// look up the composite name first
	//
	for(hModel = 1; hModel < tr.numModels; hModel++) {
		mod = tr.models[hModel];
		if(!strcmp(mod->name, compositeName)) {
			if(mod->type == MOD_BAD) {
				return 0;
			}
			return hModel;
		}
	}

	//
	// make sure the underlying model is registered (this loads geometry,
	// VAOs and surfaces as usual)
	//
	hModel = RE_RegisterModel(name);
	if(!hModel) {
		ri.Printf(PRINT_WARNING, "RE_RegisterModelEx: failed to load base model '%s'\n", name);
		return 0;
	}

	mod = tr.models[hModel];
	if(mod->type != MOD_IQM) {
		ri.Printf(PRINT_WARNING, "RE_RegisterModelEx: '%s' is not an IQM model, animations ignored\n", name);
		return hModel;
	}

	//
	// load / cache the animation
	//
	anim = R_LoadIQMAnimation(animName);
	if(!anim) {
		ri.Printf(PRINT_WARNING, "RE_RegisterModelEx: failed to load animation '%s'\n", animName);
		return hModel;
	}

	int* poseMap = NULL;
	byte* motionMask = NULL;

	{
		iqmData_t* baseData = (iqmData_t*)mod->modelData;
		const bool animHasNames = anim->num_joints > 0 && anim->num_joints == anim->num_poses && anim->jointNames;
		const bool baseHasNames = baseData->num_joints > 0 && baseData->jointNames;

		if(animHasNames && baseHasNames) {
			// Always match poses to joints BY NAME, even when both skeletons
			// have the same number of bones: models of the same family often
			// have equal bone counts but a different bone order (fingers,
			// twist bones, attachments), and an index-based mapping would drive
			// the wrong bones.
			int matched = 0, unmatched = 0, badParents = 0;
			const char* animNamePtr = anim->jointNames;

			poseMap = ri.Hunk_Alloc(sizeof(int) * anim->num_poses, h_low);

			for(i = 0; i < anim->num_poses; i++) {
				const char* baseNamePtr = baseData->jointNames;
				int found = -1;

				for(int j = 0; j < baseData->num_joints; j++) {
					if(!Q_stricmp(baseNamePtr, animNamePtr)) {
						found = j;
						break;
					}
					baseNamePtr += strlen(baseNamePtr) + 1;
				}

				if(found < 0) {
					ri.Printf(PRINT_DEVELOPER, "RE_RegisterModelEx: joint '%s' from '%s' not found in '%s'\n", animNamePtr, animName, name);
					unmatched++;
				} else {
					matched++;
				}

				poseMap[i] = found;
				animNamePtr += strlen(animNamePtr) + 1;
			}

			if(matched == 0) {
				ri.Printf(PRINT_WARNING, "RE_RegisterModelEx: no joint of '%s' matches '%s', animation ignored\n", animName, name);
				return hModel;
			}

			if(unmatched) {
				ri.Printf(PRINT_WARNING, "RE_RegisterModelEx: %d of %d joints of '%s' not found in '%s' (they stay in bind pose)\n", unmatched, anim->num_poses, animName, name);
			}

			// hierarchy sanity check: parent of a retargeted pose must map
			// to the same joint that the model's parent joint maps to.
			for(i = 0; i < anim->num_poses; i++) {
				int animParent = anim->jointParents ? anim->jointParents[i] : -1;

				if(poseMap[i] < 0 || animParent < 0 || animParent >= anim->num_poses) continue;

				if(poseMap[animParent] != baseData->jointParents[poseMap[i]]) {
					badParents++;
				}
			}

			if(badParents) {
				ri.Printf(PRINT_WARNING, "RE_RegisterModelEx: hierarchy of '%s' differs from '%s' for %d joints\n", animName, name, badParents);
			}

			ri.Printf(PRINT_ALL, "RE_RegisterModelEx: retargeted '%s' (%d poses) -> '%s' (%d joints), %d matched\n", animName, anim->num_poses, name, baseData->num_joints, matched);
		} else if(anim->num_poses == baseData->num_joints) {
			// no joint names to go by: assume identical skeletons
			ri.Printf(PRINT_WARNING, "RE_RegisterModelEx: '%s' has no joint names, assuming the same bone order as '%s'\n", animName, name);
		} else {
			ri.Printf(PRINT_WARNING, "RE_RegisterModelEx: skeleton mismatch for '%s' + '%s' (%d poses vs %d joints), cannot retarget without joint names\n", name, animName, anim->num_poses, baseData->num_joints);
			return hModel;
		}

		// Joints that are allowed to MOVE with the animation: roots and the
		// pelvis. Every other bone keeps the model's own bone length, so the
		// proportions of the model never change.
		if(baseData->num_joints > 0 && baseData->jointParents) {
			const char* jn = baseData->jointNames;

			motionMask = ri.Hunk_Alloc(baseData->num_joints, h_low);
			for(i = 0; i < baseData->num_joints; i++) {
				if(baseData->jointParents[i] < 0) {
					motionMask[i] = 1;
				} else if(jn && (R_NameContainsNoCase(jn, "pelvis") || R_NameContainsNoCase(jn, "hips"))) {
					motionMask[i] = 1;
				}
				if(jn) jn += strlen(jn) + 1;
			}
		}
	}

	//
	// clone the model_t and iqmData_t so that different animations on the
	// same base model do not clobber each other in the model cache
	//
	Q_strncpyz(modelName, name, sizeof(modelName));

	if((mod = R_AllocModel()) == NULL) {
		ri.Printf(PRINT_WARNING, "RE_RegisterModelEx: R_AllocModel() failed for '%s'\n", compositeName);
		return hModel;
	}

	Q_strncpyz(mod->name, compositeName, sizeof(mod->name));

	{
		model_t* baseMod = tr.models[hModel];
		iqmData_t* baseData = (iqmData_t*)baseMod->modelData;
		iqmData_t* newData;
		srfIQModel_t* surf;
		srfVaoIQModel_t* vaoSurf;
		int k;

		// shallow-copy the model_t
		*mod = *baseMod;
		mod->index = tr.numModels - 1;
		Q_strncpyz(mod->name, compositeName, sizeof(mod->name));

		// shallow-copy the iqmData_t into the hunk
		newData = (iqmData_t*)ri.Hunk_Alloc(sizeof(*newData), h_low);
		*newData = *baseData;
		newData->anim = anim;
		newData->animPoseMap = poseMap;
		newData->animMotionMask = motionMask;

		mod->modelData = newData;

		// fix surface back-pointers
		surf = newData->surfaces;
		for(k = 0; k < newData->num_surfaces; k++, surf++) {
			surf->data = newData;
		}

		vaoSurf = newData->vaoSurfaces;
		for(k = 0; k < newData->numVaoSurfaces; k++, vaoSurf++) {
			vaoSurf->iqmData = newData;
		}
	}

	return mod->index;
}

/*
** RE_BeginRegistration
*/
void RE_BeginRegistration(glconfig_t* glconfigOut) {
	R_Init();

	*glconfigOut = glConfig;

	R_IssuePendingRenderCommands();

	RE_ClearScene();

	tr.registered = true;
}

//=============================================================================

/*
===============
R_ModelInit
===============
*/
void R_ModelInit(void) {
	model_t* mod;

	// handle 0 is reserved for the error model, but is only
	// populated on demand by RE_RegisterModel
	tr.numModels = 0;

	mod = R_AllocModel();
	mod->type = MOD_BAD;
}

/*
================
R_Modellist_f
================
*/
void R_Modellist_f(void) {
	int i;
	model_t* mod;
	int total = 0;

	for(i = 1; i < tr.numModels; i++) {
		mod = tr.models[i];
		ri.Printf(PRINT_ALL, "%8i : %s\n", mod->dataSize, mod->name);
		total += mod->dataSize;
	}
	ri.Printf(PRINT_ALL, "%8i : Total models\n", total);
}

bool R_LerpTag(orientation_t* tag, qhandle_t handle, int startFrame, int endFrame, float frac, const char* tagName) {
	model_t* model = R_GetModelByHandle(handle);

	if(model->type == MOD_IQM) {
		return R_IQMLerpTag(tag, model->modelData, startFrame, endFrame, frac, tagName);
	}

	AxisClear(tag->axis);
	VectorClear(tag->origin);
	return false;
}

/*
====================
R_ModelBounds
====================
*/
void R_ModelBounds(qhandle_t handle, vec3_t mins, vec3_t maxs) {
	model_t* model;

	model = R_GetModelByHandle(handle);

	if(model->type == MOD_BRUSH) {
		VectorCopy(model->bmodel->bounds[0], mins);
		VectorCopy(model->bmodel->bounds[1], maxs);

		return;
	} else if(model->type == MOD_IQM) {
		iqmData_t* iqmData;

		iqmData = model->modelData;

		if(iqmData->bounds) {
			VectorCopy(iqmData->bounds, mins);
			VectorCopy(iqmData->bounds + 3, maxs);
			return;
		}
	}

	VectorClear(mins);
	VectorClear(maxs);
}
