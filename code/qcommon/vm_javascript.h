// Copyright (C) 2026 Noire's Mod [noire.dev] — GPLv2

#ifndef __JAVASCRIPT_H
#define __JAVASCRIPT_H

#include <stddef.h>
#include "js_types.h"

#define GETVMCONTEXT 1000
#define VMCALL 1001

#ifdef GAME
#include "../game/g_local.h"
#include "vm_javascript_core.h"
#endif
#ifdef CGAME
#include "../cgame/cg_local.h"
#include "vm_javascript_core.h"
#include "vm_javascript_draw.h"
#endif
#ifdef UI
#include "../ui/ui_local.h"
#include "vm_javascript_core.h"
#include "vm_javascript_draw.h"
#endif

typedef enum {
	JS_SHELLINIT,
	JS_SHELLDRAW,
	JS_SHELLKEY,
	JS_SHELLCALLBACK,
	JS_SHELLUPDATE,
	JS_SHELLBACKGROUNDUPDATE,
	JS_SHELLSHUTDOWN,
	JS_LAUNCHAPP,
	JS_HUDINIT,
	JS_HUDDRAW,
	JS_TOOLINIT,
	JS_TOOLCALL,
	JS_GAMERUNFRAME,
	JS_ITEMINIT,
	JS_WEAPONINIT,
	JS_COMMANDRUN,
	JS_SPAWNUSE,
	JS_HOOKRUN,
} jscall_t;

typedef enum {
	// General
	VM_APIITEM,
	VM_CMD,
	VM_APIWEAPON,
	VM_APIWEAPONFX,

	// game.vm
	VM_GAPIENTITYDELETE,
	VM_GAPIENTITYSPAWN,
	VM_GAPIPLAYERCROSHAIRPOINT,
	VM_GAPISPAWNINT,
	VM_GAPISPAWNFLOAT,
	VM_GAPISPAWNSTRING,
	VM_GAPISPAWNVECTOR,
	VM_GAPINPCSPAWN,
	VM_GAPIPROPSPAWN,
	VM_GAPIPHYSGETPOSITION,
	VM_GAPIPHYSSETPOSITION,
	VM_GAPIPHYSGETANGLES,
	VM_GAPIPHYSSETANGLES,
	VM_GAPIPHYSGETLINEARVELOCITY,
	VM_GAPIPHYSSETLINEARVELOCITY,
	VM_GAPIPHYSGETANGULARVELOCITY,
	VM_GAPIPHYSSETANGULARVELOCITY,
	VM_GAPIPHYSCENTRALFORCE,
	VM_GAPIPHYSFORCEATPOSITION,
	VM_GAPIPHYSTORQUE,
	VM_GAPIPHYSFREEZE,
	VM_GAPIPHYSUNFREEZE,
	VM_GAPIPHYSISSLEEPING,
	VM_GAPIPHYSGETAABBMINS,
	VM_GAPIPHYSGETAABBMAXS,
	VM_GAPIPHYSWELD,
	VM_GAPIPHYSSETMASS,
	VM_GAPIENTITYSETHEALTH,
	VM_GAPIPHYSCREATESHAPE,
	VM_GAPIPHYSDELETEOBJECT,
	VM_GAPIPHYSCREATEMODEL,
	VM_GAPIPHYSCREATECAPSULE,
	VM_GAPIPHYSCREATECONETWIST,
	VM_GAPIPHYSIGNORECOLLISIONGROUP,
	VM_GAPIPHYSGETWATERSAMPLE,

	// cgame.vm + ui.vm
	VM_APICGUI,
	VM_APIGLCONFIG,
	VM_DRAWSTRING,
	VM_DRAWSTRINGADJUSTED,
	VM_DRAWRECTANGLE,
	VM_DRAWSHADER,

	// cgame.vm
	VM_APIHUD,
	VM_APICLIENTPLAYER,
	VM_HUDCOUNTER,
	VM_NOTIFY,

	// ui.vm
	VM_APISHELL,
	VM_APIWINDOW,
	VM_APIELEMENT,
	VM_ITEMFOCUSED,
	VM_CURSORINWINDOW,
	VM_CLOSEWINDOW,
	VM_CLEARWINDOW,
	VM_TELEPORTWINDOWTOPLAYER,
	VM_GETFREEELEMENT,
	VM_CREATEWINDOW,
	VM_CREATEWINDOWBUTTON,
	VM_CREATEPICTURE,
	VM_CREATEBUTTON,
	VM_CREATECHECKBOX,
	VM_CREATESLIDER,
	VM_CREATEACTION,
	VM_CREATESPIN,
	VM_CREATEFIELD,
	VM_CREATELIST,
	VM_LISTADDFILES,
	VM_LISTCLEAR,
	VM_SETMARGIN,
	VM_GETELEMENTTEXTWIDTH,
} vmcall_t;

void VMCall(int func_id);

#if defined(GAME) || defined(CGAME) || defined(UI)
void JS_StackClean(void);
void JS_Function(int func_id);

// VM-side JS callbacks and shared argument storage.
void JS_ShellInit(void);
void JS_ShellDraw(void);
void JS_ShellKey(int key, int windowID);
void JS_ShellCallback(int windowID, int elementID, int key);
void JS_ShellUpdate(int windowID);
void JS_ShellBackgroundUpdate(int windowID);
void JS_ShellShutdown(int windowID);
void JS_LaunchApp(char* nameID);
void JS_HUDInit(void);
void JS_HUDDraw(void);
void JS_ToolInit(int id);
void JS_ToolCall(int id, int targetID, int playerID, char* arg1, char* arg2, char* arg3, char* arg4, char* arg5, char* arg6, char* arg7, char* arg8, char* arg9);
void JS_GameRunFrame(int levelTime, int frameNum);
void JS_ItemInit(int vmIndex);
void JS_WeaponInit(int vmIndex);
int JS_CommandRun(int clientNum);
int JS_SpawnUse(char* classname);
void JS_HookRun(const char* hookName, const js_type_t* types, const js_value_t* values, size_t count);
void JS_SystemInit(int vmIndex);

extern js_args_t vmargs;
extern js_result_t vmresult;
extern js_args_t jsargs;
extern js_result_t jsresult;

// VM-side syscall wrappers.
bool JSOpenFile(const char* filename);
bool JSEval(const char* code, js_result_t* result);
#endif

// Shared engine/QVM bridge declarations. Engine-side variants of JSOpenFile and
// JSEval are declared by js_local.h and intentionally have different signatures.
void VMContext(js_args_t* args, js_result_t* result);
void JSLoadScripts(const char* path, const char* name);
bool JSCall(int id, js_args_t* args, js_result_t* result);

#endif
