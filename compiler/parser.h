#ifndef SYGER_PARSER_H
#define SYGER_PARSER_H

#include "ast.h"
#include "lexer.h"

typedef struct SourceFile SourceFile;

typedef struct {
    Lexer *lexer;
    SourceFile *file;
    int block_depth;
    Token current;
    Token previous;
} Parser;

AstNode *parser_parse_file(const char *path, const char *text);
int parser_is_import_name(const Source *source, const char *name);

#endif
