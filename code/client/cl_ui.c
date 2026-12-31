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

#include "client.h"

#include "../botlib/botlib.h"

extern botlib_export_t* botlib_export;

vm_t* uivm;

/*
====================
GetClientState
====================
*/
static void GetClientState(uiClientState_t* state) {
	state->connectPacketCount = clc.connectPacketCount;
	state->connState = clc.state;
	Q_strncpyz(state->servername, clc.servername, sizeof(state->servername));
	Q_strncpyz(state->updateInfoString, cls.updateInfoString, sizeof(state->updateInfoString));
	Q_strncpyz(state->messageString, clc.serverMessage, sizeof(state->messageString));
	state->clientNum = cl.snap.ps.clientNum;
}

/*
====================
CL_GetGlConfig
====================
*/
static void CL_GetGlconfig(glconfig_t* config) { *config = cls.glconfig; }

/*
====================
CL_GetClipboardData
====================
*/
static void CL_GetClipboardData(char* buf, int buflen) {
	char* cbd;

	cbd = Sys_GetClipboardData();

	if(!cbd) {
		*buf = 0;
		return;
	}

	Q_strncpyz(buf, cbd, buflen);

	Z_Free(cbd);
}

/*
====================
Key_KeynumToStringBuf
====================
*/
void Key_KeynumToStringBuf(int keynum, char* buf, int buflen) { Q_strncpyz(buf, Key_KeynumToString(keynum), buflen); }

/*
====================
Key_GetBindingBuf
====================
*/
void Key_GetBindingBuf(int keynum, char* buf, int buflen) {
	char* value;

	value = Key_GetBinding(keynum);
	if(value) {
		Q_strncpyz(buf, value, buflen);
	} else {
		*buf = 0;
	}
}

/*
====================
CLUI_GetCDKey
====================
*/
static void CLUI_GetCDKey(char* buf, int buflen) {
#ifndef STANDALONE
	Com_Memcpy(buf, cl_cdkey, 16);
	buf[16] = 0;
#else
	*buf = 0;
#endif
}

/*
====================
CLUI_SetCDKey
====================
*/
#ifndef STANDALONE
static void CLUI_SetCDKey(char* buf) {
	Com_Memcpy(cl_cdkey, buf, 16);
	// set the flag so the file will be written at the next opportunity
	cvar_modifiedFlags |= CVAR_ARCHIVE;
}
#endif

/*
====================
GetConfigString
====================
*/
static int GetConfigString(int index, char* buf, int size) {
	int offset;

	if(index < 0 || index >= MAX_CONFIGSTRINGS) return false;

	offset = cl.gameState.stringOffsets[index];
	if(!offset) {
		if(size) {
			buf[0] = 0;
		}
		return false;
	}

	Q_strncpyz(buf, cl.gameState.stringData + offset, size);

	return true;
}

/*
====================
FloatAsInt
====================
*/
static int FloatAsInt(float f) {
	floatint_t fi;
	fi.f = f;
	return fi.i;
}

/*
====================
CL_UISystemCalls

The ui module is making a system call
====================
*/
intptr_t CL_UISystemCalls(intptr_t* args) {
	int qvmIndex = VM_UI;
	switch(args[0]) {
		case UI_KEY_SETBINDING: Key_SetBinding(args[1], VMA(2)); return 0;
		case UI_KEY_CLEARSTATES: Key_ClearStates(); return 0;
		case UI_KEY_SETCATCHER: Key_SetCatcher(args[1] | (Key_GetCatcher() & KEYCATCH_CONSOLE)); return 0;
		case UI_GETCLIPBOARDDATA: CL_GetClipboardData(VMA(1), args[2]); return 0;
		case UI_GETCLIENTSTATE: GetClientState(VMA(1)); return 0;
		case UI_GETCONFIGSTRING: return GetConfigString(args[1], VMA(2), args[3]);
		case UI_MEMORY_REMAINING: return Hunk_MemoryRemaining();
		case UI_GET_CDKEY: CLUI_GetCDKey(VMA(1), args[2]); return 0;
		case UI_SET_CDKEY: return 0;
		case UI_SET_PBCLSTATUS: return 0;
		case UI_S_STOPBACKGROUNDTRACK: S_StopBackgroundTrack(); return 0;
		case UI_S_STARTBACKGROUNDTRACK: S_StartBackgroundTrack(VMA(1), VMA(2)); return 0;
		case UI_CIN_PLAYCINEMATIC: Com_DPrintf("UI_CIN_PlayCinematic\n"); return CIN_PlayCinematic(VMA(1), args[2], args[3], args[4], args[5], args[6]);
		case UI_CIN_STOPCINEMATIC: return CIN_StopCinematic(args[1]);
		case UI_CIN_RUNCINEMATIC: return CIN_RunCinematic(args[1]);
		case UI_CIN_DRAWCINEMATIC: CIN_DrawCinematic(args[1]); return 0;
		case UI_CIN_SETEXTENTS: CIN_SetExtents(args[1], args[2], args[3], args[4], args[5]); return 0;
		case UI_VERIFY_CDKEY: return CL_CDKeyValidate(VMA(1), VMA(2));

#include "../q_sharedsyscalls.inc"
#include "../q_sharedsyscalls_client.inc"

		default: Com_Error(ERR_DROP, "Bad UI system trap: %ld", (long int)args[0]);
	}

	return 0;
}

/*
====================
CL_ShutdownUI
====================
*/
void CL_ShutdownUI(void) {
	Key_SetCatcher(Key_GetCatcher() & ~KEYCATCH_UI);
	cls.uiStarted = false;
	if(!uivm) {
		return;
	}
	VM_Call(uivm, UI_SHUTDOWN);
	VM_Free(uivm);
	uivm = NULL;
}

/*
====================
CL_InitUI
====================
*/
#define UI_OLD_API_VERSION 4

void CL_InitUI(void) {
	int v;

	uivm = VM_Create("ui", CL_UISystemCalls);
	if(!uivm) Com_Error(ERR_FATAL, "VM_Create on UI failed");

	// sanity check
	v = VM_Call(uivm, UI_GETAPIVERSION);
	if(v == UI_OLD_API_VERSION) {
		//		Com_Printf(S_COLOR_YELLOW "WARNING: loading old Quake III Arena User Interface version %d\n", v );
		// init for this gamestate
		VM_Call(uivm, UI_INIT, (clc.state >= CA_AUTHORIZING && clc.state < CA_ACTIVE));
	} else if(v != UI_API_VERSION) {
		// Free uivm now, so UI_SHUTDOWN doesn't get called later.
		VM_Free(uivm);
		uivm = NULL;

		Com_Error(ERR_DROP, "User Interface is version %d, expected %d", v, UI_API_VERSION);
		cls.uiStarted = false;
	} else {
		// init for this gamestate
		VM_Call(uivm, UI_INIT, (clc.state >= CA_AUTHORIZING && clc.state < CA_ACTIVE));
	}
}

#ifndef STANDALONE
bool UI_usesUniqueCDKey(void) {
	if(uivm) {
		return (VM_Call(uivm, UI_HASUNIQUECDKEY) == true);
	} else {
		return false;
	}
}
#endif

/*
====================
UI_GameCommand

See if the current console command is claimed by the ui
====================
*/
bool UI_GameCommand(void) {
	if(!uivm) {
		return false;
	}

	return VM_Call(uivm, UI_CONSOLE_COMMAND, cls.realtime);
}


