// Copyright (C) 2027 Noire's Mod [noire.dev] — GPLv2

#ifndef __UI_LOCAL_H__
#define __UI_LOCAL_H__

#include "../qcommon/q_shared.h"
#include "../renderercommon/tr_types.h"
#include "../qcommon/vm_sharedsyscalls.h"
#include "../qcommon/vm_sharedsyscalls_client.h"
#include "ui_public.h"
#include "../game/bg_public.h"

#define SHELL_STATE_FILE "nmre_state.bin"
#define UI_WINDOW_TITLE_HEIGHT (40.0 * shell.scale)

#define ETYPE_NULL 0
#define ETYPE_PICTURE 1
#define ETYPE_BUTTON 2
#define ETYPE_CHECKBOX 3
#define ETYPE_SLIDER 4
#define ETYPE_ACTION 5
#define ETYPE_SPIN 6
#define ETYPE_FIELD 7
#define ETYPE_LIST 8
#define ETYPE_WINDOWBUTTON 9

#define EMODE_NONE 0
#define EMODE_INT 1
#define EMODE_FLOAT 2

#define EMODE_NUMBER 1
#define EMODE_STRING 2

#define LSTYLE_NONE 0
#define LSTYLE_GRID 1
#define LSTYLE_LIST 2
#define LSTYLE_LIST_ICON 3

// selectedStyle flag: render the selected list entry with an accent outline.
#define UI_SELECTED_ACCENT_OUTLINE 1048576

#define LIST_ENTRY_DIRECTORY 0
#define LIST_ENTRY_FILE 1

#define LIST_FILETYPE_UNKNOWN 0
#define LIST_FILETYPE_DIRECTORY 1
#define LIST_FILETYPE_IMAGE 2
#define LIST_FILETYPE_MODEL 3
#define LIST_FILETYPE_AUDIO 4
#define LIST_FILETYPE_MAP 5
#define LIST_FILETYPE_CONFIG 6
#define LIST_FILETYPE_SCRIPT 7
#define LIST_FILETYPE_APPLICATION 8
#define LIST_FILETYPE_PLAYERMODEL 9
#define LIST_FILETYPE_GAMEITEM 10
#define LIST_FILETYPE_TOOL 11

#define LIST_PREVIEW_AUTO 0
#define LIST_PREVIEW_MODEL 1
#define LIST_PREVIEW_IMAGE 2
#define LIST_PREVIEW_NONE 3

// Static per-window UI list storage: four lists, with no per-operation malloc/free.
#define LIST_MAX_EXTENSION 16
#define LIST_MAX_ENTRIES 4096

#define ELEMENT_OPTIONLENGTH 64
#define ELEMENT_OPTIONSCOUNT 64
typedef struct {
	void* parentWindow;
	bool created;
	int type;
	int id;
	float baseX, baseY, baseW, baseH, x, y, w, h;
	char text[MAX_JS_STRINGSIZE];
	int style;
	int hoverStyle;
	int hoverColor;       // cgui color index while hovered; -1 disables hover color, 0 is color.empty.
	int selectColor;      // cgui color index while selected; -1 disables selection color, 0 is color.empty.
	int hoverTextColor;   // cgui text color while hovered; -1 keeps colorText, 0 is color.empty.
	int selectTextColor;  // cgui text color while selected; -1 keeps colorText, 0 is color.empty.
	int selectedStyle;
	float baseScale, scale;
	int colorText, colorBackground;
	int baseCorner, corner;
	int baseMargin, margin;
	char cvar[MAX_JS_STRINGSIZE];

	float value;
	float valueMod;

	float min, max;
	int mode;

	char bind[MAX_JS_STRINGSIZE];

	char options[ELEMENT_OPTIONSCOUNT][ELEMENT_OPTIONLENGTH];
	int optionsCount;

	char field[MAX_JS_STRINGSIZE];
	int fieldPosition;

	int listStyle;
	int scroll;
	float itemW, itemH;
	int col, row;
	float textY;

	int listID;
	int previewType;
	float baseScrollBarGutter;

	float baseMargin4[4], margin4[4];
} element_s;

typedef struct {
	char name[MAX_JS_STRINGSIZE];
	int type;
	int fileType;
	char path[MAX_JS_STRINGSIZE];
	char iconPath[MAX_JS_STRINGSIZE];
	char extension[LIST_MAX_EXTENSION];
	int previewType;
	int previewHandle;
	bool previewIsModel;
	bool previewPrepared;  // preview registration has already been attempted
	bool isHidden;
	bool selected;
} listEntry_s;

typedef struct {
	int count;
	int selectedItem;
	int visibleCount;  // Cached: avoids rescanning up to 4096 entries every frame.
	int hiddenCount;
	listEntry_s entry[LIST_MAX_ENTRIES];
} uiList_s;

#define WINDOW_MAX_ELEMENTS 512
#define WINDOW_MAX_LISTS 4
typedef struct {
	bool created;
	bool minimized;
	bool pinned;
	bool linked;
	bool keyboardCapture;
	int id;
	char nameID[MAX_JS_STRINGSIZE];
	char name[MAX_JS_STRINGSIZE];
	char icon[MAX_JS_STRINGSIZE];
	int style;
	float baseW, baseH, x, y, w, h;
	int colorText, colorTitle, colorBackground;
	float scaleFactor;
	int focusedElement;
	int keyCapture;
	int elementHighWaterMark;  // Exclusive end of the populated element range.
	element_s element[WINDOW_MAX_ELEMENTS];
	uiList_s lists[WINDOW_MAX_LISTS];
	float worldX, worldY, worldZ;
	float worldScale;
	bool worldDisable;
	float worldCursorScale;
	float worldMoveDist;
} window_s;

typedef struct {
	bool saved;
	char nameID[MAX_JS_STRINGSIZE];
	float x, y;
	float scaleFactor;
} saveState_s;

#define SHELL_MAX_WINDOWS 16
typedef struct {
	int cursorX, cursorY;
	bool cursorIsDragging;
	bool cursorIsMovingDesktop;
	bool rendered;
	int debug;
	bool onMap;
	int focusedWindow;
	int activeWindow;
	bool listScrollDragging;
	int listScrollWindow;
	int listScrollElement;
	float listScrollGrabOffset;
	int zOrder[SHELL_MAX_WINDOWS];
	window_s window[SHELL_MAX_WINDOWS];
	saveState_s saveState[SHELL_MAX_WINDOWS];
	float scale;
	int windowCorner;
	bool windowOutline;
	bool windowColoredOutline;

} shell_s;
extern shell_s shell;

// Функции вызываемые из движка
int UI_Init(void);
int UI_Shutdown(void);
int UI_KeyEvent(int key, bool down, bool isChar);
int UI_MouseEvent(int dx, int dy);
int UI_Refresh(void);
int UI_IsFullscreen(void);
int UI_SetActiveMenu(uiMenuCommand_t cmd);
bool UI_ConsoleCommand(void);
int UI_DrawConnectScreen(void);

// Функции подключенные к JS
bool UI_ItemFocused(element_s* element);
bool UI_CursorInWindowRect(window_s* window, float x, float y, float w, float h);
void UI_Move3DWindow(int windowID, float distance);
void UI_CloseWindow(int windowID);
void UI_ClearWindow(int windowID, int min, int max);
int UI_GetElementFree(int windowID);
int UI_Window(int windowID, char* nameid, char* name, char* icon, int style, float w, float h, int colorText, int colorTitle, int colorBackground);
int UI_WindowButton(int windowID, int elementID, float x, char* text, int style, int color, float scale);
int UI_Picture(int windowID, int elementID, float x, float y, float w, float h, char* picture, int style, int color);
int UI_Button(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale);
int UI_Checkbox(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar);
int UI_Slider(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar, float min, float max, int mode);
int UI_Action(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar);
int UI_Spin(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar, int mode);
int UI_Field(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar);
int UI_List(int windowID, int elementID, float x, float y, float w, float h, float scale, int col, int row, int listStyle, int listID);
int UI_ListAddFiles(int windowID, int listID, const char* folder, const char* extension, const char* iconDir, int previewType);
void UI_ListSetCount(int windowID, int listID, int count);
void UI_ListClear(int windowID, int listID);
void UI_ListRefreshPreview(int windowID, int elementID);
void UI_SetMargin(int windowID, int elementID, float x, float y, float w, float h);
float UI_ElementTextWidth(int windowID, int elementID);

// Вызовы движка
void trap_Key_SetBinding(int keynum, const char* binding);
void trap_Key_ClearStates(void);
void trap_Key_SetCatcher(int catcher);
void trap_GetClipboardData(char* buf, int bufsize);
void trap_GetClientState(uiClientState_t* state);
int trap_GetConfigString(int index, char* buff, int buffsize);
int trap_LAN_GetServerCount(int source);
void trap_LAN_GetServerAddressString(int source, int n, char* buf, int buflen);
void trap_LAN_GetServerInfo(int source, int n, char* buf, int buflen);
int trap_LAN_GetPingQueueCount(void);
int trap_LAN_ServerStatus(const char* serverAddress, char* serverStatus, int maxLen);
void trap_LAN_ClearPing(int n);
void trap_LAN_GetPing(int n, char* buf, int buflen, int* pingtime);
void trap_LAN_GetPingInfo(int n, char* buf, int buflen);
int trap_MemoryRemaining(void);
void trap_GetCDKey(char* buf, int buflen);
void trap_SetCDKey(char* buf);
bool trap_VerifyCDKey(const char* key, const char* chksum);
void trap_SetPbClStatus(int status);
#endif
