#ifndef SYGER_INTERPRETER_H
#define SYGER_INTERPRETER_H

#include "ast.h"

void interpreter_run(AstNode *program);
int interpreter_is_builtin(const char *name);
void interpreter_set_arguments(int count, char **arguments);

#endif
