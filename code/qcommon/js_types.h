// Shared JS <-> QVM value ABI. Keep this layout identical on both sides
// of TRAP_JS_CALL / TRAP_JS_CONTEXT.
#ifndef NOIRE_JS_TYPES_H
#define NOIRE_JS_TYPES_H

#define MAX_JS_ARGS 32
#ifndef MAX_JS_STRINGSIZE
#define MAX_JS_STRINGSIZE 256
#endif

typedef enum {
    JS_TYPE_NONE,
    JS_TYPE_INT,
    JS_TYPE_FLOAT,
    JS_TYPE_STRING,
    JS_TYPE_VECTOR3,
    JS_TYPE_VECTOR4
} js_type_t;

typedef struct {
    int i;
    float f;
    char s[MAX_JS_STRINGSIZE];
    float vector[4];
} js_value_t;

typedef struct {
    js_type_t t[MAX_JS_ARGS];
    js_value_t v[MAX_JS_ARGS];
} js_args_t;

typedef struct {
    js_type_t t;
    js_value_t v;
} js_result_t;

#endif
