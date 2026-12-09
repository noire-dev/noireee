// Copyright (C) 2026 Noire's Mod [noire.dev] — GPLv2

#include "q_shared.h"
#include "qcommon.h"
#include "vm_javascript.h"
#include "duktape.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include "../server/server.h"
#ifndef DEDICATED
#include "../client/client.h"
#endif

static duk_context* js_ctx = NULL;

js_args_t* vmargs;
js_result_t* vmresult;
static bool qvmcall_using = false;

static cvar_t* js_error;

static void* JSCall_ref = NULL;
static bool JSCall_compiled = false;

static bool JS_StoreNumber(js_value_t* value, js_type_t* type, double number) {
	if(!value || !type || !isfinite(number) || number > (double)FLT_MAX || number < -(double)FLT_MAX) return false;

	// Both fields are populated where representable because legacy VM call sites
	// read either the integer or floating-point member after checking the type.
	value->f = (float)number;
	value->i = 0;
	if(number >= (double)INT_MIN && number <= (double)INT_MAX) {
		value->i = (int)number;
		if(number == (double)value->i) {
			*type = JS_TYPE_INT;
			return true;
		}
	}
	*type = JS_TYPE_FLOAT;
	return true;
}

void VMContext(js_args_t* args, js_result_t* result) {
	vmargs = args;
	vmresult = result;
}

static void JS_InitCompiler(void) {
	if(duk_get_global_string(js_ctx, "JSCall") && duk_is_function(js_ctx, -1)) {
		JSCall_ref = duk_get_heapptr(js_ctx, -1);
		JSCall_compiled = true;
	}
	duk_pop(js_ctx);
}

void JSLoadScripts(const char* path, const char* name) {
	int numfiles = 0;
	char** filelist = FS_ListFiles(path, ".js", &numfiles);

	// Load scripts in a deterministic, case-insensitive alphabetical order.
	if(numfiles > 1) {
		FS_SortFileList(filelist, numfiles);
	}

	Com_Printf("#5ffLoading %d JS %s scripts...\n", numfiles, name);

	for(int i = 0; i < numfiles; i++) {
		char fullpath[MAX_QPATH];
		Com_sprintf(fullpath, sizeof(fullpath), "%s/%s", path, filelist[i]);
		Com_Printf("#5ff[%d/%d] %s\n", i + 1, numfiles, filelist[i]);

		JSOpenFile(fullpath, false);
	}

	FS_FreeFileList(filelist);
}

static bool JS_ReadVector(duk_context* ctx, duk_idx_t index, int dimensions, float* out) {
	static const char* components[] = {"x", "y", "z", "w"};
	int marker;
	duk_idx_t absolute = duk_normalize_index(ctx, index);
	if(!duk_is_object(ctx, absolute)) return false;
	if(!duk_get_prop_string(ctx, absolute, "__noireVectorType")) {
		duk_pop(ctx);
		return false;
	}
	marker = duk_get_int(ctx, -1);
	duk_pop(ctx);
	if(marker != dimensions) return false;
	for(int i = 0; i < dimensions; ++i) {
		// duk_get_prop_string's return value is the property's truthiness, not
		// whether it exists. Zero is a valid vector component.
		duk_get_prop_string(ctx, absolute, components[i]);
		if(!duk_is_number(ctx, -1)) {
			duk_pop(ctx);
			return false;
		}
		{
			double component = duk_get_number(ctx, -1);
			duk_pop(ctx);
			if(!isfinite(component) || component > (double)FLT_MAX || component < -(double)FLT_MAX)
				return false;
			out[i] = (float)component;
		}
	}
	if(dimensions == 3) out[3] = 0.0f;
	return true;
}

static void JS_PushVector(duk_context* ctx, const float* values, int dimensions) {
	duk_get_global_string(ctx, dimensions == 3 ? "Vector3" : "Vector4");
	for(int i = 0; i < dimensions; ++i) duk_push_number(ctx, (double)values[i]);
	duk_new(ctx, dimensions);
}

static void ParseDuktapeResult(duk_context* ctx, js_result_t* result) {
	float vector[4];
	if(!result) return;
	memset(result, 0, sizeof(*result));
	if(JS_ReadVector(ctx, -1, 3, vector)) {
		result->t = JS_TYPE_VECTOR3;
		memcpy(result->v.vector, vector, sizeof(float) * 3);
	} else if(JS_ReadVector(ctx, -1, 4, vector)) {
		result->t = JS_TYPE_VECTOR4;
		memcpy(result->v.vector, vector, sizeof(float) * 4);
	} else if(duk_is_number(ctx, -1) || duk_is_boolean(ctx, -1)) {
		double val = duk_get_number(ctx, -1);
		if(!JS_StoreNumber(&result->v, &result->t, val)) {
			// Leave the result as JS_TYPE_NONE for values outside the ABI range.
			memset(result, 0, sizeof(*result));
		}
	} else if(duk_is_string(ctx, -1)) {
		result->t = JS_TYPE_STRING;
		Q_strncpyz(result->v.s, duk_get_string(ctx, -1), MAX_JS_STRINGSIZE);
	}
}

static duk_ret_t jsexport_console_log(duk_context* ctx) {
	const char* str = duk_safe_to_string(ctx, 0);
	Com_Printf("%s\n", str);
	return 0;
}

static duk_ret_t jsexport_console_cmd(duk_context* ctx) {
	const char* str = duk_safe_to_string(ctx, 0);
	Cmd_ExecuteString(str);
	return 0;
}

static duk_ret_t jsexport_openjs_file(duk_context* ctx) {
	const char* str = duk_get_string(ctx, 0);
	JSOpenFile(str, true);
	return 0;
}

static duk_ret_t jsexport_openjs_folder(duk_context* ctx) {
	const char* str = duk_get_string(ctx, 0);
	const char* name = duk_get_string(ctx, 1);
	JSLoadScripts(str, name);
	return 0;
}

static duk_ret_t jsexport_file_open(duk_context* ctx) {
	const char* filename = duk_get_string(ctx, 0);
	union {
		char* c;
		void* v;
	} f;

	if(!filename) {
		Com_Printf("#f55Calling file.open without filename\n");
		duk_push_null(ctx);
		return 1;
	}

	FS_ReadFile(filename, &f.v);

	if(f.v == NULL) {
		Com_Printf("#f55Could not open file '%s'\n", filename);
		duk_push_null(ctx);
		return 1;
	}

	duk_push_string(ctx, f.v);
	FS_FreeFile(f.v);

	return 1;  // return 1 value
}

static duk_ret_t jsexport_file_save(duk_context* ctx) {
	const char* filename = duk_get_string(ctx, 0);
	const char* buffer = duk_safe_to_string(ctx, 1);

	if(!filename) {
		Com_Printf("#f55Calling file.save without filename\n");
		return 0;
	}

	FS_WriteFile(filename, buffer, strlen(buffer));

	return 0;
}

static duk_ret_t jsexport_cvar_int(duk_context* ctx) {
	const char* cvar_name = duk_get_string(ctx, 0);

	if(!cvar_name) {
		Com_Printf("#f55Calling cvar.int without name\n");
		duk_push_null(ctx);
		return 1;
	}

	cvar_t* var = Cvar_FindVar(cvar_name);
	if(var)
		duk_push_int(ctx, var->integer);
	else
		duk_push_null(ctx);

	return 1;  // return 1 value
}

static duk_ret_t jsexport_cvar_float(duk_context* ctx) {
	const char* cvar_name = duk_get_string(ctx, 0);

	if(!cvar_name) {
		Com_Printf("#f55Calling cvar.float without name\n");
		duk_push_null(ctx);
		return 1;
	}

	cvar_t* var = Cvar_FindVar(cvar_name);
	if(var)
		duk_push_number(ctx, (double)var->value);
	else
		duk_push_null(ctx);

	return 1;  // return 1 value
}

static duk_ret_t jsexport_cvar_string(duk_context* ctx) {
	const char* cvar_name = duk_get_string(ctx, 0);

	if(!cvar_name) {
		Com_Printf("#f55Calling cvar.string without name\n");
		duk_push_null(ctx);
		return 1;
	}

	cvar_t* var = Cvar_FindVar(cvar_name);
	if(var)
		duk_push_string(ctx, var->string);
	else
		duk_push_null(ctx);

	return 1;  // return 1 value
}

static duk_ret_t jsexport_cvar_register(duk_context* ctx) {
	const char* cvar_name = duk_get_string(ctx, 0);
	const char* cvar_value = duk_get_string(ctx, 1);
	int flags = duk_get_number(ctx, 2);

	if(!cvar_name) {
		Com_Printf("#f55Calling cvar.register without name\n");
		return 0;
	}

	if(!cvar_value) {
		Com_Printf("#f55Calling cvar.register without value\n");
		return 0;
	}

	Cvar_Get(cvar_name, cvar_value, flags);
	return 0;
}

static duk_ret_t jsexport_cvar_set(duk_context* ctx) {
	const char* cvar_name = duk_get_string(ctx, 0);
	const char* cvar_value = duk_safe_to_string(ctx, 1);

	if(!cvar_name) {
		Com_Printf("#f55Calling cvar.set without name\n");
		return 0;
	}

	if(!cvar_value) {
		Com_Printf("#f55Calling cvar.set without value\n");
		return 0;
	}

	Cvar_Set(cvar_name, cvar_value);
	return 0;
}

static duk_ret_t jsexport_vmcall(duk_context* ctx) {
	duk_idx_t nargs = duk_get_top(ctx);

	if(nargs < 2) {
		duk_push_error_object(ctx, DUK_ERR_TYPE_ERROR, "#f55qvm.call requires at least func_id and qvm_id");
		return duk_throw(ctx);
	}

	if(qvmcall_using) {
		duk_push_error_object(ctx, DUK_ERR_ERROR, "#f55Recursive qvm.call detected");
		return duk_throw(ctx);
	}

	qvmcall_using = true;

	int func_id = duk_require_int(ctx, 0);
	int qvm_id = duk_require_int(ctx, 1);

	if(qvm_id == VM_GAME && !gvm) {
		qvmcall_using = false;
		return 1;
	}
#ifndef DEDICATED
	if(qvm_id == VM_CGAME && !cgvm) {
		qvmcall_using = false;
		return 1;
	}
	if(qvm_id == VM_UI && !uivm) {
		qvmcall_using = false;
		return 1;
	}
#endif

	if(qvm_id == VM_GAME) VM_Call(gvm, GETVMCONTEXT);
#ifndef DEDICATED
	if(qvm_id == VM_CGAME) VM_Call(cgvm, GETVMCONTEXT);
	if(qvm_id == VM_UI) VM_Call(uivm, GETVMCONTEXT);
#endif

	// Clear stale optional parameters from the previous JS->VM invocation.
	for(int i = 0; i < MAX_JS_ARGS; ++i) vmargs->t[i] = JS_TYPE_NONE;

	for(int i = 0; i < nargs - 2 && i < MAX_JS_ARGS; i++) {
		duk_int_t arg_idx = i + 2;

		if(duk_is_number(ctx, arg_idx)) {
			double val = duk_get_number(ctx, arg_idx);
			if(!JS_StoreNumber(&vmargs->v[i], &vmargs->t[i], val)) {
				qvmcall_using = false;
				duk_push_error_object(ctx, DUK_ERR_RANGE_ERROR, "JavaScript number is outside the VM numeric range");
				return duk_throw(ctx);
			}
		} else if(duk_is_string(ctx, arg_idx)) {
			vmargs->t[i] = JS_TYPE_STRING;
			const char* str = duk_get_string(ctx, arg_idx);
			Q_strncpyz(vmargs->v[i].s, str, MAX_JS_STRINGSIZE);
		} else if(duk_is_boolean(ctx, arg_idx)) {
			vmargs->t[i] = JS_TYPE_INT;
			vmargs->v[i].i = duk_get_boolean(ctx, arg_idx) ? 1 : 0;
			vmargs->v[i].f = (float)vmargs->v[i].i;
		} else if(JS_ReadVector(ctx, arg_idx, 3, vmargs->v[i].vector)) {
			vmargs->t[i] = JS_TYPE_VECTOR3;
		} else if(JS_ReadVector(ctx, arg_idx, 4, vmargs->v[i].vector)) {
			vmargs->t[i] = JS_TYPE_VECTOR4;
		} else if(duk_is_null_or_undefined(ctx, arg_idx)) {
			vmargs->t[i] = JS_TYPE_NONE;
		}
	}

	if(qvm_id == VM_GAME) VM_Call(gvm, VMCALL, func_id);
#ifndef DEDICATED
	if(qvm_id == VM_CGAME) VM_Call(cgvm, VMCALL, func_id);
	if(qvm_id == VM_UI) VM_Call(uivm, VMCALL, func_id);
#endif

	switch(vmresult->t) {
		case JS_TYPE_NONE: duk_push_undefined(ctx); break;
		case JS_TYPE_INT: duk_push_int(ctx, vmresult->v.i); break;
		case JS_TYPE_FLOAT: duk_push_number(ctx, (double)vmresult->v.f); break;
		case JS_TYPE_STRING: duk_push_string(ctx, vmresult->v.s); break;
		case JS_TYPE_VECTOR3: JS_PushVector(ctx, vmresult->v.vector, 3); break;
		case JS_TYPE_VECTOR4: JS_PushVector(ctx, vmresult->v.vector, 4); break;
		default: duk_push_undefined(ctx); break;
	}

	qvmcall_using = false;
	return 1;
}

bool JSOpenFile(const char* filename, int notify) {
	union {
		char* c;
		void* v;
	} f;
	char fullpath[MAX_QEXTENDEDPATH];

	Q_strncpyz(fullpath, filename, sizeof(fullpath));
	COM_DefaultExtension(fullpath, sizeof(fullpath), ".js");
	FS_ReadFile(fullpath, &f.v);

	if(f.v == NULL) {
		Com_Printf("#ff5Could not load script '%s'\n", fullpath);
		return false;
	}

	if(notify) Com_Printf("#5ffLoading %s JS script...\n", filename);

	if(duk_peval_string(js_ctx, f.c) != 0) {
		const char* error = duk_safe_to_string(js_ctx, -1);
		Com_Printf("#f55%s: %s\n", filename, error);
		Cvar_Set("js.error", va("%s: %s", filename, error));
		duk_pop(js_ctx);
		FS_FreeFile(f.v);
		return false;
	}

	duk_pop(js_ctx);
	FS_FreeFile(f.v);
	return true;
}

static void Cmd_JSOpenFile_f(void) {
	char filename[MAX_QEXTENDEDPATH];

	if(Cmd_Argc() < 2) {
		Com_Printf("js.open <filename>\n");
		return;
	}

	Q_strncpyz(filename, Cmd_Argv(1), sizeof(filename));
	JSOpenFile(filename, true);
}

bool JSEval(const char* code, bool doPrint, bool doResult, js_result_t* result) {
	if(duk_peval_string(js_ctx, code) != 0) {
		const char* error = duk_safe_to_string(js_ctx, -1);
		Com_Printf("#f55%s\n", error);
		Cvar_Set("js.error", va("%s", error));
		duk_pop(js_ctx);
		return false;
	}

	if(doPrint) {
		const char* text = duk_safe_to_string(js_ctx, -1);
		Com_Printf("%s\n", text);
	}

	if(doResult && result) ParseDuktapeResult(js_ctx, result);

	duk_pop(js_ctx);
	return true;
}

static void Cmd_JSEval_f(void) {
	if(Cmd_Argc() < 2) {
		Com_Printf("js.eval <javascript code>\n");
		return;
	}

	JSEval(va("%s", Cmd_Argv(1)), true, false, NULL);
}

bool JSCall(int func_id, js_args_t* args, js_result_t* result) {
	int arg_count;

	duk_idx_t top = duk_get_top(js_ctx);
	if(JSCall_compiled) {
		duk_push_heapptr(js_ctx, JSCall_ref);
	} else {
		Com_Printf("#f55JavaScript JSCall not compiled\n");
		return false;
	}

	duk_push_int(js_ctx, func_id);
	arg_count = 1;

	if(args) {
		for(int i = 0; i < MAX_JS_ARGS; i++) {
			if(args->t[i] == JS_TYPE_NONE) break;
			switch(args->t[i]) {
				case JS_TYPE_NONE: break;
				case JS_TYPE_INT: duk_push_int(js_ctx, args->v[i].i); break;
				case JS_TYPE_FLOAT: duk_push_number(js_ctx, args->v[i].f); break;
				case JS_TYPE_STRING: duk_push_string(js_ctx, args->v[i].s); break;
				case JS_TYPE_VECTOR3: JS_PushVector(js_ctx, args->v[i].vector, 3); break;
				case JS_TYPE_VECTOR4: JS_PushVector(js_ctx, args->v[i].vector, 4); break;
				default: duk_push_undefined(js_ctx); break;
			}
			arg_count++;
		}
	}

	if(duk_pcall(js_ctx, arg_count) != DUK_EXEC_SUCCESS) {
		const char* error = duk_safe_to_string(js_ctx, -1);
		Com_Printf("#f55%s\n", error);
		Cvar_Set("js.error", va("%s", error));
		duk_set_top(js_ctx, top);
		return false;
	}

	ParseDuktapeResult(js_ctx, result);

	duk_set_top(js_ctx, top);
	return true;
}


void JS_Restart(void) {
	Com_Printf("#5ffRestarting JavaScript VM...\n");

	Cmd_RemoveCommand("js.open");
	Cmd_RemoveCommand("js.eval");
	Cmd_RemoveCommand("js.restart");

	if(js_ctx) {
		duk_destroy_heap(js_ctx);
		js_ctx = NULL;
		JSCall_ref = NULL;
		JSCall_compiled = false;
		qvmcall_using = false;
	}

	vmargs = NULL;
	vmresult = NULL;

	Cvar_Set("js.error", "");
	JS_Init();
}

static void Cmd_JSRestart_f(void) { JS_Restart(); }

void JS_Init(void) {
	Com_Printf("#5ffAttemping to create JavaScript context...\n");
	if(!js_ctx) {
		Com_Printf("#5ffCreating JavaScript context...\n");
		js_ctx = duk_create_heap_default();
		if(!js_ctx) {
			Com_Error(ERR_FATAL, "#f55Failed to create JavaScript VM");
			return;
		}

		duk_push_global_object(js_ctx);

		// console
		duk_push_object(js_ctx);
		duk_push_c_function(js_ctx, jsexport_console_log, DUK_VARARGS);
		duk_put_prop_string(js_ctx, -2, "log");
		duk_push_c_function(js_ctx, jsexport_console_cmd, 1);
		duk_put_prop_string(js_ctx, -2, "cmd");
		duk_put_prop_string(js_ctx, -2, "console");

		// openjs
		duk_push_object(js_ctx);
		duk_push_c_function(js_ctx, jsexport_openjs_file, 1);
		duk_put_prop_string(js_ctx, -2, "file");
		duk_push_c_function(js_ctx, jsexport_openjs_folder, 2);
		duk_put_prop_string(js_ctx, -2, "folder");
		duk_put_prop_string(js_ctx, -2, "openjs");

		// file
		duk_push_object(js_ctx);
		duk_push_c_function(js_ctx, jsexport_file_open, 1);
		duk_put_prop_string(js_ctx, -2, "open");
		duk_push_c_function(js_ctx, jsexport_file_save, 2);
		duk_put_prop_string(js_ctx, -2, "save");
		duk_put_prop_string(js_ctx, -2, "file");

		// cvar
		duk_push_object(js_ctx);
		duk_push_c_function(js_ctx, jsexport_cvar_register, 3);
		duk_put_prop_string(js_ctx, -2, "register");
		duk_push_c_function(js_ctx, jsexport_cvar_set, 2);
		duk_put_prop_string(js_ctx, -2, "set");
		duk_push_c_function(js_ctx, jsexport_cvar_int, 1);
		duk_put_prop_string(js_ctx, -2, "int");
		duk_push_c_function(js_ctx, jsexport_cvar_float, 1);
		duk_put_prop_string(js_ctx, -2, "float");
		duk_push_c_function(js_ctx, jsexport_cvar_string, 1);
		duk_put_prop_string(js_ctx, -2, "string");
		duk_put_prop_string(js_ctx, -2, "cvar");

		// qvm
		duk_push_object(js_ctx);
		duk_push_c_function(js_ctx, jsexport_vmcall, DUK_VARARGS);
		duk_put_prop_string(js_ctx, -2, "call");
		duk_push_int(js_ctx, VM_GAME);
		duk_put_prop_string(js_ctx, -2, "game");
#ifndef DEDICATED
		duk_push_int(js_ctx, VM_CGAME);
		duk_put_prop_string(js_ctx, -2, "cgame");
		duk_push_int(js_ctx, VM_UI);
		duk_put_prop_string(js_ctx, -2, "ui");
#endif
		duk_put_prop_string(js_ctx, -2, "qvm");

		duk_pop(js_ctx);

		Com_Printf("#5f5JavaScript VM initialized!\n");
		Cmd_AddCommand("js.open", Cmd_JSOpenFile_f);
		Cmd_AddCommand("js.eval", Cmd_JSEval_f);
		Cmd_AddCommand("js.restart", Cmd_JSRestart_f);

		js_error = Cvar_Get("js.error", "", 0);

		JSOpenFile("js/init.js", true);
		JSOpenFile("js/main.js", true);
		JS_InitCompiler();
	}
}
