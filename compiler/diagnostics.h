#ifndef SYGER_DIAGNOSTICS_H
#define SYGER_DIAGNOSTICS_H

#include "lexer.h"

typedef struct {
    const char *path;
    const char *text;
} Source;

extern const Source *diagnostics_source;

extern int diagnostics_line;

void diagnostics_push_frame(const char *function_name, int call_line);
void diagnostics_pop_frame(void);

_Noreturn void diagnostics_syntax_error(
    const Token *token,
    const char *code,
    const char *message,
    const char *help
);

_Noreturn void diagnostics_error(
    const char *source,
    const Token *token,
    const char *code,
    const char *message,
    const char *help
);

_Noreturn void diagnostics_runtime_error(
    const char *code,
    const char *message,
    const char *help
);

_Noreturn void diagnostics_runtime_errorf(
    const char *code,
    const char *help,
    const char *format,
    ...
);

_Noreturn void diagnostics_fatal(
    const char *code,
    const char *message,
    const char *help
);

const char *diagnostics_closest_name(
    const char *name,
    const char *const *candidates,
    int candidate_count
);

#endif
