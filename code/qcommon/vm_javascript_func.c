// Copyright (C) 2027 Noire's Mod [noire.dev] — GPLv2

#include "vm_javascript.h"

void JS_ShellInit(void) {
	JS_StackClean();
	JS_Function(JS_SHELLINIT);
}

void JS_ShellDraw(void) {
	JS_StackClean();
	JS_Function(JS_SHELLDRAW);
}

void JS_ShellKey(int key, int windowID) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = key;
	jsargs.t[1] = JS_TYPE_INT;
	jsargs.v[1].i = windowID;
	JS_Function(JS_SHELLKEY);
}

void JS_ShellCallback(int windowID, int elementID, int key) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = windowID;
	jsargs.t[1] = JS_TYPE_INT;
	jsargs.v[1].i = elementID;
	jsargs.t[2] = JS_TYPE_INT;
	jsargs.v[2].i = key;
	JS_Function(JS_SHELLCALLBACK);
}

void JS_ShellUpdate(int windowID) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = windowID;
	JS_Function(JS_SHELLUPDATE);
}

void JS_ShellBackgroundUpdate(int windowID) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = windowID;
	JS_Function(JS_SHELLBACKGROUNDUPDATE);
}

void JS_ShellShutdown(int windowID) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = windowID;
	JS_Function(JS_SHELLSHUTDOWN);
}

void JS_LaunchApp(char* nameID) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_STRING;
	StringCopy(jsargs.v[0].s, nameID, MAX_JS_STRINGSIZE);
	JS_Function(JS_LAUNCHAPP);
}

void JS_HUDInit(void) {
	JS_StackClean();
	JS_Function(JS_HUDINIT);
}

void JS_HUDDraw(void) {
	JS_StackClean();
	JS_Function(JS_HUDDRAW);
}

void JS_ToolInit(int id) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = id;
	JS_Function(JS_TOOLINIT);
}

void JS_ToolCall(int id, int targetID, int playerID, char* arg1, char* arg2, char* arg3, char* arg4, char* arg5, char* arg6, char* arg7, char* arg8, char* arg9) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = id;
	jsargs.t[1] = JS_TYPE_INT;
	jsargs.v[1].i = targetID;
	jsargs.t[2] = JS_TYPE_INT;
	jsargs.v[2].i = playerID;
	jsargs.t[3] = JS_TYPE_STRING;
	StringCopy(jsargs.v[3].s, arg1, MAX_JS_STRINGSIZE);
	jsargs.t[4] = JS_TYPE_STRING;
	StringCopy(jsargs.v[4].s, arg2, MAX_JS_STRINGSIZE);
	jsargs.t[5] = JS_TYPE_STRING;
	StringCopy(jsargs.v[5].s, arg3, MAX_JS_STRINGSIZE);
	jsargs.t[6] = JS_TYPE_STRING;
	StringCopy(jsargs.v[6].s, arg4, MAX_JS_STRINGSIZE);
	jsargs.t[7] = JS_TYPE_STRING;
	StringCopy(jsargs.v[7].s, arg5, MAX_JS_STRINGSIZE);
	// jsargs.t[8] = JS_TYPE_STRING;
	// StringCopy(jsargs.v[8].s, arg6, MAX_JS_STRINGSIZE);
	// jsargs.t[9] = JS_TYPE_STRING;
	// StringCopy(jsargs.v[9].s, arg7, MAX_JS_STRINGSIZE);
	// jsargs.t[10] = JS_TYPE_STRING;
	// StringCopy(jsargs.v[10].s, arg8, MAX_JS_STRINGSIZE);
	// jsargs.t[11] = JS_TYPE_STRING;
	// StringCopy(jsargs.v[11].s, arg9, MAX_JS_STRINGSIZE);
	JS_Function(JS_TOOLCALL);
}

void JS_GameRunFrame(int levelTime, int frameNum) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = levelTime;
	jsargs.t[1] = JS_TYPE_INT;
	jsargs.v[1].i = frameNum;
	JS_Function(JS_GAMERUNFRAME);
}

void JS_ItemInit(int vmIndex) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = vmIndex;
	JS_Function(JS_ITEMINIT);
}

void JS_WeaponInit(int vmIndex) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = vmIndex;
	JS_Function(JS_WEAPONINIT);
}

int JS_CommandRun(int clientNum) {
	JS_StackClean();

	jsargs.t[0] = JS_TYPE_INT;
	jsargs.v[0].i = clientNum;

	for(int i = 0; i < trap_Argc() && i < MAX_JS_ARGS - 1; i++) {
		jsargs.t[i + 1] = JS_TYPE_STRING;
		trap_Argv(i, jsargs.v[i + 1].s, MAX_JS_STRINGSIZE);
	}

	JS_Function(JS_COMMANDRUN);
	return jsresult.v.i;
}

int JS_SpawnUse(char* classname) {
	JS_StackClean();
	jsargs.t[0] = JS_TYPE_STRING;
	StringCopy(jsargs.v[0].s, classname, MAX_JS_STRINGSIZE);
	JS_Function(JS_SPAWNUSE);
	return jsresult.v.i;
}

void JS_HookRun(const char* hookName, const js_type_t* types, const js_value_t* values, size_t count) {
	if(!hookName || (count > 0 && (!types || !values))) return;

	// JSCall uses the shared typed argument block, so HookRun follows the same
	// QVM -> TRAP_JS_CALL bridge as every other JS callback. One slot is used
	// by the hook name; the remaining slots carry the caller's typed arguments.
	if(count > (size_t)(MAX_JS_ARGS - 1)) {
		trap_Print("#ff5JS_HookRun: argument count truncated to JS argument capacity\n");
		count = MAX_JS_ARGS - 1;
	}

	JS_StackClean();
	jsargs.t[0] = JS_TYPE_STRING;
	Q_strncpyz(jsargs.v[0].s, hookName, sizeof(jsargs.v[0].s));

	for(size_t i = 0; i < count; ++i) {
		int dst = (int)i + 1;
		switch(types[i]) {
			case JS_TYPE_INT:
				jsargs.t[dst] = JS_TYPE_INT;
				jsargs.v[dst].i = values[i].i;
				break;
			case JS_TYPE_FLOAT:
				jsargs.t[dst] = JS_TYPE_FLOAT;
				jsargs.v[dst].f = values[i].f;
				break;
			case JS_TYPE_STRING:
				jsargs.t[dst] = JS_TYPE_STRING;
				Q_strncpyz(jsargs.v[dst].s, values[i].s, sizeof(jsargs.v[dst].s));
				break;
			case JS_TYPE_VECTOR3:
				jsargs.t[dst] = JS_TYPE_VECTOR3;
				memcpy(jsargs.v[dst].vector, values[i].vector, sizeof(float) * 3);
				jsargs.v[dst].vector[3] = 0.0f;
				break;
			case JS_TYPE_VECTOR4:
				jsargs.t[dst] = JS_TYPE_VECTOR4;
				memcpy(jsargs.v[dst].vector, values[i].vector, sizeof(float) * 4);
				break;
			case JS_TYPE_NONE:
				// A NONE value terminates JSCall's positional argument list.
				trap_Print("#ff5JS_HookRun: JS_TYPE_NONE cannot be used as an interior argument\n");
				return;
			default: trap_Print("#ff5JS_HookRun: invalid argument type\n"); return;
		}
	}

	JS_Function(JS_HOOKRUN);
}
