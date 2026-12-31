// Copyright (C) 2027 Noire's Mod [noire.dev] — GPLv2

#include "../qcommon/vm_javascript.h"
#include <math.h>

shell_s shell;

static void UI_ListPreparePreview(int windowID, int listID, listEntry_s* entry);

Q_EXPORT intptr_t vmMain(int command, int arg0, int arg1, int arg2, int arg3, int arg4, int arg5, int arg6, int arg7, int arg8, int arg9, int arg10, int arg11) {  // Точка входа движка (функция должна быть первой)
	switch(command) {
		case UI_GETAPIVERSION: return UI_API_VERSION;
		case UI_INIT: return UI_Init();
		case UI_SHUTDOWN: return UI_Shutdown();
		case UI_KEY_EVENT: return UI_KeyEvent(arg0, (bool)arg1, (bool)arg2);
		case UI_MOUSE_EVENT: return UI_MouseEvent(arg0, arg1);
		case UI_REFRESH: return UI_Refresh();
		case UI_IS_FULLSCREEN: return UI_IsFullscreen();
		case UI_SET_ACTIVE_MENU: return UI_SetActiveMenu(arg0);
		case UI_CONSOLE_COMMAND: return UI_ConsoleCommand();
		case UI_DRAW_CONNECT_SCREEN: return UI_DrawConnectScreen();
		case UI_HASUNIQUECDKEY: return true;

		case GETVMCONTEXT: VMContext(&vmargs, &vmresult); return 0;
		case VMCALL: VMCall(arg0); return 0;
		default: trap_Error("ui.vm: unknown command"); break;
	}

	return -1;
}

void QDECL Com_Error(int level, const char* error, ...) {
	va_list argptr;
	char text[1024];

	va_start(argptr, error);
	Q_vsnprintf(text, sizeof(text), error, argptr);
	va_end(argptr);

	trap_Error(text);
}

void QDECL Com_Printf(const char* msg, ...) {
	va_list argptr;
	char text[1024];

	va_start(argptr, msg);
	Q_vsnprintf(text, sizeof(text), msg, argptr);
	va_end(argptr);

	trap_Print(text);
}

#define POOLSIZE (1024 * 1024) * 4
static char memoryPool[POOLSIZE];
static int allocPoint;

void* UI_Alloc(int size) {
	char* p;

	if(allocPoint + size > POOLSIZE) return NULL;

	p = &memoryPool[allocPoint];
	allocPoint += (size + 31) & ~31;
	return p;
}

void UI_InitMemory(void) { allocPoint = 0; }

static void UI_Status(void) {  // Проверка статуса UI
	char svinfo[MAX_INFO_STRING];
	uiClientState_t cstate;

	trap_GetClientState(&cstate);

	trap_GetConfigString(CS_SERVERINFO, svinfo, MAX_INFO_STRING);
	shell.onMap = (strlen(svinfo) <= 0 && cstate.connState < CA_LOADING) ? false : true;
}

static void UI_OpenShell(void) {  // Открытие UI
	trap_Cvar_Set("ui.control", "0");
	UI_Status();
	if(trap_Key_GetCatcher() & KEYCATCH_UI) return;
	trap_Key_SetCatcher(KEYCATCH_UI);
}

static void UI_CloseShell(void) {  // Закрытие UI (состояние сохраняется)
	trap_Key_SetCatcher(trap_Key_GetCatcher() & ~KEYCATCH_UI);
	trap_Key_ClearStates();
	shell.listScrollDragging = false;
	shell.listScrollWindow = NONE;
	shell.listScrollElement = NONE;
	shell.rendered = false;
}

static void UI_ShellInit(void) {  // Инициализация Shell
	int i;

	memset(&shell, 0, sizeof(shell));
	shell.scale = trap_Cvar_VariableValue("shell.global.scale");
	shell.activeWindow = NONE;
	shell.focusedWindow = NONE;
	shell.listScrollWindow = NONE;
	shell.listScrollElement = NONE;
	shell.windowCorner = trap_Cvar_VariableValue("shell.window.corner");
	shell.windowOutline = trap_Cvar_VariableValue("shell.window.outline");
	shell.windowColoredOutline = trap_Cvar_VariableValue("shell.window.coloredOutline");
	UI_Status();
	JS_ShellInit();
	for(i = 0; i < SHELL_MAX_WINDOWS; i++) shell.zOrder[i] = i;
}

static void UI_HotReload(void) {  // Перезапуск JS контекста и повторная инициализация Shell
	trap_SendConsoleCommand(EXEC_NOW, "js.restart \n");
	UI_Shutdown();
	UI_Init();
}

int UI_Init(void) {  // Инициализация UI и загрузка состояния
	fileHandle_t stateFile = 0;
	int stateLen = 0;
	int i;
	int lastWindow = 0;

	trap_Print("NMRE: init... \n");
	JS_SystemInit(VM_UI);
	CL_UIInit();
	UI_ShellInit();

	for(i = SHELL_MAX_WINDOWS - 1; i > 0; i--) {
		if(shell.window[i].created) {
			lastWindow = i + 1;
			break;
		}
	}

	stateLen = trap_FS_FOpenFile(SHELL_STATE_FILE, &stateFile, FS_READ);
	if(stateFile && stateLen > 0) {
		trap_Print("NMRE: loading state... \n");
		trap_FS_Read(shell.saveState, sizeof(shell.saveState), stateFile);

		for(i = 0; i < SHELL_MAX_WINDOWS; i++) {
			window_s* window = &shell.window[lastWindow];
			saveState_s* savedWindow = &shell.saveState[i];

			if(!savedWindow->saved) continue;

			JS_LaunchApp(savedWindow->nameID);

			window->x = savedWindow->x;
			window->y = savedWindow->y;
			window->scaleFactor = savedWindow->scaleFactor;
			lastWindow += 1;
		}
		trap_FS_FCloseFile(stateFile);
		trap_Print("NMRE: state loaded! \n");
	}

	return 0;
}

int UI_Shutdown(void) {  // Выключение UI и сохранение состояния
	fileHandle_t stateFile = 0;
	int i;

	trap_Print("NMRE: shutdown... \n");
	trap_Print("NMRE: saving state... \n");

	memset(&shell.saveState, 0, sizeof(shell.saveState));
	for(i = 0; i < SHELL_MAX_WINDOWS; i++) {
		window_s* window = &shell.window[shell.zOrder[i]];
		saveState_s* savedWindow = &shell.saveState[(SHELL_MAX_WINDOWS - 1) - i];

		if(!window->created) continue;
		if(window->style & UI_NOSAVE) continue;
		if(!strlen(window->nameID)) continue;
		savedWindow->saved = true;
		StringCopy(savedWindow->nameID, window->nameID, MAX_JS_STRINGSIZE);
		savedWindow->x = window->x;
		savedWindow->y = window->y;
		savedWindow->scaleFactor = window->scaleFactor;
	}
	trap_FS_FOpenFile(SHELL_STATE_FILE, &stateFile, FS_WRITE);
	trap_FS_Write(&shell.saveState, sizeof(shell.saveState), stateFile);
	trap_FS_FCloseFile(stateFile);
	trap_Print("NMRE: state saved! \n");

	for(i = 0; i < SHELL_MAX_WINDOWS; i++) {
		if(!shell.window[i].created || !strlen(shell.window[i].nameID)) continue;
		JS_ShellShutdown(i);
	}

	return 0;
}

static void UI_AdjustToWindow(element_s* element) {  // Локальная позиция внутри окна к глобальной позиции
	window_s* window = (window_s*)element->parentWindow;
	float scale = window->scaleFactor;
	int i;

	element->x = (element->baseX * scale) + window->x;
	element->y = (element->baseY * scale) + window->y;
	element->w = element->baseW * scale;
	element->h = element->baseH * scale;
	element->scale = element->baseScale * scale;
	element->corner = element->baseCorner * scale;
	element->margin = element->baseMargin * scale;
	if(element->type == ETYPE_LIST) {
		element->w = ((element->baseW * element->col) + element->baseScrollBarGutter) * scale;
		element->h = (element->baseH * element->row) * scale;
		element->itemW = element->baseW * scale;
		element->itemH = element->baseH * scale;
		for(i = 0; i < 4; i++) element->margin4[i] = element->baseMargin4[i] * scale;
	}
	if(element->type == ETYPE_WINDOWBUTTON) {
		float posX = window->x + window->w;
		float marginX = 8 * shell.scale;
		float buttonX = posX - ((element->baseH + marginX) * (element->baseX + 1));

		element->x = buttonX;
		element->y = element->baseY + window->y;
		element->w = element->baseW;
		element->h = element->baseH;
		element->scale = element->baseScale * shell.scale;
		element->corner = element->baseCorner;
	}
}

static void UI_ScaleToWindow(window_s* window) {  // Применение масштабирования к окну
	if(window->style & UI_NOSCALE) window->scaleFactor = 1.00;
	window->w = window->baseW * window->scaleFactor;
	window->h = window->baseH * window->scaleFactor;
}

static bool UI_ElementIsVisible(element_s* element) {  // Проверка видимости элемента
	if(element->x > glconfig.vidWidth) return false;   // проверка +X
	if(element->y > glconfig.vidHeight) return false;  // проверка +Y
	if((element->x + element->w) < 0) return false;    // проверка -X
	if((element->y + element->h) < 0) return false;    // проверка -Y
	return true;
}

static bool UI_CursorOnItem(element_s* element) {  // Проверка мыши на элементе
	window_s* window = (window_s*)element->parentWindow;

	if(shell.cursorX < element->x || shell.cursorY < element->y || shell.cursorX > element->x + element->w || shell.cursorY > element->y + element->h) return false;
	return true;
}

bool UI_ItemFocused(element_s* element) {  // Проверка мыши на элементе в окне
	window_s* window = (window_s*)element->parentWindow;

	if(shell.focusedWindow != window->id) return false;
	if(window->focusedElement != element->id) return false;

	return true;
}

static bool UI_CursorInRect(float x, float y, float w, float h) {  // Проверка мыши в области
	if(shell.cursorX < x || shell.cursorY < y || shell.cursorX > x + w || shell.cursorY > y + h) return false;
	return true;
}

bool UI_CursorInWindowRect(window_s* window, float x, float y, float w, float h) {  // Проверка мыши в координатах окна
	if(shell.activeWindow != window->id) return false;
	if(shell.cursorX < (x * window->scaleFactor) + window->x || shell.cursorY < (y * window->scaleFactor) + window->y || shell.cursorX > ((x * window->scaleFactor) + window->x) + w * window->scaleFactor || shell.cursorY > ((y * window->scaleFactor) + window->y) + h * window->scaleFactor) return false;
	return true;
}

static float UI_SliderValue(float min, float max, float x, float w) {  // Значение слайдера из позиции мыши
	float local_x = (float)shell.cursorX - x;

	if(local_x < 0.0f) local_x = 0.0f;
	if(local_x > w) local_x = w;

	return min + (local_x / w) * (max - min);
}

static int UI_ListVisibleCount(const uiList_s* list) {
	if(!list) return 0;
	return list->visibleCount;
}

static void UI_ListClampScroll(element_s* element, const uiList_s* list) {
	int visibleCount, pageSize, columns, maxScroll;
	if(!element || !list) return;
	visibleCount = UI_ListVisibleCount(list);
	columns = (int)fmax(1.0, (double)element->col);
	pageSize = (int)fmax(1.0, (double)(element->col * element->row));
	maxScroll = visibleCount > pageSize ? ((visibleCount - pageSize + columns - 1) / columns) * columns : 0;
	if(element->scroll < 0) element->scroll = 0;
	if(element->scroll > maxScroll) element->scroll = maxScroll;
}

typedef struct {
	float x, y, w, h;
	float thumbY, thumbH;
	int columns;
	int maxScrollRows;
} uiListScrollBar_s;

static bool UI_ListGetScrollBarMetrics(element_s* element, const uiList_s* list, uiListScrollBar_s* bar) {
	int visibleCount, totalRows, visibleRows, scrollRows;
	float uiScale, inset, trackH, minThumb;
	if(!element || !list || !bar) return false;
	memset(bar, 0, sizeof(*bar));

	visibleCount = UI_ListVisibleCount(list);
	bar->columns = (int)fmax(1.0, (double)element->col);
	visibleRows = (int)fmax(1.0, (double)element->row);
	totalRows = (visibleCount + bar->columns - 1) / bar->columns;
	if(totalRows <= visibleRows) return false;

	uiScale = (float)fmax(0.75, (double)shell.scale);
	inset = 2.0f * uiScale;
	bar->w = 10.5f * uiScale;
	bar->x = element->x + element->w - bar->w - inset;
	bar->y = element->y + inset;
	trackH = element->h - inset * 2.0f;
	if(trackH <= 1.0f) return false;
	bar->h = trackH;
	bar->maxScrollRows = totalRows - visibleRows;

	minThumb = 20.0f * uiScale;
	bar->thumbH = (float)fmax((double)minThumb, (double)(trackH * ((float)visibleRows / (float)totalRows)));
	if(bar->thumbH > trackH) bar->thumbH = trackH;
	scrollRows = element->scroll / bar->columns;
	if(scrollRows < 0) scrollRows = 0;
	if(scrollRows > bar->maxScrollRows) scrollRows = bar->maxScrollRows;
	bar->thumbY = bar->y + (trackH - bar->thumbH) * ((float)scrollRows / (float)bar->maxScrollRows);
	return true;
}

static void UI_ListScrollToCursor(element_s* element, const uiList_s* list, float cursorY, float grabOffset) {
	uiListScrollBar_s bar;
	float usableH, ratio;
	int scrollRows;
	if(!UI_ListGetScrollBarMetrics(element, list, &bar)) return;
	usableH = bar.h - bar.thumbH;
	if(usableH <= 0.0f) return;
	ratio = (cursorY - grabOffset - bar.y) / usableH;
	if(ratio < 0.0f) ratio = 0.0f;
	if(ratio > 1.0f) ratio = 1.0f;
	scrollRows = (int)floor((double)(ratio * (float)bar.maxScrollRows) + 0.5);
	element->scroll = scrollRows * bar.columns;
	UI_ListClampScroll(element, list);
}

static bool UI_ListBeginScrollDrag(element_s* element, uiList_s* list) {
	window_s* window;
	uiListScrollBar_s bar;
	float hitSlop;
	if(!element || !list || !UI_ListGetScrollBarMetrics(element, list, &bar)) return false;
	window = (window_s*)element->parentWindow;
	hitSlop = 2.0f * (float)fmax(0.75, (double)shell.scale);
	if(!UI_CursorInRect(bar.x - hitSlop, bar.y, bar.w + hitSlop * 2.0f, bar.h)) return false;

	shell.listScrollDragging = true;
	shell.listScrollWindow = window->id;
	shell.listScrollElement = element->id;
	if(UI_CursorInRect(bar.x - hitSlop, bar.thumbY, bar.w + hitSlop * 2.0f, bar.thumbH)) {
		shell.listScrollGrabOffset = (float)shell.cursorY - bar.thumbY;
	} else {
		// Clicking the track moves the thumb toward the clicked position.
		shell.listScrollGrabOffset = bar.thumbH * 0.5f;
	}
	UI_ListScrollToCursor(element, list, (float)shell.cursorY, shell.listScrollGrabOffset);
	return true;
}

static void UI_ListUpdateScrollDrag(void) {
	window_s* window;
	element_s* element;
	uiList_s* list;
	uiListScrollBar_s bar;
	if(!shell.listScrollDragging || !shell.cursorIsDragging) return;
	if(shell.listScrollWindow < 0 || shell.listScrollWindow >= SHELL_MAX_WINDOWS || shell.listScrollElement < 0 || shell.listScrollElement >= WINDOW_MAX_ELEMENTS) {
		shell.listScrollDragging = false;
		return;
	}
	window = &shell.window[shell.listScrollWindow];
	element = &window->element[shell.listScrollElement];
	if(!window->created || !element->created || element->type != ETYPE_LIST || element->listID < 0 || element->listID >= WINDOW_MAX_LISTS) {
		shell.listScrollDragging = false;
		return;
	}
	UI_AdjustToWindow(element);
	list = &window->lists[element->listID];
	if(!UI_ListGetScrollBarMetrics(element, list, &bar)) {
		shell.listScrollDragging = false;
		return;
	}
	UI_ListScrollToCursor(element, list, (float)shell.cursorY, shell.listScrollGrabOffset);
}

static void UI_ListClearHiddenSelection(element_s* element, uiList_s* list) {
	int i;
	if(!element || !list) return;
	if(list->selectedItem >= 0 && (list->selectedItem >= list->count || list->entry[list->selectedItem].isHidden)) {
		list->selectedItem = -1;
		for(i = 0; i < list->count; i++) list->entry[i].selected = false;
		element->value = 0;
		element->field[0] = '\0';
	} else if(list->selectedItem >= 0) {
		element->value = list->selectedItem;
		StringCopy(element->field, list->entry[list->selectedItem].name, MAX_JS_STRINGSIZE);
	} else {
		element->value = 0;
		element->field[0] = '\0';
	}
}

static void UI_GeneralCallback(element_s* e) {  // Обработка активации элемента
	switch(e->type) {
		case ETYPE_CHECKBOX:
			e->value = (e->value > 0) ? 0 : 1;
			if(strlen(e->cvar)) trap_Cvar_Set(e->cvar, va("%f", e->value));
			break;
		case ETYPE_SLIDER:
			if(UI_CursorOnItem(e)) {
				if(e->mode == EMODE_INT) e->value = (int)(UI_SliderValue(e->min, e->max, e->x + (e->w * 0.5), (e->w * 0.5) - e->margin));
				if(e->mode == EMODE_FLOAT) e->value = UI_SliderValue(e->min, e->max, e->x + (e->w * 0.5), (e->w * 0.5) - e->margin);
			}
			if(strlen(e->cvar)) trap_Cvar_Set(e->cvar, va("%f", e->value * e->valueMod));
			break;
		case ETYPE_ACTION: shell.window[shell.activeWindow].keyCapture = e->id; break;
		case ETYPE_SPIN:
			e->value = (e->value < e->optionsCount - 1) ? e->value + 1 : 0;
			if(e->mode == EMODE_NUMBER)
				trap_Cvar_Set(e->cvar, va("%f", e->value * e->valueMod));
			else if(e->mode == EMODE_STRING)
				trap_Cvar_Set(e->cvar, va("%s", e->options[(int)e->value]));
			break;
		case ETYPE_FIELD: shell.window[shell.activeWindow].keyCapture = e->id; break;
		case ETYPE_LIST: {
			window_s* window = (window_s*)e->parentWindow;
			uiList_s* list;
			int rawIndex, visibleIndex = 0, pageIndex = 0;
			bool selected = false;

			if(e->listID < 0 || e->listID >= WINDOW_MAX_LISTS) break;
			list = &window->lists[e->listID];
			UI_ListClampScroll(e, list);
			if(UI_ListBeginScrollDrag(e, list)) break;
			rawIndex = list->hiddenCount ? 0 : e->scroll;
			visibleIndex = list->hiddenCount ? 0 : e->scroll;
			for(; rawIndex < list->count && !selected; rawIndex++) {
				listEntry_s* entry = &list->entry[rawIndex];
				int row, col;
				if(entry->isHidden) continue;
				if(visibleIndex++ < e->scroll) continue;
				pageIndex = visibleIndex - e->scroll - 1;
				if(pageIndex >= e->col * e->row) break;
				row = pageIndex / e->col;
				col = pageIndex % e->col;
				if(UI_CursorInRect(e->x + (e->itemW * col), e->y + (e->itemH * row), e->itemW, e->itemH)) {
					int selectedIndex;
					for(selectedIndex = 0; selectedIndex < list->count; selectedIndex++) list->entry[selectedIndex].selected = (selectedIndex == rawIndex);
					list->selectedItem = rawIndex;
					e->value = rawIndex;
					StringCopy(e->field, entry->name, MAX_JS_STRINGSIZE);
					selected = true;
				}
			}
			break;
		}
		default: break;
	}
}

static void UI_SecondaryCallback(element_s* e) {  // Обработка альтернативной активации элемента
	int i;

	switch(e->type) {
		case ETYPE_CHECKBOX:
			if(strlen(e->cvar)) trap_Cvar_Set(e->cvar, NULL);
			e->value = trap_Cvar_VariableValue(e->cvar);
			break;
		case ETYPE_SLIDER:
			if(strlen(e->cvar)) trap_Cvar_Set(e->cvar, NULL);
			e->value = trap_Cvar_VariableValue(e->cvar);
			break;
		case ETYPE_SPIN:
			if(strlen(e->cvar)) trap_Cvar_Set(e->cvar, NULL);
			if(e->mode == EMODE_NUMBER) {
				e->value = trap_Cvar_VariableValue(e->cvar);
			} else if(e->mode == EMODE_STRING) {
				for(i = 0; i < e->optionsCount; i++) {
					if(!strcmp(trap_Cvar_VariableString(e->cvar), e->options[i])) e->value = i;
				}
			}
			break;
		case ETYPE_FIELD:
			if(strlen(e->cvar)) trap_Cvar_Set(e->cvar, NULL);
			StringCopy(e->field, trap_Cvar_VariableString(e->cvar), MAX_JS_STRINGSIZE);
			break;
		default: break;
	}
}

static void UI_KeyCallback(element_s* e, int key) {  // Обработка клавиш для элемента
	window_s* window = (window_s*)e->parentWindow;

	switch(e->type) {
		case ETYPE_LIST: {
			uiList_s* list;
			int visibleCount;
			if(e->listID < 0 || e->listID >= WINDOW_MAX_LISTS) break;
			list = &window->lists[e->listID];
			visibleCount = UI_ListVisibleCount(list);
			if(key == K_MWHEELUP && e->scroll - e->col >= 0) e->scroll -= e->col;
			if(key == K_MWHEELDOWN && e->scroll + (e->col * e->row) < visibleCount) e->scroll += e->col;
			UI_ListClampScroll(e, list);
			break;
		}
		default: break;
	}
}

static void UI_WindowToTop(int windowID) {  // Перенос окна на пережний план
	int pos, temp, i;

	if(shell.window[windowID].style & UI_NOZORDER) return;
	for(pos = 0; pos < SHELL_MAX_WINDOWS; pos++) {
		if(shell.zOrder[pos] == windowID) break;
	}
	if(pos == SHELL_MAX_WINDOWS) return;

	temp = shell.zOrder[pos];
	for(i = pos; i < SHELL_MAX_WINDOWS - 1; i++) shell.zOrder[i] = shell.zOrder[i + 1];
	shell.zOrder[SHELL_MAX_WINDOWS - 1] = temp;
}

void UI_Move3DWindow(int windowID, float distance) {  // 3D окна в координатах мира
	window_s* window = &shell.window[windowID];
	vec3_t viewOrg;
	vec3_t viewAxis[3];
	vec3_t worldOrg;

	viewOrg[0] = trap_Cvar_VariableValue("cgame.vieworg[0]");
	viewOrg[1] = trap_Cvar_VariableValue("cgame.vieworg[1]");
	viewOrg[2] = trap_Cvar_VariableValue("cgame.vieworg[2]");

	viewAxis[0][0] = trap_Cvar_VariableValue("cgame.viewaxis[0][0]");
	viewAxis[0][1] = trap_Cvar_VariableValue("cgame.viewaxis[0][1]");
	viewAxis[0][2] = trap_Cvar_VariableValue("cgame.viewaxis[0][2]");
	viewAxis[1][0] = trap_Cvar_VariableValue("cgame.viewaxis[1][0]");
	viewAxis[1][1] = trap_Cvar_VariableValue("cgame.viewaxis[1][1]");
	viewAxis[1][2] = trap_Cvar_VariableValue("cgame.viewaxis[1][2]");
	viewAxis[2][0] = trap_Cvar_VariableValue("cgame.viewaxis[2][0]");
	viewAxis[2][1] = trap_Cvar_VariableValue("cgame.viewaxis[2][1]");
	viewAxis[2][2] = trap_Cvar_VariableValue("cgame.viewaxis[2][2]");

	if(distance < 0.01)
		VectorMA(viewOrg, window->worldMoveDist, viewAxis[0], worldOrg);
	else
		VectorMA(viewOrg, distance, viewAxis[0], worldOrg);
	window->worldX = worldOrg[0];
	window->worldY = worldOrg[1];
	window->worldZ = worldOrg[2];
}

int UI_KeyEvent(int key, bool isDown, bool isChar) {  // [SAFE] Обработка событий ввода UI
	element_s* element = NULL;
	window_s* activeWindow = NULL;
	window_s* focusedWindow = NULL;
	bool keyCapture = false;
	int i;

	if(!isDown) {  // Обработка поднятия клавиш
		if(key == K_MOUSE1) {
			shell.cursorIsDragging = false;
			shell.listScrollDragging = false;
			shell.listScrollWindow = NONE;
			shell.listScrollElement = NONE;
		}
		if(key == K_ALT) shell.cursorIsMovingDesktop = false;
		return 0;
	}

	if(key == K_MOUSE1) {  // Активация окна при нажатии мыши
		shell.cursorIsDragging = true;
		shell.activeWindow = shell.focusedWindow;
		if(shell.activeWindow != NONE) UI_WindowToTop(shell.activeWindow);
	}

	if(key == K_ALT) shell.cursorIsMovingDesktop = true;

	if(shell.activeWindow != NONE) activeWindow = &shell.window[shell.activeWindow];
	if(shell.focusedWindow != NONE) focusedWindow = &shell.window[shell.focusedWindow];

	if(focusedWindow != NULL && !(focusedWindow->style & UI_NOSCALE)) {  // Изменения размера окна колесиком мыши
		if(focusedWindow->linked) {
			if(key == K_MWHEELDOWN && shell.cursorIsMovingDesktop) {
				focusedWindow->worldScale = clamp(focusedWindow->worldScale - 0.050000, 0.50, 50.00);
				return 0;
			}
			if(key == K_MWHEELUP && shell.cursorIsMovingDesktop) {
				focusedWindow->worldScale = clamp(focusedWindow->worldScale + 0.050000, 0.50, 50.00);
				return 0;
			}
		} else {
			if(key == K_MWHEELDOWN && shell.cursorY < focusedWindow->y) {
				focusedWindow->scaleFactor = clamp(focusedWindow->scaleFactor - 0.050000, 0.50, 50.00);
				return 0;
			}
			if(key == K_MWHEELUP && shell.cursorY < focusedWindow->y) {
				focusedWindow->scaleFactor = clamp(focusedWindow->scaleFactor + 0.050000, 0.50, 50.00);
				return 0;
			}
		}
	}

	if(activeWindow != NULL && activeWindow->keyCapture != NONE && key != K_MOUSE1) {  // Выбор элемента
		element = &activeWindow->element[activeWindow->keyCapture];
		keyCapture = true;
	} else if(activeWindow != NULL) {
		if(activeWindow->focusedElement != NONE) element = &activeWindow->element[activeWindow->focusedElement];
	}

	if(keyCapture && element->type == ETYPE_ACTION) {
		if(key != K_ESCAPE) {
			for(i = 0; i < MAX_KEYS; i++) {
				if(!strcmp(element->cvar, cgui.binds[i])) trap_Key_SetBinding(i, "");
			}
			trap_Key_SetBinding(key, element->cvar);
			for(i = 0; i < MAX_KEYS; i++) {
				trap_Key_GetBindingBuf(i, cgui.binds[i], 256);
				if(!strcmp(element->cvar, cgui.binds[i])) trap_Key_KeynumToStringBuf(i, element->bind, 256);
			}
			activeWindow->keyCapture = NONE;
		}
		return 0;
	} else if(keyCapture && element->type == ETYPE_FIELD) {
		int len;
		len = strlen(element->field);

		if(isChar && (key < 0 || key >= 32) && key != 127 && len < MAX_JS_STRINGSIZE - 1) {
			char utf8[5] = {0};
			int bytes = 0;

			if(key < 0x80) {
				utf8[0] = (char)key;
				bytes = 1;
			} else if(key < 0x800) {
				utf8[0] = 0xC0 | (key >> 6);
				utf8[1] = 0x80 | (key & 0x3F);
				bytes = 2;
			} else if(key < 0x10000) {
				utf8[0] = 0xE0 | (key >> 12);
				utf8[1] = 0x80 | ((key >> 6) & 0x3F);
				utf8[2] = 0x80 | (key & 0x3F);
				bytes = 3;
			} else if(key < 0x110000) {
				utf8[0] = 0xF0 | (key >> 18);
				utf8[1] = 0x80 | ((key >> 12) & 0x3F);
				utf8[2] = 0x80 | ((key >> 6) & 0x3F);
				utf8[3] = 0x80 | (key & 0x3F);
				bytes = 4;
			}

			if(element->fieldPosition < 0) element->fieldPosition = len;
			if(element->fieldPosition <= len && len + bytes <= MAX_JS_STRINGSIZE - 1) {
				memmove(element->field + element->fieldPosition + bytes, element->field + element->fieldPosition, len - element->fieldPosition + 1);
				memcpy(element->field + element->fieldPosition, utf8, bytes);
				element->fieldPosition += bytes;
				element->field[len + bytes] = '\0';
			}
		} else if(!isChar) {
			len = strlen(element->field);
			if(element->fieldPosition < 0) element->fieldPosition = len;

			if(key == K_LEFTARROW) {
				if(element->fieldPosition > 0) {
					element->fieldPosition--;
					while(element->fieldPosition > 0 && (element->field[element->fieldPosition] & 0xC0) == 0x80) element->fieldPosition--;
				}
			} else if(key == K_RIGHTARROW) {
				if(element->fieldPosition < len) {
					element->fieldPosition++;
					while(element->fieldPosition < len && (element->field[element->fieldPosition] & 0xC0) == 0x80) element->fieldPosition++;
				}
			} else if(key == K_BACKSPACE) {
				if(element->fieldPosition > 0) {
					int start = element->fieldPosition - 1;
					while(start > 0 && (element->field[start] & 0xC0) == 0x80) start--;
					memmove(element->field + start, element->field + element->fieldPosition, len - element->fieldPosition + 1);
					element->fieldPosition = start;
				}
			} else if(key == K_HOME) {
				element->fieldPosition = 0;
			} else if(key == K_END) {
				element->fieldPosition = len;
			} else if(key == K_DEL) {
				UI_KeyEvent(K_RIGHTARROW, true, false);
				UI_KeyEvent(K_BACKSPACE, true, false);
			} else if(key == K_ENTER) {
				if(strlen(element->cvar)) trap_Cvar_Set(element->cvar, element->field);
				JS_ShellCallback(activeWindow->id, element->id, key);
			} else if(key == K_ESCAPE) {
				if(strlen(element->cvar)) trap_Cvar_Set(element->cvar, element->field);
				JS_ShellCallback(activeWindow->id, element->id, key);
			}
		}
	}

	if(activeWindow != NULL && (key == K_ESCAPE || key == K_ENTER)) activeWindow->keyCapture = NONE;

	if(!keyCapture) {
		switch(key) {  // Обработка глобальных клавиш
			case K_ESCAPE:
				if(shell.rendered) UI_CloseShell();
				break;
			case K_F5: UI_HotReload(); break;
			case K_F12: shell.debug = !shell.debug; break;
		}
	}

	if(activeWindow != NULL) {
		if(!isChar) JS_ShellKey(key, activeWindow->id);
	}

	if(element != NULL) {  // Обработка нажатий по элементам
		switch(key) {
			case K_MOUSE1:
				if(UI_CursorOnItem(element)) UI_GeneralCallback(element);
				break;
			case K_MOUSE2:
				if(UI_CursorOnItem(element)) UI_SecondaryCallback(element);
				break;
			default: UI_KeyCallback(element, key); break;
		}
		if(UI_CursorOnItem(element) && element->type != ETYPE_FIELD && !(element->type == ETYPE_LIST && shell.listScrollDragging)) {
			JS_ShellCallback(activeWindow->id, element->id, key);
		}
	}

	return 0;
}

int UI_MouseEvent(int dx, int dy) {  // Обработка событий мыши UI
	int i;

	for(i = SHELL_MAX_WINDOWS - 1; i >= 0; i--) {  // Проверка и обработка перетаскивания окна
		window_s* window = &shell.window[shell.zOrder[i]];

		if(trap_Cvar_VariableIntegerValue("ui.control")) break;
		if(!shell.cursorIsDragging) break;
		if(!window->minimized && UI_CursorInRect(window->x, window->y, window->w, window->h)) break;
		if(window->style & UI_NOTITLE) continue;

		if(UI_CursorInRect(window->x, window->y - UI_WINDOW_TITLE_HEIGHT, window->w, UI_WINDOW_TITLE_HEIGHT)) {
			window->x = clamp(window->x + dx, 0 - (window->w * 0.5), glconfig.vidWidth - (window->w * 0.5));
			window->y = clamp(window->y + dy, 0 + UI_WINDOW_TITLE_HEIGHT, glconfig.vidHeight);
			if(window->x >= -10 * cgui.scale && window->x <= 10 * cgui.scale && abs(dx) <= 1) window->x = 0;
			if(window->x >= glconfig.vidWidth - window->w - 10 * cgui.scale && window->x <= glconfig.vidWidth - window->w + 10 * cgui.scale && abs(dx) <= 1) window->x = glconfig.vidWidth - window->w;
			if(window->y >= glconfig.vidHeight - window->h - 10 * cgui.scale && window->y <= glconfig.vidHeight - window->h + 10 * cgui.scale && abs(dy) <= 1) window->y = glconfig.vidHeight - window->h;
			break;
		}
	}

	if(shell.cursorIsMovingDesktop) {
		for(i = SHELL_MAX_WINDOWS - 1; i >= 0; i--) {
			window_s* moveWindow = &shell.window[shell.zOrder[i]];
			if(moveWindow->style & UI_NOSAVE) continue;
			moveWindow->x = moveWindow->x - dx;
			moveWindow->y = moveWindow->y - dy;
		}
	} else {
		shell.cursorX = clamp(shell.cursorX + dx, 0, glconfig.vidWidth);
		shell.cursorY = clamp(shell.cursorY + dy, 0, glconfig.vidHeight);
	}
	UI_ListUpdateScrollDrag();

	shell.focusedWindow = NONE;
	for(i = SHELL_MAX_WINDOWS - 1; i >= 0; i--) {  // Поиск окна под курсором
		window_s* window = &shell.window[shell.zOrder[i]];

		if(!window->created) continue;
		if(trap_Cvar_VariableIntegerValue("ui.control") && !window->linked) continue;

		if(UI_CursorInRect(window->x, window->y - UI_WINDOW_TITLE_HEIGHT, window->w, UI_WINDOW_TITLE_HEIGHT)) {
			shell.focusedWindow = window->id;
			if(trap_Cvar_VariableIntegerValue("ui.control") && window->linked) shell.activeWindow = window->id;
			break;
		}
		if(!window->minimized && UI_CursorInRect(window->x, window->y, window->w, window->h)) {
			shell.focusedWindow = window->id;
			if(trap_Cvar_VariableIntegerValue("ui.control") && window->linked) shell.activeWindow = window->id;
			break;
		}
	}

	if(shell.focusedWindow != NONE) {
		window_s* window = &shell.window[shell.focusedWindow];
		window->focusedElement = NONE;
		for(i = window->elementHighWaterMark - 1; i >= 0; i--) {  // Поиск только среди занятых слотов
			if(window->element[i].created && UI_CursorOnItem(&window->element[i])) {
				window->focusedElement = i;
				break;
			}
		}
	}

	if(trap_Cvar_VariableIntegerValue("ui.control") && shell.cursorIsMovingDesktop && shell.focusedWindow != NONE) UI_Move3DWindow(shell.window[shell.focusedWindow].id, 0.00);

	return 0;
}

static void UI_DrawTip(const char* text) {  // Отрисовка подсказки
	drawRoundedRect((shell.cursorX - 5) + (9 * cgui.scale), shell.cursorY - (10 * cgui.scale), (stringWidth(text, 0.50, 0, 32) + 4) * cgui.scale, ((FONT_SIZE * 0.50) + 2) * cgui.scale, 0, cgui.colors[JSC_CONTEXTMENU], 0);
	drawString(shell.cursorX + (9 * cgui.scale), shell.cursorY - (9 * cgui.scale), text, 0, cgui.colors[JSC_WHITE], 0.50 * cgui.scale, 256);
}

#define UISTYLE_Y e->y + (e->h - (FONT_SIZE * e->scale)) * 0.5
#define UISTYLE_HOVER (UI_ItemFocused(e) && e->hoverStyle != 0 ? e->hoverStyle : 0)
#define UISTYLE_TEXT_COLOR (UI_ItemFocused(e) && e->hoverTextColor != -1 ? e->hoverTextColor : e->colorText)
#define UISTYLE_BACKGROUND e->x, e->y, e->w, e->h, e->corner, cgui.colors[(UI_ItemFocused(e) && e->hoverColor != -1) ? e->hoverColor : e->colorBackground], (e->style & ~FONTSTYLE_WRAP) | hoverStyle
#define UISTYLE_CENTER_TEXT(text) e->x + (e->w * 0.5), text_y, text, FONTSTYLE_CENTER | (e->style & ~FONTSTYLE_WRAP) | hoverStyle, cgui.colors[UISTYLE_TEXT_COLOR], e->scale, 256
#define UISTYLE_RIGHT_TEXT(text) (e->x + e->w) - e->margin, text_y, text, FONTSTYLE_RIGHT | (e->style & ~FONTSTYLE_WRAP) | hoverStyle, cgui.colors[UISTYLE_TEXT_COLOR], e->scale, 256
#define UISTYLE_LEFT_TEXT(text) e->x + e->margin, text_y, text, (e->style & ~FONTSTYLE_WRAP) | hoverStyle, cgui.colors[UISTYLE_TEXT_COLOR], e->scale, 256

static void UI_Picture_Draw(element_s* e) {
	/* UI.WRAP is accepted by picture elements for API consistency; pictures have no text caption. */
	int pictureStyle = e->style & ~FONTSTYLE_WRAP;
	if(UI_ItemFocused(e) && e->hoverColor != -1) drawRoundedRect(e->x, e->y, e->w, e->h, e->corner, cgui.colors[e->hoverColor], pictureStyle);

	trap_R_SetColor(cgui.colors[e->colorBackground]);
	drawShader(e->x, e->y, e->w, e->h, e->text);
	trap_R_SetColor(NULL);
}

static void UI_WrapAppend(char* destination, int destinationSize, const char* text) {
	int used = (int)strlen(destination);
	if(used < destinationSize - 1) Q_strcat(destination, destinationSize, text);
}

static int UI_WrapButtonText(const char* source, char* destination, int destinationSize, float maxWidth, float fontScale, int textStyle, int* maxChars) {
	char line[MAX_JS_STRINGSIZE];
	char word[MAX_JS_STRINGSIZE];
	char candidate[MAX_JS_STRINGSIZE];
	const char* cursor = source;
	float glyphWidth = FONT_SIZE * fontScale * FONT_WIDTH;
	int lineCount = 1;
	int maxWordChars;
	bool pendingSpace = false;

	if(glyphWidth < 0.001f) glyphWidth = 0.001f;
	*maxChars = (int)floor(maxWidth / glyphWidth) + 1;
	if(*maxChars < 1) *maxChars = 1;
	if(*maxChars > MAX_JS_STRINGSIZE) *maxChars = MAX_JS_STRINGSIZE;

	destination[0] = '\0';
	line[0] = '\0';
	while(*cursor && (int)strlen(destination) < destinationSize - 1) {
		int wordLength = 0;
		float candidateWidth;
		float candidateChars;
		float wordWidth;

		if(*cursor == '\r') {
			cursor++;
			continue;
		}
		if(*cursor == '\n') {
			UI_WrapAppend(destination, destinationSize, "\n");
			line[0] = '\0';
			pendingSpace = false;
			lineCount++;
			cursor++;
			continue;
		}
		if(*cursor == ' ' || *cursor == '\t') {
			while(*cursor == ' ' || *cursor == '\t') cursor++;
			if(line[0]) pendingSpace = true;
			if(!*cursor) break;
			if(*cursor == '\n') continue;
		}

		while(cursor[wordLength] && cursor[wordLength] != ' ' && cursor[wordLength] != '\t' && cursor[wordLength] != '\r' && cursor[wordLength] != '\n' && wordLength < MAX_JS_STRINGSIZE - 1) {
			word[wordLength] = cursor[wordLength];
			wordLength++;
		}
		word[wordLength] = '\0';
		cursor += wordLength;
		if(wordLength <= 0) continue;

		Q_strncpyz(candidate, line, sizeof(candidate));
		if(line[0] && pendingSpace) Q_strcat(candidate, sizeof(candidate), " ");
		Q_strcat(candidate, sizeof(candidate), word);
		candidateWidth = stringWidth(candidate, fontScale, textStyle, MAX_JS_STRINGSIZE);
		candidateChars = candidateWidth / glyphWidth;
		if(line[0] && (candidateWidth > maxWidth || candidateChars > *maxChars)) {
			UI_WrapAppend(destination, destinationSize, "\n");
			UI_WrapAppend(destination, destinationSize, word);
			Q_strncpyz(line, word, sizeof(line));
			lineCount++;
		} else {
			if(line[0] && pendingSpace) UI_WrapAppend(destination, destinationSize, " ");
			UI_WrapAppend(destination, destinationSize, word);
			Q_strncpyz(line, candidate, sizeof(line));
		}

		/* Keep a single long word intact instead of truncating it at the line limit. */
		wordWidth = stringWidth(word, fontScale, textStyle, MAX_JS_STRINGSIZE);
		maxWordChars = (int)ceil(wordWidth / glyphWidth) + 1;
		if(maxWordChars > *maxChars) *maxChars = maxWordChars;
		if(*maxChars > MAX_JS_STRINGSIZE) *maxChars = MAX_JS_STRINGSIZE;
		pendingSpace = false;
	}

	return lineCount;
}

static void UI_Button_Draw(element_s* e) {
	float text_y = UISTYLE_Y;
	int hoverStyle = UISTYLE_HOVER;
	int textStyle = e->style | hoverStyle;
	int backgroundStyle = (e->style & ~FONTSTYLE_WRAP) | hoverStyle;

	drawRoundedRect(e->x, e->y, e->w, e->h, e->corner, cgui.colors[(UI_ItemFocused(e) && e->hoverColor != -1) ? e->hoverColor : e->colorBackground], backgroundStyle);

	if(e->style & FONTSTYLE_WRAP) {
		char wrappedText[MAX_JS_STRINGSIZE * 2];
		float textWidth = fmax(1.0, (double)(e->w - (e->margin * 2.0f)));
		int maxChars = 256;
		UI_WrapButtonText(e->text, wrappedText, sizeof(wrappedText), textWidth, e->scale, textStyle & ~FONTSTYLE_WRAP, &maxChars);

		/* Wrapped text is top-aligned; vertical centering makes multi-line descriptions look awkward. */
		text_y = e->y;

		if(e->style & FONTSTYLE_CENTER)
			drawString(e->x + (e->w * 0.5f), text_y, wrappedText, FONTSTYLE_CENTER | textStyle, cgui.colors[UISTYLE_TEXT_COLOR], e->scale, maxChars);
		else if(e->style & FONTSTYLE_RIGHT)
			drawString((e->x + e->w) - e->margin, text_y, wrappedText, FONTSTYLE_RIGHT | textStyle, cgui.colors[UISTYLE_TEXT_COLOR], e->scale, maxChars);
		else
			drawString(e->x + e->margin, text_y, wrappedText, textStyle, cgui.colors[UISTYLE_TEXT_COLOR], e->scale, maxChars);
		return;
	}

	if(e->style & FONTSTYLE_CENTER)
		drawString(UISTYLE_CENTER_TEXT(e->text));
	else if(e->style & FONTSTYLE_RIGHT)
		drawString(UISTYLE_RIGHT_TEXT(e->text));
	else
		drawString(UISTYLE_LEFT_TEXT(e->text));
}

static void UI_Checkbox_Draw(element_s* e) {
	float text_y = UISTYLE_Y;
	int hoverStyle = UISTYLE_HOVER;

	drawRoundedRect(UISTYLE_BACKGROUND);
	if(e->value) {
		drawRoundedRect(((e->x + e->w) - e->h * 1.38) - e->margin, (e->y + (e->h * 0.5)) - e->h * 0.37, e->h * 1.38, e->h * 0.74, 999999, cgui.colors[JSC_ENABLED], 0);
		drawRoundedRect(((e->x + e->w) - e->h * 0.66) - e->margin, (e->y + (e->h * 0.5)) - e->h * 0.27, e->h * 0.54, e->h * 0.54, 999999, cgui.colors[JSC_WHITE], 0);
	} else {
		drawRoundedRect(((e->x + e->w) - e->h * 1.38) - e->margin, (e->y + (e->h * 0.5)) - e->h * 0.37, e->h * 1.38, e->h * 0.74, 999999, cgui.colors[JSC_DISABLED], 0);
		drawRoundedRect(((e->x + e->w) - e->h * 1.26) - e->margin, (e->y + (e->h * 0.5)) - e->h * 0.27, e->h * 0.54, e->h * 0.54, 999999, cgui.colors[JSC_WHITE], 0);
	}
	drawString(UISTYLE_LEFT_TEXT(e->text));
}

static float UI_SliderProgress(float value, float min, float max) {  // Расчет положения slider
	float c = clamp(value, min, max);
	float result = (c - min) / (max - min);

	return result;
}

static void UI_Slider_Draw(element_s* e) {
	float text_y = UISTYLE_Y;
	int hoverStyle = UISTYLE_HOVER;

	drawRoundedRect(UISTYLE_BACKGROUND);
	drawRoundedRect(e->x + (e->w * 0.5), (e->y + (e->h * 0.5)) - e->h * 0.15, (e->w * 0.5) - (e->margin * 1.50), e->h * 0.30, 999999, cgui.colors[JSC_DISABLED], 0);
	drawRoundedRect(e->x + (e->w * 0.5), (e->y + (e->h * 0.5)) - e->h * 0.15, ((e->w * 0.5) - (e->margin * 1.50)) * UI_SliderProgress(e->value, e->min, e->max), e->h * 0.30, 999999, cgui.colors[JSC_ENABLED], 0);
	drawRoundedRect(((e->x + (e->w * 0.5)) - (e->h * 0.32)) + (((e->w * 0.5) - (e->margin * 1.50)) * UI_SliderProgress(e->value, e->min, e->max)), (e->y + (e->h * 0.5)) - e->h * 0.32, e->h * 0.64, e->h * 0.64, 999999, cgui.colors[JSC_WHITE], 0);
	drawString(UISTYLE_LEFT_TEXT(e->text));
	if(UI_ItemFocused(e)) UI_DrawTip(va("%f", e->value));
}

static void UI_Action_Draw(element_s* e) {
	window_s* window = (window_s*)e->parentWindow;
	window_s* activeWindow = shell.activeWindow >= 0 && shell.activeWindow < SHELL_MAX_WINDOWS ? &shell.window[shell.activeWindow] : NULL;
	float text_y = UISTYLE_Y;
	int hoverStyle = UISTYLE_HOVER;
	char* bind = (activeWindow && activeWindow->id == window->id && activeWindow->keyCapture == e->id) ? ">_" : e->bind;

	drawRoundedRect(UISTYLE_BACKGROUND);
	drawString(UISTYLE_LEFT_TEXT(e->text));
	drawString(UISTYLE_RIGHT_TEXT(bind));
}

static void UI_Spin_Draw(element_s* e) {
	float text_y = UISTYLE_Y;
	int hoverStyle = UISTYLE_HOVER;

	drawRoundedRect(UISTYLE_BACKGROUND);
	drawString(UISTYLE_LEFT_TEXT(e->text));
	drawString(UISTYLE_RIGHT_TEXT(e->options[(int)e->value]));
}

static void UI_Field_Draw(element_s* e) {
	window_s* window = (window_s*)e->parentWindow;
	window_s* activeWindow = shell.activeWindow >= 0 && shell.activeWindow < SHELL_MAX_WINDOWS ? &shell.window[shell.activeWindow] : NULL;
	float text_y = UISTYLE_Y;
	int hoverStyle = UISTYLE_HOVER;
	bool keyCaptureActive = activeWindow && activeWindow->keyCapture == e->id && window->id == activeWindow->id;

	if(keyCaptureActive) hoverStyle = 0;

	drawRoundedRect(UISTYLE_BACKGROUND);
	if(keyCaptureActive) {
		drawStringField(UISTYLE_LEFT_TEXT(e->field), e->fieldPosition);
	} else {
		drawString(UISTYLE_LEFT_TEXT(e->text));
		drawStringField(UISTYLE_RIGHT_TEXT(e->field), NONE);
	}
}

static void UI_List_Draw(element_s* e) {
	window_s* window = (window_s*)e->parentWindow;
	uiList_s* list;
	uiListScrollBar_s scrollBar;
	int rawIndex, visibleIndex = 0, pageIndex;
	int thumbColor;

	if(e->listID < 0 || e->listID >= WINDOW_MAX_LISTS) return;
	list = &window->lists[e->listID];
	UI_ListClampScroll(e, list);
	UI_ListClearHiddenSelection(e, list);

	rawIndex = list->hiddenCount ? 0 : e->scroll;
	visibleIndex = list->hiddenCount ? 0 : e->scroll;
	for(; rawIndex < list->count; rawIndex++) {
		listEntry_s* entry = &list->entry[rawIndex];
		int previewType = entry->previewType == LIST_PREVIEW_AUTO ? e->previewType : entry->previewType;
		int row, col;
		int itemTextColor;
		bool itemHovered;
		float itemX, itemY, iconX, iconY, iconW, iconH;
		if(entry->isHidden) continue;
		if(visibleIndex++ < e->scroll) continue;
		pageIndex = visibleIndex - e->scroll - 1;
		if(pageIndex >= e->col * e->row) break;
		row = pageIndex / e->col;
		col = pageIndex % e->col;
		itemX = e->x + (e->itemW * col);
		itemY = e->y + (e->itemH * row);
		iconX = itemX + e->margin4[0];
		iconY = itemY + e->margin4[1];
		iconW = e->itemW - (e->margin4[2] + e->margin4[0]);
		iconH = e->itemH - (e->margin4[3] + e->margin4[1]);
		itemHovered = UI_CursorInRect(itemX, itemY, e->itemW, e->itemH) && shell.focusedWindow == window->id;
		itemTextColor = (entry->colorText >= 0 && entry->colorText < CGUI_COLORCOUNT) ? entry->colorText : e->colorText;
		if(entry->selected) {
			int selectedColor = e->selectColor;
			if(e->selectTextColor != -1) itemTextColor = e->selectTextColor;
			if(selectedColor != -1) {
				if(e->selectedStyle & UI_SELECTED_ACCENT_TAB) {
					float markerW = (float)fmax(2.0, (double)(3.0f * shell.scale));
					float markerH = (float)fmin(e->itemH - 4.0f * shell.scale, 14.0f * shell.scale);
					drawRoundedRect(itemX, itemY, e->itemW, e->itemH, e->corner, cgui.colors[selectedColor], 0);
					if(e->selectedAccentColor >= 0 && e->selectedAccentColor < CGUI_COLORCOUNT && markerH > 0.0f) {
						drawRoundedRect(itemX + (2.0f * shell.scale), itemY + ((e->itemH - markerH) * 0.5f), markerW, markerH, markerW * 0.5f, cgui.colors[e->selectedAccentColor], 0);
					}
				} else if(e->selectedStyle & UI_SELECTED_ACCENT_OUTLINE) {
					float outline = (float)fmax(1.0, (double)shell.scale);
					float innerW = (float)fmax(0.0, (double)e->itemW - (outline * 2.0));
					float innerH = (float)fmax(0.0, (double)e->itemH - (outline * 2.0));
					drawRoundedRect(itemX, itemY, e->itemW, e->itemH, e->corner, cgui.colors[selectedColor], 0);
					if(innerW > 0.0f && innerH > 0.0f) {
						drawRoundedRect(itemX + outline, itemY + outline, innerW, innerH, (float)fmax(0.0, (double)e->corner - outline), cgui.colors[e->colorBackground], 0);
					}
				} else {
					drawRoundedRect(itemX, itemY, e->itemW, e->itemH, e->corner, cgui.colors[selectedColor], e->selectedStyle);
				}
			}
		} else if(itemHovered && e->hoverColor != -1) {
			drawRoundedRect(itemX, itemY, e->itemW, e->itemH, e->corner, cgui.colors[e->hoverColor], e->hoverStyle);
		}
		if(itemHovered && e->hoverTextColor != -1) itemTextColor = e->hoverTextColor;

		// Register previews only for entries that are currently visible in a list.
		if((e->listStyle == LSTYLE_GRID || e->listStyle == LSTYLE_LIST_ICON) && !entry->previewPrepared) UI_ListPreparePreview(window->id, e->listID, entry);

		if(e->listStyle == LSTYLE_GRID) {
			if(entry->previewHandle && entry->previewIsModel) {
				char modelPath[MAX_JS_STRINGSIZE];
				COM_StripExtension(entry->path, modelPath, sizeof(modelPath));
				drawModelHandle(iconX, iconY, iconW, iconH, entry->previewHandle, modelPath, 100.0f);
			} else if(entry->previewHandle) {
				drawhShader(iconX, iconY, iconW, iconH, entry->previewHandle);
			} else if(entry->type == LIST_ENTRY_DIRECTORY && previewType != LIST_PREVIEW_NONE && previewType != LIST_PREVIEW_MODEL) {
				drawShader(iconX, iconY, iconW, iconH, "menu/loading");
			} else if(entry->iconPath[0]) {
				drawShader(iconX, iconY, iconW, iconH, entry->iconPath);
			}
			drawString(itemX + (e->itemW * 0.50f), itemY + (e->itemH * e->textY), entry->name, FONTSTYLE_CENTER | (e->style & ~FONTSTYLE_WRAP), cgui.colors[itemTextColor], e->scale, (e->itemW / ((FONT_SIZE * FONT_WIDTH) * e->scale)) - 1);
		} else if(e->listStyle == LSTYLE_LIST) {
			float textX = itemX + e->margin;
			drawString(textX, itemY + (e->itemH - (FONT_SIZE * e->scale)) * 0.5f, entry->name, FONTSTYLE_LEFT | (e->style & ~FONTSTYLE_WRAP), cgui.colors[itemTextColor], e->scale, ((itemX + e->itemW - textX) / ((FONT_SIZE * FONT_WIDTH) * e->scale)) - 1);
		} else if(e->listStyle == LSTYLE_LIST_ICON) {
			float textX = itemX + e->margin;
			float iconSize = (float)fmin(e->itemH * 0.70f, 20.0f * e->scale);
			float iconX = itemX + e->margin4[0];
			float iconY = itemY + (e->itemH - iconSize) * 0.5f;

			// Reserve a consistent icon column even when an entry has no icon.
			if(entry->previewHandle && !entry->previewIsModel) {
				drawhShader(iconX, iconY, iconSize, iconSize, entry->previewHandle);
			} else if(entry->iconPath[0]) {
				drawShader(iconX, iconY, iconSize, iconSize, entry->iconPath);
			}
			textX += iconSize + e->margin;
			drawString(textX, itemY + (e->itemH - (FONT_SIZE * e->scale)) * 0.5f, entry->name, FONTSTYLE_LEFT | (e->style & ~FONTSTYLE_WRAP), cgui.colors[itemTextColor], e->scale, ((itemX + e->itemW - textX) / ((FONT_SIZE * FONT_WIDTH) * e->scale)) - 1);
		}
	}

	// Slim overlay scrollbar (GNOME/GMod-inspired). It only appears when
	// the list contains more rows than fit in the viewport.
	if(UI_ListGetScrollBarMetrics(e, list, &scrollBar)) {
		bool hovered = UI_CursorInRect(scrollBar.x - (2.0f * shell.scale), scrollBar.y, scrollBar.w + (4.0f * shell.scale), scrollBar.h) && shell.focusedWindow == window->id;
		float trackRadius = scrollBar.w * 0.5f;
		float thumbInset = (float)fmax(1.0, (double)shell.scale);
		float thumbW = (float)fmax(1.0, (double)(scrollBar.w - (thumbInset * 2.0f)));
		float thumbX = scrollBar.x + ((scrollBar.w - thumbW) * 0.5f);
		float thumbRadius = thumbW * 0.5f;
		thumbColor = (hovered || (shell.listScrollDragging && shell.listScrollWindow == window->id && shell.listScrollElement == e->id)) ? JSC_ENABLED : JSC_SCROLLBAR;
		drawRoundedRect(scrollBar.x, scrollBar.y, scrollBar.w, scrollBar.h, trackRadius, cgui.colors[JSC_SCROLLBARBG], 0);
		drawRoundedRect(thumbX, scrollBar.thumbY, thumbW, scrollBar.thumbH, thumbRadius, cgui.colors[thumbColor], 0);
	}
}

static void UI_WindowButton_Draw(element_s* e) {
	window_s* window = (window_s*)e->parentWindow;

	if((!(trap_Key_GetCatcher() & KEYCATCH_UI) && !window->linked) || (!(trap_Key_GetCatcher() & KEYCATCH_UI) && window->linked && window->worldDisable)) return;

	drawRoundedRect(e->x, e->y, e->w, e->h, e->corner, cgui.colors[(UI_ItemFocused(e) && e->hoverColor != -1) ? e->hoverColor : e->colorBackground], e->style & ~FONTSTYLE_WRAP);
	drawString(e->x + (e->w * 0.456f), (e->y + (e->h * 0.525)) - ((FONT_SIZE * 0.50) * e->scale), e->text, UI_CENTER | FONTSTYLE_BOLD, cgui.colors[UISTYLE_TEXT_COLOR], e->scale, 256);
}

static void UI_ElementRender(int windowID, int elementID) {  // Отрисовка элемента
	element_s* element = &shell.window[windowID].element[elementID];
	if(!element->type) return;
	UI_AdjustToWindow(element);
	if(!UI_ElementIsVisible(element)) return;
	if(shell.window[windowID].minimized && element->type != ETYPE_WINDOWBUTTON) return;

	if(element->style & NO_DRAW) return;
	switch(element->type) {
		case ETYPE_PICTURE: UI_Picture_Draw(element); break;
		case ETYPE_BUTTON: UI_Button_Draw(element); break;
		case ETYPE_CHECKBOX: UI_Checkbox_Draw(element); break;
		case ETYPE_SLIDER: UI_Slider_Draw(element); break;
		case ETYPE_ACTION: UI_Action_Draw(element); break;
		case ETYPE_SPIN: UI_Spin_Draw(element); break;
		case ETYPE_FIELD: UI_Field_Draw(element); break;
		case ETYPE_LIST: UI_List_Draw(element); break;

		case ETYPE_WINDOWBUTTON: UI_WindowButton_Draw(element); break;
	}
	if(shell.debug) drawOutline(element->x, element->y, element->w, element->h, 2, cgui.colors[JSC_DEBUG1]);
}

static void UI_Draw3DWindow(float x, float y, float z, int windowID, float max) {  // 3D окна в координатах мира
	window_s* window = &shell.window[windowID];
	vec3_t dir;
	float localX, localY, localZ;
	float tanFovX, tanFovY;
	float finalx, finaly;
	float dist;
	vec3_t worldPos;
	vec3_t viewOrg;
	vec3_t viewAxis[3];
	int i;
	float fov_x, fov_y;
	float size;
	float rX, rY, rScale;
	trace_t trace;
	bool blocked = false;

	// окно привязали через булево поле без телепорта — ставим перед камерой,
	// иначе localZ == 0 и окно навсегда остаётся невидимым (worldMoveDist = 0)
	if(window->linked && window->worldMoveDist <= 0.01f) {
		UI_Move3DWindow(windowID, 128.00f);
		x = window->worldX;
		y = window->worldY;
		z = window->worldZ;
	}

	viewOrg[0] = trap_Cvar_VariableValue("cgame.vieworg[0]");
	viewOrg[1] = trap_Cvar_VariableValue("cgame.vieworg[1]");
	viewOrg[2] = trap_Cvar_VariableValue("cgame.vieworg[2]");

	viewAxis[0][0] = trap_Cvar_VariableValue("cgame.viewaxis[0][0]");
	viewAxis[0][1] = trap_Cvar_VariableValue("cgame.viewaxis[0][1]");
	viewAxis[0][2] = trap_Cvar_VariableValue("cgame.viewaxis[0][2]");
	viewAxis[1][0] = trap_Cvar_VariableValue("cgame.viewaxis[1][0]");
	viewAxis[1][1] = trap_Cvar_VariableValue("cgame.viewaxis[1][1]");
	viewAxis[1][2] = trap_Cvar_VariableValue("cgame.viewaxis[1][2]");
	viewAxis[2][0] = trap_Cvar_VariableValue("cgame.viewaxis[2][0]");
	viewAxis[2][1] = trap_Cvar_VariableValue("cgame.viewaxis[2][1]");
	viewAxis[2][2] = trap_Cvar_VariableValue("cgame.viewaxis[2][2]");

	fov_x = trap_Cvar_VariableValue("cgame.fov_x");
	fov_y = trap_Cvar_VariableValue("cgame.fov_y");

	worldPos[0] = x;
	worldPos[1] = y;
	worldPos[2] = z;

	VectorSubtract(worldPos, viewOrg, dir);

	// trap_CM_BoxTrace(&trace, viewOrg, worldPos, vec3_origin, vec3_origin, 0, CONTENTS_SOLID);
	// if(trace.fraction < 1.0f) blocked = true;

	localX = -DotProduct(dir, viewAxis[1]);
	localY = DotProduct(dir, viewAxis[2]);
	localZ = DotProduct(dir, viewAxis[0]);

	if(localZ <= 0) return;

	tanFovX = tan(DEG2RAD(fov_x * 0.5f));
	tanFovY = tan(DEG2RAD(fov_y * 0.5f));

	finalx = (localX / (localZ * tanFovX)) * glconfig.vidWidth * 0.50f + glconfig.vidWidth * 0.50f;
	finaly = (-localY / (localZ * tanFovY)) * glconfig.vidHeight * 0.50f + glconfig.vidHeight * 0.50f;

	dist = VectorLength(dir);

	if(!shell.cursorIsMovingDesktop) window->worldMoveDist = dist;

	size = window->scaleFactor * max / dist;
	if(size < 0.0f) size = 0.0f;

	rX = window->x;
	rY = window->y;
	rScale = window->scaleFactor;

	window->x = finalx;
	window->y = finaly;
	window->scaleFactor = size * window->worldScale;
	window->worldCursorScale = size * window->worldScale;
	UI_ScaleToWindow(window);
	window->x -= window->w * 0.5f;
	window->y -= window->h * 0.5f;
	if(window->h < glconfig.vidHeight * 0.15)
		window->worldDisable = true;
	else
		window->worldDisable = false;

	if(blocked)
		alphaRoundedRect = 0.25;
	else
		alphaRoundedRect = 0.90;

	if(window->y == UI_WINDOW_TITLE_HEIGHT) window->y -= UI_WINDOW_TITLE_HEIGHT;
	drawRoundedRect(window->x, window->y, window->w, window->h, shell.windowCorner * shell.scale, cgui.colors[window->colorBackground], NO_TOP_LEFT | NO_TOP_RIGHT | NO_BOTTOM_LEFT | NO_BOTTOM_RIGHT);
	if(window->h > glconfig.vidHeight * 0.025 && !blocked)
		for(i = 0; i < window->elementHighWaterMark; i++) UI_ElementRender(windowID, i);
	if(window->y == 0) window->y += UI_WINDOW_TITLE_HEIGHT;

	alphaRoundedRect = 1.00;

	if(window->h > glconfig.vidHeight * 0.025) {
		shell.cursorX = glconfig.vidWidth * 0.50;
		shell.cursorY = glconfig.vidHeight * 0.50;
	}

	if(window->h > glconfig.vidHeight * 0.025 && UI_CursorInRect(window->x, window->y - UI_WINDOW_TITLE_HEIGHT, window->w, window->h + UI_WINDOW_TITLE_HEIGHT)) {
		if(window->keyboardCapture)
			trap_Cvar_Set("ui.control", "2");
		else
			trap_Cvar_Set("ui.control", "1");

		shell.focusedWindow = window->id;
		shell.activeWindow = window->id;

		shell.window[shell.focusedWindow].focusedElement = NONE;
		for(i = window->elementHighWaterMark - 1; i >= 0; i--) {  // Поиск только среди занятых слотов
			if(window->element[i].created && UI_CursorOnItem(&window->element[i])) {
				window->focusedElement = i;
				break;
			}
		}

		if(trap_Cvar_VariableIntegerValue("ui.control") && shell.cursorIsMovingDesktop) UI_Move3DWindow(shell.window[shell.focusedWindow].id, 0.00);
	}

	window->x = rX;
	window->y = rY;
	window->scaleFactor = rScale;
	UI_ScaleToWindow(window);
}

static void UI_ShellDraw(void) {  // Отрисовка всех окон и подсказки
	window_s* activeWindow = shell.activeWindow >= 0 && shell.activeWindow < SHELL_MAX_WINDOWS ? &shell.window[shell.activeWindow] : NULL;
	int i, j;
	float tc = shell.windowCorner * shell.scale;
	float th = UI_WINDOW_TITLE_HEIGHT;

	for(i = 0; i < SHELL_MAX_WINDOWS; i++) {
		window_s* window = &shell.window[shell.zOrder[i]];

		if(!window->created) continue;
		UI_ScaleToWindow(window);
		if(!window->minimized) {
			float titleHeight = 0;
			if(!(window->style & UI_NOTITLE)) titleHeight = th;
			if(shell.windowOutline && shell.windowColoredOutline && window->colorBackground != JSC_EMPTY)
				drawRoundedRect(window->x - 1, (window->y - titleHeight) - 1, window->w + 2, (window->h + titleHeight) + 2, tc, cgui.colors[JSC_ENABLED], NO_BOTTOM_LEFT | NO_BOTTOM_RIGHT);
			else if(shell.windowOutline && window->colorBackground != JSC_EMPTY)
				drawRoundedRect(window->x - 1, (window->y - titleHeight) - 1, window->w + 2, (window->h + titleHeight) + 2, tc, cgui.colors[JSC_WINDOWBUTTON], NO_BOTTOM_LEFT | NO_BOTTOM_RIGHT);
			drawRoundedRect(window->x, window->y, window->w, window->h, tc, cgui.colors[window->colorBackground], NO_TOP_LEFT | NO_TOP_RIGHT | NO_BOTTOM_LEFT | NO_BOTTOM_RIGHT);
			if(shell.debug) drawOutline(window->x, window->y, window->w, window->h, 2, cgui.colors[JSC_DEBUG2]);
		}
		if(!(window->style & UI_NOTITLE)) {
			int adaptiveStyle = 0;
			if(window->x == 0 && window->y == th) adaptiveStyle += NO_TOP_LEFT;
			if(window->x + window->w == glconfig.vidWidth && window->y == th) adaptiveStyle += NO_TOP_RIGHT;
			drawRoundedRect(window->x, window->y - th, window->w, th, tc, cgui.colors[window->colorTitle], NO_BOTTOM_LEFT | NO_BOTTOM_RIGHT | adaptiveStyle);
			drawString(window->x + (window->w * 0.5), (window->y - th) + (th - FONT_SIZE * (0.75 * shell.scale)) * 0.5, window->name, FONTSTYLE_CENTER | FONTSTYLE_BOLD, cgui.colors[window->colorText], 0.75 * shell.scale, 256);
		}
		for(j = 0; j < window->elementHighWaterMark; j++) {
			UI_ElementRender(shell.zOrder[i], j);
		}
		if(!(window->style & UI_NOTITLE)) drawShader(clamp(window->x + (8 * shell.scale), 0, glconfig.vidWidth - (th * 0.70)), clamp(window->y - (th * 0.85), 0, glconfig.vidHeight - (th * 0.70)), th * 0.70, th * 0.70, window->icon);
	}

	if(activeWindow && activeWindow->keyCapture >= 0) UI_DrawTip("Press any key, ESC for cancel");
}

static bool UI_LoadingScreen(void) {  // Экран загрузки/подключения: окна скрыты
	uiClientState_t cstate;

	trap_GetClientState(&cstate);
	return (cstate.connState > CA_DISCONNECTED && cstate.connState < CA_ACTIVE);
}

static void UI_ShellRender(void) {  // Отрисовка UI
	int i;

	JS_ShellDraw();
	// при загрузке карты или подключении к серверу окна не рисуются
	// и не обновляются (JS-десктоп и JS_ShellBackgroundUpdate продолжают работать)
	if(UI_LoadingScreen()) return;
	for(i = 0; i < SHELL_MAX_WINDOWS; i++) {
		if(!shell.window[i].created || !strlen(shell.window[i].nameID)) continue;
		JS_ShellUpdate(i);
	}
	UI_ShellDraw();
}

int UI_Refresh(void) {  // Обновление UI (отрисовка кадра)
	UI_ShellRender();
	drawShader(shell.cursorX - (12 * cgui.scale), shell.cursorY - (12 * cgui.scale), 24 * cgui.scale, 24 * cgui.scale, "menu/cursor");
	shell.rendered = true;

	return 0;
}

int UI_IsFullscreen(void) {  // Статус полноэкранного режима UI (влияет на рендеринг карты)
	return ((trap_Key_GetCatcher() & KEYCATCH_UI) && !shell.onMap);
}

int UI_SetActiveMenu(uiMenuCommand_t cmd) {  // Управление UI из движка
	(cmd ? UI_OpenShell : UI_CloseShell)();
	return 0;
}

static char* UI_Argv(int arg) {  // Буфер аргумента
	static char buffer[MAX_STRING_CHARS];

	trap_Argv(arg, buffer, sizeof(buffer));
	return buffer;
}

bool UI_ConsoleCommand(void) {  // Команда консоли из движка
	char* cmd;
	cmd = UI_Argv(0);

	if(Q_stricmp(cmd, "shell.open") == 0) {
		UI_OpenShell();
		return true;
	}

	if(Q_stricmp(cmd, "shell.restart") == 0) {
		UI_HotReload();
		return true;
	}

	if(Q_stricmp(cmd, "shell.close") == 0) {
		UI_CloseShell();
		return true;
	}

	return false;
}

int UI_DrawConnectScreen(void) {  // Экран подключение к серверу (до фактического подключения)
	int i, j;
	float cursorScale = 1.00f;
	uiClientState_t cstate;

	trap_GetClientState(&cstate);

	if(cstate.connState >= CA_ACTIVE && !(trap_Key_GetCatcher() & KEYCATCH_UI)) {
		float tc = shell.windowCorner * shell.scale;
		float th = 0;

		trap_Cvar_Set("ui.control", "0");

		for(i = 0; i < SHELL_MAX_WINDOWS; i++) {
			if(!shell.window[i].created || !strlen(shell.window[i].nameID) || (!shell.window[i].pinned && !shell.window[i].linked)) continue;
			JS_ShellUpdate(i);
		}

		for(i = 0; i < SHELL_MAX_WINDOWS; i++) {
			window_s* window = &shell.window[shell.zOrder[i]];
			if(!window->created) continue;
			if(window->linked) {
				UI_Draw3DWindow(window->worldX, window->worldY, window->worldZ, window->id, 128);
			} else {
				float savedY = window->y;
				UI_ScaleToWindow(window);
				if(window->pinned) {
					float titleHeight = 0;
					// титул при пине не рисуется: окно, прилепленное к верху
					// экрана (титул занял бы полосу сверху), рисуем телом от
					// самого верха, иначе оно съезжает вниз на высоту титула.
					// Сравнение с допуском: JS пишет y как double, и точного
					// равенства с (40 * shell.scale) во float нет
					if(window->y > UI_WINDOW_TITLE_HEIGHT - 0.5f && window->y < UI_WINDOW_TITLE_HEIGHT + 0.5f) window->y = 0.0f;
					if(shell.windowOutline && shell.windowColoredOutline && window->colorBackground != JSC_EMPTY)
						drawRoundedRect(window->x - 1, (window->y - titleHeight) - 1, window->w + 2, (window->h + titleHeight) + 2, tc, cgui.colors[JSC_ENABLED], NO_BOTTOM_LEFT | NO_BOTTOM_RIGHT | NO_TOP_LEFT | NO_TOP_RIGHT);
					else if(shell.windowOutline && window->colorBackground != JSC_EMPTY)
						drawRoundedRect(window->x - 1, (window->y - titleHeight) - 1, window->w + 2, (window->h + titleHeight) + 2, tc, cgui.colors[JSC_WINDOWBUTTON], NO_BOTTOM_LEFT | NO_BOTTOM_RIGHT | NO_TOP_LEFT | NO_TOP_RIGHT);
					drawRoundedRect(window->x, window->y, window->w, window->h, tc, cgui.colors[window->colorBackground], NO_TOP_LEFT | NO_TOP_RIGHT | NO_BOTTOM_LEFT | NO_BOTTOM_RIGHT);
					if(shell.debug) drawOutline(window->x, window->y, window->w, window->h, 2, cgui.colors[JSC_DEBUG2]);
				}
				for(j = 0; j < window->elementHighWaterMark; j++)
					if(window->pinned) UI_ElementRender(shell.zOrder[i], j);
				window->y = savedY;  // точный откат: прежний хак безвозвратно двигал вниз окна с y == 0
			}
		}

		if(shell.focusedWindow != NONE && shell.window[shell.focusedWindow].linked) cursorScale = shell.window[shell.focusedWindow].worldCursorScale;
		if(trap_Cvar_VariableIntegerValue("ui.control")) drawShader(shell.cursorX - (12 * cgui.scale) * cursorScale, shell.cursorY - (12 * cgui.scale) * cursorScale, (24 * cgui.scale) * cursorScale, (24 * cgui.scale) * cursorScale, "menu/cursor");
	}

	for(i = 0; i < SHELL_MAX_WINDOWS; i++) {
		if(!shell.window[i].created || !strlen(shell.window[i].nameID)) continue;
		JS_ShellBackgroundUpdate(i);
	}

	if(cstate.connState >= CA_ACTIVE || cstate.connState == CA_DISCONNECTED) return 0;

	if(cstate.connState > CA_CONNECTED)
		drawRoundedRect((glconfig.vidWidth * 0.50) - (glconfig.vidWidth * 0.08), 0, glconfig.vidWidth * 0.16, glconfig.vidWidth * 0.015, shell.windowCorner, cgui.colors[JSC_LOADINGISLAND], NO_TOP_LEFT | NO_TOP_RIGHT);
	else
		drawRoundedRect((glconfig.vidWidth * 0.50) - (glconfig.vidWidth * 0.08), 0, glconfig.vidWidth * 0.16, glconfig.vidWidth * 0.03, shell.windowCorner, cgui.colors[JSC_LOADINGISLAND], NO_TOP_LEFT | NO_TOP_RIGHT);

	drawString(glconfig.vidWidth * 0.5, glconfig.vidHeight * 0.005, "Connecting to server...", FONTSTYLE_CENTER, cgui.colors[JSC_WHITE], 0.35 * cgui.scale, 256);

	if(cstate.connState < CA_CONNECTED) drawString(glconfig.vidWidth * 0.5, glconfig.vidHeight * 0.03, cstate.messageString, FONTSTYLE_CENTER, color_white, 0.35 * cgui.scale, 256);

	switch(cstate.connState) {
		case CA_CONNECTING: drawString(glconfig.vidWidth * 0.5, glconfig.vidHeight * 0.03, va("Awaiting challenge...%i", cstate.connectPacketCount), FONTSTYLE_CENTER, color_white, 0.35 * cgui.scale, 256); break;
		case CA_CHALLENGING: drawString(glconfig.vidWidth * 0.5, glconfig.vidHeight * 0.03, va("Awaiting connection...%i", cstate.connectPacketCount), FONTSTYLE_CENTER, color_white, 0.35 * cgui.scale, 256); break;
		case CA_CONNECTED: drawString(glconfig.vidWidth * 0.5, glconfig.vidHeight * 0.03, "Awaiting gamestate...", FONTSTYLE_CENTER, color_white, 0.35 * cgui.scale, 256); break;
		case CA_UNINITIALIZED:
		case CA_DISCONNECTED:
		case CA_AUTHORIZING:
		case CA_LOADING:
		case CA_PRIMED:
		case CA_ACTIVE:
		case CA_CINEMATIC: break;
	}

	return 0;
}

void UI_CloseWindow(int windowID) {  // Закрытие окна
	if(windowID < 0 || windowID >= SHELL_MAX_WINDOWS) return;
	if(shell.activeWindow == windowID) shell.activeWindow = NONE;
	if(shell.focusedWindow == windowID) shell.focusedWindow = NONE;
	memset(&shell.window[windowID], 0, sizeof(shell.window[windowID]));
}

void UI_ClearWindow(int windowID, int min, int max) {  // Очистка окна
	int i;
	window_s* window;
	if(windowID < 0 || windowID >= SHELL_MAX_WINDOWS) return;
	window = &shell.window[windowID];
	if(min < 0) min = 0;
	if(max >= WINDOW_MAX_ELEMENTS) max = WINDOW_MAX_ELEMENTS - 1;
	if(min > max) return;
	for(i = min; i <= max; i++) memset(&window->element[i], 0, sizeof(window->element[i]));
	if(max >= window->elementHighWaterMark - 1) {
		while(window->elementHighWaterMark > 0 && !window->element[window->elementHighWaterMark - 1].created) window->elementHighWaterMark--;
	}
}

int UI_GetElementFree(int windowID) {
	int i;
	window_s* window;
	if(windowID < 0 || windowID >= SHELL_MAX_WINDOWS || !shell.window[windowID].created) return NONE;
	window = &shell.window[windowID];
	for(i = 0; i < window->elementHighWaterMark; i++) {
		if(!window->element[i].created) return i;
	}
	return window->elementHighWaterMark < WINDOW_MAX_ELEMENTS ? window->elementHighWaterMark : NONE;
}

int UI_Window(int windowID, char* nameID, char* name, char* icon, int style, float w, float h, int colorText, int colorTitle, int colorBackground) {
	int id = windowID;
	int i;

	if(windowID == NONE) {
		for(i = 0; i < SHELL_MAX_WINDOWS; i++) {
			if(!shell.window[i].created) {
				id = i;
				break;
			}
		}
	}

	if(id == NONE) {
		trap_Print("#f55NMRE: window limit exceeded \n");
		return id;
	}

	memset(shell.window[id].lists, 0, sizeof(shell.window[id].lists));
	for(i = 0; i < WINDOW_MAX_LISTS; i++) shell.window[id].lists[i].selectedItem = -1;
	memset(shell.window[id].element, 0, sizeof(shell.window[id].element));
	shell.window[id].elementHighWaterMark = 0;
	shell.window[id].created = true;
	shell.window[id].minimized = false;
	shell.window[id].pinned = false;
	shell.window[id].linked = false;
	shell.window[id].keyboardCapture = false;
	shell.window[id].id = id;
	StringCopy(shell.window[id].nameID, nameID, MAX_JS_STRINGSIZE);
	StringCopy(shell.window[id].name, name, MAX_JS_STRINGSIZE);
	StringCopy(shell.window[id].icon, icon, MAX_JS_STRINGSIZE);
	shell.window[id].style = style;
	shell.window[id].x = (glconfig.vidWidth - w) * 0.5;
	shell.window[id].y = (glconfig.vidHeight - h) * 0.5;
	shell.window[id].baseW = w;
	shell.window[id].baseH = h;
	shell.window[id].colorText = colorText;
	shell.window[id].colorTitle = colorTitle;
	shell.window[id].colorBackground = colorBackground;
	shell.window[id].scaleFactor = shell.scale;
	shell.window[id].keyCapture = NONE;
	shell.window[id].worldX = 0;
	shell.window[id].worldY = 0;
	shell.window[id].worldZ = -20;
	shell.window[id].worldScale = 1.00;
	shell.window[id].worldDisable = false;
	UI_WindowToTop(id);
	return id;
}

static int UI_GenericItem(int windowID, int elementID, int type, float x, float y, float w, float h, char* text, int style, int color, float scale) {
	int id = elementID;
	int i;

	if(elementID == NONE) {
		window_s* window = &shell.window[windowID];
		for(i = 0; i < window->elementHighWaterMark; i++) {
			if(!window->element[i].created) {
				id = i;
				break;
			}
		}
		if(id == NONE && window->elementHighWaterMark < WINDOW_MAX_ELEMENTS) id = window->elementHighWaterMark;
	}

	if(id < 0 || id >= WINDOW_MAX_ELEMENTS) {
		trap_Print("#f55NMRE: element limit exceeded \n");
		return id;
	}

	shell.window[windowID].element[id].created = true;
	if(id + 1 > shell.window[windowID].elementHighWaterMark) shell.window[windowID].elementHighWaterMark = id + 1;
	shell.window[windowID].element[id].type = type;
	shell.window[windowID].element[id].id = id;
	shell.window[windowID].element[id].parentWindow = &shell.window[windowID];
	shell.window[windowID].element[id].baseX = x;
	shell.window[windowID].element[id].baseY = y;
	shell.window[windowID].element[id].baseW = w;
	shell.window[windowID].element[id].baseH = h;
	StringCopy(shell.window[windowID].element[id].text, text, MAX_JS_STRINGSIZE);
	shell.window[windowID].element[id].style = style;
	shell.window[windowID].element[id].hoverStyle = 0;
	shell.window[windowID].element[id].baseScale = scale;
	shell.window[windowID].element[id].colorText = JSC_WHITE;
	shell.window[windowID].element[id].colorBackground = color;
	shell.window[windowID].element[id].hoverColor = -1;
	shell.window[windowID].element[id].selectColor = -1;
	shell.window[windowID].element[id].hoverTextColor = -1;
	shell.window[windowID].element[id].selectTextColor = -1;
	shell.window[windowID].element[id].selectedAccentColor = -1;
	shell.window[windowID].element[id].baseScrollBarGutter = 0.0f;
	shell.window[windowID].element[id].baseCorner = trap_Cvar_VariableValue("shell.element.corner");
	shell.window[windowID].element[id].baseMargin = trap_Cvar_VariableValue("shell.element.corner") * 1.50;
	shell.window[windowID].element[id].scroll = 0;
	if(!shell.window[windowID].element[id].valueMod) shell.window[windowID].element[id].valueMod = 1.00;
	return id;
}

int UI_WindowButton(int windowID, int elementID, float x, char* text, int style, int color, float scale) {
	int id = UI_GenericItem(windowID, elementID, ETYPE_WINDOWBUTTON, x, 0, 0, 0, text, style, color, scale);
	shell.window[windowID].element[id].baseY = 0 - (UI_WINDOW_TITLE_HEIGHT * 0.80);
	shell.window[windowID].element[id].baseW = UI_WINDOW_TITLE_HEIGHT * 0.60;
	shell.window[windowID].element[id].baseH = UI_WINDOW_TITLE_HEIGHT * 0.60;
	shell.window[windowID].element[id].baseCorner = 999999;
	return id;
}

int UI_Picture(int windowID, int elementID, float x, float y, float w, float h, char* picture, int style, int color) {
	int id = UI_GenericItem(windowID, elementID, ETYPE_PICTURE, x, y, w, h, picture, style, color, 1.00);
	return id;
}

int UI_Button(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale) {
	int id = UI_GenericItem(windowID, elementID, ETYPE_BUTTON, x, y, w, h, text, style, color, scale);
	return id;
}

int UI_Checkbox(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar) {
	int id = UI_GenericItem(windowID, elementID, ETYPE_CHECKBOX, x, y, w, h, text, style, color, scale);
	StringCopy(shell.window[windowID].element[id].cvar, cvar, MAX_JS_STRINGSIZE);
	shell.window[windowID].element[id].value = trap_Cvar_VariableValue(shell.window[windowID].element[id].cvar);
	return id;
}

int UI_Slider(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar, float min, float max, int mode) {
	int id = UI_GenericItem(windowID, elementID, ETYPE_SLIDER, x, y, w, h, text, style, color, scale);
	StringCopy(shell.window[windowID].element[id].cvar, cvar, MAX_JS_STRINGSIZE);
	shell.window[windowID].element[id].value = trap_Cvar_VariableValue(shell.window[windowID].element[id].cvar);
	shell.window[windowID].element[id].min = min;
	shell.window[windowID].element[id].max = max;
	shell.window[windowID].element[id].mode = mode;
	return id;
}

int UI_Action(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar) {
	int i;
	int id = UI_GenericItem(windowID, elementID, ETYPE_ACTION, x, y, w, h, text, style, color, scale);
	StringCopy(shell.window[windowID].element[id].cvar, cvar, MAX_JS_STRINGSIZE);
	for(i = 0; i < MAX_KEYS; i++) {
		if(!strcmp(cvar, cgui.binds[i])) trap_Key_KeynumToStringBuf(i, shell.window[windowID].element[id].bind, 256);
	}
	return id;
}

int UI_Spin(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar, int mode) {
	int i;
	int id = UI_GenericItem(windowID, elementID, ETYPE_SPIN, x, y, w, h, text, style, color, scale);
	StringCopy(shell.window[windowID].element[id].cvar, cvar, MAX_JS_STRINGSIZE);
	shell.window[windowID].element[id].mode = mode;
	if(mode == EMODE_NUMBER) {
		shell.window[windowID].element[id].value = trap_Cvar_VariableValue(shell.window[windowID].element[id].cvar);
	} else if(mode == EMODE_STRING) {
		for(i = 0; i < shell.window[windowID].element[id].optionsCount; i++) {
			if(!strcmp(trap_Cvar_VariableString(shell.window[windowID].element[id].cvar), shell.window[windowID].element[id].options[i])) shell.window[windowID].element[id].value = i;
		}
	}
	return id;
}

int UI_Field(int windowID, int elementID, float x, float y, float w, float h, char* text, int style, int color, float scale, char* cvar) {
	int id = UI_GenericItem(windowID, elementID, ETYPE_FIELD, x, y, w, h, text, style, color, scale);
	StringCopy(shell.window[windowID].element[id].cvar, cvar, MAX_JS_STRINGSIZE);
	StringCopy(shell.window[windowID].element[id].field, trap_Cvar_VariableString(cvar), MAX_JS_STRINGSIZE);
	shell.window[windowID].element[id].fieldPosition = strlen(trap_Cvar_VariableString(cvar));
	return id;
}

static bool UI_ValidList(int windowID, int listID) {
	if(windowID < 0 || windowID >= SHELL_MAX_WINDOWS || !shell.window[windowID].created) {
		trap_Print("#ff5UI list: invalid windowID\n");
		return false;
	}
	if(listID < 0 || listID >= WINDOW_MAX_LISTS) {
		trap_Print("#ff5UI list: invalid listID\n");
		return false;
	}
	return true;
}

static bool UI_IsImageExtension(const char* extension) { return !Q_stricmp(extension, ".png") || !Q_stricmp(extension, ".jpg") || !Q_stricmp(extension, ".jpeg") || !Q_stricmp(extension, ".tga") || !Q_stricmp(extension, ".dds"); }

static int UI_ListFileType(const char* extension) {
	if(UI_IsImageExtension(extension)) return LIST_FILETYPE_IMAGE;
	if(!Q_stricmp(extension, ".iqm")) return LIST_FILETYPE_MODEL;
	if(!Q_stricmp(extension, ".mp3") || !Q_stricmp(extension, ".wav") || !Q_stricmp(extension, ".ogg")) return LIST_FILETYPE_AUDIO;
	if(!Q_stricmp(extension, ".bsp")) return LIST_FILETYPE_MAP;
	if(!Q_stricmp(extension, ".cfg")) return LIST_FILETYPE_CONFIG;
	if(!Q_stricmp(extension, ".js") || !Q_stricmp(extension, ".ns")) return LIST_FILETYPE_SCRIPT;
	return LIST_FILETYPE_UNKNOWN;
}

static void UI_ListJoinPath(char* output, size_t outputSize, const char* directory, const char* name) {
	size_t length;
	Q_strncpyz(output, directory ? directory : "", outputSize);
	length = strlen(output);
	if(length && output[length - 1] != '/') Q_strcat(output, outputSize, "/");
	Q_strcat(output, outputSize, name ? name : "");
}

static char listScanBuffer[131072];
static char listPreviewBuffer[32768];

static int UI_ListEffectivePreviewType(int windowID, int listID, const listEntry_s* entry) {
	int i;
	element_s* element;

	if(entry->previewType != LIST_PREVIEW_AUTO) return entry->previewType;
	for(i = 0; i < shell.window[windowID].elementHighWaterMark; i++) {
		element = &shell.window[windowID].element[i];
		if(element->created && element->type == ETYPE_LIST && element->listID == listID) {
			if(element->previewType < LIST_PREVIEW_AUTO || element->previewType > LIST_PREVIEW_NONE) return LIST_PREVIEW_AUTO;
			return element->previewType;
		}
	}
	return LIST_PREVIEW_AUTO;
}

static void UI_ListFindDirectoryPreview(listEntry_s* entry) {
	char* file;
	char* bufferEnd = listPreviewBuffer + sizeof(listPreviewBuffer);
	int count, i;
	int fileLength;
	char previewPath[MAX_JS_STRINGSIZE];
	char extension[LIST_MAX_EXTENSION] = "";

	if(entry->type != LIST_ENTRY_DIRECTORY) return;
	memset(listPreviewBuffer, 0, sizeof(listPreviewBuffer));
	count = trap_FS_GetFileList(entry->path, "", listPreviewBuffer, sizeof(listPreviewBuffer));
	listPreviewBuffer[sizeof(listPreviewBuffer) - 1] = '\0';
	file = listPreviewBuffer;
	for(i = 0; i < count && file < bufferEnd; i++) {
		char* terminator = memchr(file, '\0', bufferEnd - file);
		if(!terminator) break;
		fileLength = terminator - file;
		if(fileLength <= 0) break;
		if(file[fileLength - 1] != '/') {
			const char* dot = strrchr(file, '.');
			if(dot && strlen(dot) < sizeof(extension)) {
				Q_strncpyz(extension, dot, sizeof(extension));
				if(UI_IsImageExtension(extension)) {
					UI_ListJoinPath(previewPath, sizeof(previewPath), entry->path, file);
					COM_StripExtension(previewPath, entry->iconPath, sizeof(entry->iconPath));
					entry->previewHandle = trap_R_RegisterShaderNoMip(entry->iconPath);
					entry->previewIsModel = false;
					return;
				}
			}
		}
		file = terminator + 1;
	}
}

static void UI_ListPreparePreview(int windowID, int listID, listEntry_s* entry) {
	char previewPath[MAX_JS_STRINGSIZE];
	int previewType;

	if(entry->previewPrepared) return;
	entry->previewPrepared = true;
	previewType = UI_ListEffectivePreviewType(windowID, listID, entry);

	if(entry->previewHandle || previewType == LIST_PREVIEW_NONE) return;
	entry->previewIsModel = false;

	if(entry->type == LIST_ENTRY_DIRECTORY) {
		if(previewType == LIST_PREVIEW_AUTO || previewType == LIST_PREVIEW_IMAGE) UI_ListFindDirectoryPreview(entry);
		return;
	}

	if(previewType == LIST_PREVIEW_MODEL || (previewType == LIST_PREVIEW_AUTO && entry->fileType == LIST_FILETYPE_MODEL)) {
		COM_StripExtension(entry->path, previewPath, sizeof(previewPath));
		entry->previewHandle = trap_R_RegisterModel(previewPath);
		if(entry->previewHandle) {
			entry->previewIsModel = true;
			return;
		}
		if(previewType == LIST_PREVIEW_MODEL) return;
	}

	if(previewType == LIST_PREVIEW_IMAGE || previewType == LIST_PREVIEW_AUTO) {
		if(entry->iconPath[0]) {
			Q_strncpyz(previewPath, entry->iconPath, sizeof(previewPath));
			entry->previewHandle = trap_R_RegisterShaderNoMip(previewPath);
			if(entry->previewHandle) return;
		}
		if(previewType == LIST_PREVIEW_AUTO && entry->fileType == LIST_FILETYPE_MODEL) return;
		COM_StripExtension(entry->path, previewPath, sizeof(previewPath));
		if(previewPath[0]) entry->previewHandle = trap_R_RegisterShaderNoMip(previewPath);
	}
}

void UI_ListRefreshPreview(int windowID, int elementID) {
	element_s* element;
	uiList_s* list;
	int i;

	if(windowID < 0 || windowID >= SHELL_MAX_WINDOWS || elementID < 0 || elementID >= WINDOW_MAX_ELEMENTS) return;
	element = &shell.window[windowID].element[elementID];
	if(!element->created || element->type != ETYPE_LIST || !UI_ValidList(windowID, element->listID)) return;
	if(element->previewType < LIST_PREVIEW_AUTO || element->previewType > LIST_PREVIEW_NONE) element->previewType = LIST_PREVIEW_AUTO;
	list = &shell.window[windowID].lists[element->listID];
	for(i = 0; i < list->count; i++) {
		listEntry_s* entry = &list->entry[i];
		if(entry->previewType != LIST_PREVIEW_AUTO) continue;
		entry->previewHandle = 0;
		entry->previewIsModel = false;
		entry->previewPrepared = false;
	}
}

static listEntry_s* UI_ListAppendEntry(uiList_s* list) {
	listEntry_s* entry;
	if(list->count < 0 || list->count >= LIST_MAX_ENTRIES) return NULL;
	entry = &list->entry[list->count++];
	memset(entry, 0, sizeof(*entry));
	entry->previewType = LIST_PREVIEW_AUTO;
	entry->colorText = -1;
	list->visibleCount++;
	return entry;
}

int UI_List(int windowID, int elementID, float x, float y, float w, float h, float scale, int col, int row, int listStyle, int listID) {
	int id;
	if(!UI_ValidList(windowID, listID)) return NONE;
	id = UI_GenericItem(windowID, elementID, ETYPE_LIST, x, y, w, h, "", 0, 0, scale);
	if(id == NONE) return id;
	shell.window[windowID].element[id].listStyle = listStyle;
	shell.window[windowID].element[id].previewType = LIST_PREVIEW_AUTO;
	shell.window[windowID].element[id].colorBackground = JSC_CONTEXTMENU;
	shell.window[windowID].element[id].hoverColor = -1;
	shell.window[windowID].element[id].selectColor = -1;
	shell.window[windowID].element[id].hoverTextColor = -1;
	shell.window[windowID].element[id].selectTextColor = -1;
	shell.window[windowID].element[id].selectedAccentColor = -1;
	shell.window[windowID].element[id].selectedStyle = shell.window[windowID].element[id].hoverStyle;
	if(shell.window[windowID].lists[listID].count == 0) shell.window[windowID].lists[listID].selectedItem = -1;
	shell.window[windowID].element[id].col = (int)fmax(1.0, (double)col);
	shell.window[windowID].element[id].row = (int)fmax(1.0, (double)row);
	shell.window[windowID].element[id].textY = 0.85f;
	shell.window[windowID].element[id].listID = listID;
	return id;
}

void UI_ListSetCount(int windowID, int listID, int count) {
	uiList_s* list;
	int oldCount, newCount, i;
	if(!UI_ValidList(windowID, listID)) return;
	list = &shell.window[windowID].lists[listID];
	oldCount = clamp(list->count, 0, LIST_MAX_ENTRIES);
	newCount = clamp(count, 0, LIST_MAX_ENTRIES);
	if(newCount > oldCount) {
		for(i = oldCount; i < newCount; i++) {
			list->entry[i].colorText = -1;
			list->entry[i].previewPrepared = false;
			if(list->entry[i].isHidden)
				list->hiddenCount++;
			else
				list->visibleCount++;
		}
	} else if(newCount < oldCount) {
		memset(&list->entry[newCount], 0, (oldCount - newCount) * sizeof(listEntry_s));
		list->visibleCount = 0;
		list->hiddenCount = 0;
		for(i = 0; i < newCount; i++) {
			if(list->entry[i].isHidden)
				list->hiddenCount++;
			else
				list->visibleCount++;
		}
		if(list->selectedItem >= newCount) {
			list->selectedItem = -1;
			for(i = 0; i < newCount; i++) list->entry[i].selected = false;
		}
		for(i = 0; i < shell.window[windowID].elementHighWaterMark; i++) {
			element_s* element = &shell.window[windowID].element[i];
			if(!element->created || element->type != ETYPE_LIST || element->listID != listID) continue;
			if(newCount == 0 || element->scroll >= newCount) element->scroll = 0;
			if(newCount == 0 || element->value >= newCount) {
				element->value = 0;
				element->field[0] = '\0';
			}
		}
	}
	list->count = newCount;
}

void UI_ListClear(int windowID, int listID) {
	int i;
	uiList_s* list;
	if(!UI_ValidList(windowID, listID)) return;
	list = &shell.window[windowID].lists[listID];
	memset(list->entry, 0, sizeof(list->entry));
	list->count = 0;
	list->visibleCount = 0;
	list->hiddenCount = 0;
	list->selectedItem = -1;
	for(i = 0; i < shell.window[windowID].elementHighWaterMark; i++) {
		element_s* element = &shell.window[windowID].element[i];
		if(element->created && element->type == ETYPE_LIST && element->listID == listID) {
			element->scroll = 0;
			element->value = 0;
			element->field[0] = '\0';
		}
	}
}

int UI_ListAddFiles(int windowID, int listID, const char* folder, const char* extension, const char* iconDir, int previewType) {
	uiList_s* list;
	char* file;
	char* bufferEnd = listScanBuffer + sizeof(listScanBuffer);
	int fileCount, added = 0, i;

	if(!UI_ValidList(windowID, listID) || !folder || !extension || !iconDir) return 0;
	list = &shell.window[windowID].lists[listID];
	memset(listScanBuffer, 0, sizeof(listScanBuffer));
	fileCount = trap_FS_GetFileList(folder, extension, listScanBuffer, sizeof(listScanBuffer));
	listScanBuffer[sizeof(listScanBuffer) - 1] = '\0';
	file = listScanBuffer;

	for(i = 0; i < fileCount && list->count < LIST_MAX_ENTRIES && file < bufferEnd; i++) {
		listEntry_s* entry;
		char* terminator = memchr(file, '\0', bufferEnd - file);
		char rawName[MAX_JS_STRINGSIZE];
		char fullPath[MAX_JS_STRINGSIZE];
		char iconPath[MAX_JS_STRINGSIZE];
		char fileExtension[LIST_MAX_EXTENSION] = "";
		char* dot;
		int fileLength;
		int rawLength;
		bool isDirectory;

		if(!terminator) break;
		fileLength = terminator - file;
		if(fileLength <= 0) break;
		if(fileLength >= sizeof(rawName)) {
			file = terminator + 1;
			continue;
		}
		Q_strncpyz(rawName, file, sizeof(rawName));
		rawLength = strlen(rawName);
		isDirectory = (file[fileLength - 1] == '/');
		if(isDirectory && rawLength > 0) rawName[rawLength - 1] = '\0';
		if(!rawName[0] || !strcmp(rawName, ".") || !strcmp(rawName, "..")) {
			file = terminator + 1;
			continue;
		}

		entry = UI_ListAppendEntry(list);
		if(!entry) break;
		entry->type = isDirectory ? LIST_ENTRY_DIRECTORY : LIST_ENTRY_FILE;
		entry->fileType = isDirectory ? LIST_FILETYPE_DIRECTORY : LIST_FILETYPE_UNKNOWN;
		entry->previewType = previewType;

		if(isDirectory) {
			Q_strncpyz(entry->name, rawName, sizeof(entry->name));
		} else {
			dot = strrchr(rawName, '.');
			if(dot && strlen(dot) < sizeof(fileExtension)) Q_strncpyz(fileExtension, dot, sizeof(fileExtension));
			COM_StripExtension(rawName, entry->name, sizeof(entry->name));
			entry->fileType = UI_ListFileType(fileExtension);
		}
		Q_strncpyz(entry->extension, fileExtension, sizeof(entry->extension));
		UI_ListJoinPath(fullPath, sizeof(fullPath), folder, rawName);
		if(isDirectory && fullPath[strlen(fullPath) - 1] != '/') Q_strcat(fullPath, sizeof(fullPath), "/");
		Q_strncpyz(entry->path, fullPath, sizeof(entry->path));

		if(iconDir[0] && !isDirectory) {
			UI_ListJoinPath(iconPath, sizeof(iconPath), iconDir, entry->name);
			Q_strncpyz(entry->iconPath, iconPath, sizeof(entry->iconPath));
		}
		entry->previewPrepared = false;
		added++;
		file = terminator + 1;
	}
	if(i < fileCount && list->count >= LIST_MAX_ENTRIES) {
		trap_Print("#ff5UI list: entry limit reached (4096)\n");
	}
	return added;
}

float UI_ElementTextWidth(int windowID, int elementID) {
	window_s* window;
	element_s* element;
	float textScale;

	if(windowID < 0 || windowID >= SHELL_MAX_WINDOWS) return 0.0f;
	if(elementID < 0 || elementID >= WINDOW_MAX_ELEMENTS) return 0.0f;

	window = &shell.window[windowID];
	element = &window->element[elementID];
	if(!window->created || !element->created || element->type == ETYPE_PICTURE || element->type == ETYPE_LIST) return 0.0f;

	// Mirror UI_AdjustToWindow() exactly, including the special window-button scale.
	if(element->type == ETYPE_WINDOWBUTTON)
		textScale = element->baseScale * shell.scale;
	else
		textScale = element->baseScale * ((window->style & UI_NOSCALE) ? 1.0f : window->scaleFactor);

	// Use the same font renderer, style flags and character limit as UI_Button_Draw().
	return stringWidth(element->text, textScale, element->style, 256);
}

void UI_SetMargin(int windowID, int elementID, float x, float y, float w, float h) {  // Устанавливает отступы
	shell.window[windowID].element[elementID].baseMargin4[0] = x;
	shell.window[windowID].element[elementID].baseMargin4[1] = y;
	shell.window[windowID].element[elementID].baseMargin4[2] = w;
	shell.window[windowID].element[elementID].baseMargin4[3] = h;
}
