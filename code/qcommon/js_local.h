// Copyright (C) 2026 Noire's Mod [noire.dev] — GPLv2

#include "js_types.h"

extern js_args_t* vmargs;
extern js_result_t* vmresult;

void JS_Restart(void);
void JS_Init(void);
void VMContext(js_args_t* args, js_result_t* result);
bool JSOpenFile(const char* filename, int notify);
void JSLoadScripts(const char* path, const char* name);
bool JSEval(const char* code, bool doPrint, bool doResult, js_result_t* result);
bool JSCall(int func_id, js_args_t* args, js_result_t* result);
