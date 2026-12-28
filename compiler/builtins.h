#ifndef SYGER_BUILTINS_H
#define SYGER_BUILTINS_H

#include "value.h"

int builtin_exists(const char *name);

void builtin_check_arity(const char *name, int count);

const char *builtin_usage_text(const char *name);

Value builtin_call(const char *name, Value *args, int count);

void builtins_set_script(const char *path);

Value builtin_import(const char *path);

void builtin_sort(Value *array);

#endif
