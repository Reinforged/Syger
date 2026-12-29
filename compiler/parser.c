#include "parser.h"
#include "builtins.h"
#include "diagnostics.h"
#include "interpreter.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *name;
    SourceFile *file;
} ImportName;

struct SourceFile {
    Source source;
    char *identity;
    char *directory;
    char prefix[16];
    AstNode *program;
    ImportName *imports;
    int import_count;
};

static SourceFile **files = NULL;
static int file_count = 0;

static void advance(Parser *parser)
{
    parser->previous = parser->current;
    parser->current = lexer_next(parser->lexer);
    ast_current_line = parser->previous.line;
}

static void add_statement(AstNode *block, int line, AstNode *statement)
{
    statement->line = line;
    ast_program_add(block, statement);
}

static void parser_error(Parser *parser, const char *message)
{
    Token at = parser->current;

    if (parser->previous.start != NULL &&
        (at.type == TOKEN_EOF || at.type == TOKEN_INDENT || at.type == TOKEN_DEDENT ||
         at.line > parser->previous.line))
    {
        at = parser->previous;
        at.start = parser->previous.start + parser->previous.length;
        at.length = 1;
    }

    diagnostics_syntax_error(&at, "E2001", message, NULL);
}

static void consume(
    Parser *parser,
    TokenType type,
    const char *message
)
{
    if (parser->current.type == type)
    {
        advance(parser);
        return;
    }

    parser_error(parser, message);
}

static char *token_to_string(Token token)
{
    char *text = malloc((size_t)token.length + 1);

    if (text == NULL)
    {
        fprintf(stderr, "Syger: out of memory.\n");
        exit(1);
    }

    memcpy(text, token.start, (size_t)token.length);
    text[token.length] = '\0';

    return text;
}

static void *checked_alloc(size_t size)
{
    void *memory = malloc(size);

    if (memory == NULL)
    {
        diagnostics_fatal("E0003", "Out of memory.", NULL);
    }

    return memory;
}

static char *join_text(const char *first, const char *second)
{
    size_t size = strlen(first) + strlen(second) + 1;
    char *joined = checked_alloc(size);
    snprintf(joined, size, "%s%s", first, second);
    return joined;
}

static char *own_name(Parser *parser, Token token)
{
    char *name = token_to_string(token);
    char *qualified = join_text(parser->file->prefix, name);
    free(name);
    return qualified;
}

static SourceFile *find_import(const SourceFile *file, const char *name)
{
    for (int i = 0; i < file->import_count; i++)
    {
        if (strcmp(file->imports[i].name, name) == 0)
        {
            return file->imports[i].file;
        }
    }

    return NULL;
}

int parser_is_import_name(const Source *source, const char *name)
{
    for (int i = 0; i < file_count; i++)
    {
        if (&files[i]->source == source)
        {
            return find_import(files[i], name) != NULL;
        }
    }

    return 0;
}

static const char *top_level_name(const AstNode *statement, int is_function)
{
    if (is_function)
    {
        return statement->type == AST_FUNCTION ? statement->function.name : NULL;
    }

    return statement->type == AST_VARIABLE_DECLARATION ? statement->variable_declaration.name : NULL;
}

_Noreturn static void unknown_member_error(const SourceFile *file, const Token *token, const char *import_name, const char *member, int is_function)
{
    int count = file->program->program.count;
    const char **candidates = checked_alloc(sizeof(char *) * (size_t)(count + 1));

    for (int i = 0; i < count; i++)
    {
        const char *name = top_level_name(file->program->program.statements[i], is_function);
        candidates[i] = name != NULL ? ast_display_name(name) : NULL;
    }

    const char *closest = diagnostics_closest_name(member, candidates, count);
    char message[512];
    char help[512];

    snprintf(message, sizeof(message), "'%s' has no %s '%s'", import_name, is_function ? "function" : "variable", member);

    if (closest != NULL)
    {
        snprintf(help, sizeof(help), "did you mean '%s'?", closest);
    }
    else
    {
        snprintf(help, sizeof(help), "only names defined at the top level of '%s' can be used", file->source.path);
    }

    diagnostics_syntax_error(token, "E3027", message, help);
}

static char *parse_member(Parser *parser)
{
    Token import_token = parser->previous;
    char *import_name = token_to_string(import_token);
    SourceFile *file = find_import(parser->file, import_name);

    if (file == NULL)
    {
        char message[512];
        snprintf(message, sizeof(message), "'%s' is not an imported .sg file", import_name);
        diagnostics_syntax_error(&import_token, "E3001", message, "import the .sg file above this line; to read a map, use name[\"key\"]");
    }

    advance(parser);

    if (parser->current.type != TOKEN_IDENTIFIER)
    {
        parser_error(parser, "Expected a name after '.'.");
    }

    advance(parser);

    Token member_token = parser->previous;
    int is_function = parser->current.type == TOKEN_LEFT_PAREN;
    char *member = token_to_string(member_token);
    char *qualified = join_text(file->prefix, member);
    const char *interned = ast_intern(qualified);
    int found = 0;

    for (int i = 0; i < file->program->program.count && !found; i++)
    {
        found = top_level_name(file->program->program.statements[i], is_function) == interned;
    }

    if (!found)
    {
        unknown_member_error(file, &member_token, import_name, member, is_function);
    }

    free(member);
    free(import_name);
    return qualified;
}

static AstNode *parse_string(Parser *parser)
{
    int length = parser->previous.length - 2;

    if (length < 0)
    {
        parser_error(parser, "Invalid string literal.");
    }

    char *value = malloc((size_t)length + 1);

    if (value == NULL)
    {
        fprintf(stderr, "Syger: out of memory.\n");
        exit(1);
    }

    const char *raw = parser->previous.start + 1;
    int out = 0;

    for (int i = 0; i < length; i++)
    {
        char c = raw[i];

        if (c == '\\' && i + 1 < length)
        {
            char e = raw[++i];
            c = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e;
        }

        value[out++] = c;
    }

    value[out] = '\0';

    AstNode *node = ast_create_string(value);

    free(value);

    return node;
}

static char *number_text(Token token)
{
    char *text = token_to_string(token);
    int out = 0;

    for (int i = 0; text[i] != '\0'; i++)
    {
        if (text[i] != '_')
        {
            text[out++] = text[i];
        }
    }

    text[out] = '\0';
    return text;
}

static AstNode *parse_integer(Parser *parser)
{
    char *text = number_text(parser->previous);

    long value = strtol(text, NULL, 10);

    free(text);

    return ast_create_integer(value);
}

static AstNode *parse_float(Parser *parser)
{
    char *text = number_text(parser->previous);

    double value = strtod(text, NULL);

    free(text);

    return ast_create_float(value);
}

static AstNode *parse_call(Parser *parser, const char *name);
static AstNode *parse_own_call(Parser *parser);
static AstNode *parse_expression(Parser *parser);
static AstNode *parse_index(Parser *parser, AstNode *array);

static AstNode *parse_array(Parser *parser)
{
    AstNode **elements = NULL;
    int count = 0;

    while (parser->current.type != TOKEN_RIGHT_BRACKET)
    {
        {
            AstNode *element = parse_expression(parser);

            AstNode **new_elements = realloc(
                elements,
                sizeof(AstNode *) * (size_t)(count + 1)
            );

            if (new_elements == NULL)
            {
                fprintf(stderr, "Syger: out of memory.\n");
                exit(1);
            }

            elements = new_elements;
            elements[count] = element;
            count++;

            if (parser->current.type != TOKEN_COMMA)
            {
                break;
            }

            advance(parser);
        }
    }

    consume(
        parser,
        TOKEN_RIGHT_BRACKET,
        "Expected ']' after array elements."
    );

    return ast_create_array(elements, count);
}

static void *grow_array(void *items, int count, size_t size)
{
    void *grown = realloc(items, size * (size_t)(count + 1));

    if (grown == NULL)
    {
        fprintf(stderr, "Syger: out of memory.\n");
        exit(1);
    }

    return grown;
}

static AstNode *parse_map(Parser *parser)
{
    AstNode **keys = NULL;
    AstNode **values = NULL;
    int count = 0;

    while (parser->current.type != TOKEN_RIGHT_BRACE)
    {
        AstNode *key = parse_expression(parser);
        consume(parser, TOKEN_COLON, "Expected ':' after map key.");
        AstNode *value = parse_expression(parser);

        keys = grow_array(keys, count, sizeof(AstNode *));
        values = grow_array(values, count, sizeof(AstNode *));
        keys[count] = key;
        values[count] = value;
        count++;

        if (parser->current.type != TOKEN_COMMA)
        {
            break;
        }

        advance(parser);
    }

    consume(parser, TOKEN_RIGHT_BRACE, "Expected '}' after map entries.");

    return ast_create_map(keys, values, count);
}

static AstNode *parse_postfix(Parser *parser, AstNode *node)
{
    while (parser->current.type == TOKEN_LEFT_BRACKET)
    {
        advance(parser);
        node = parse_index(parser, node);
    }

    return node;
}

static AstNode *parse_primary(Parser *parser)
{
    AstNode *node = NULL;

    if (parser->current.type == TOKEN_LEFT_PAREN)
    {
        advance(parser);

        node = parse_expression(parser);

        consume(
            parser,
            TOKEN_RIGHT_PAREN,
            "Expected ')' after expression."
        );

        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_LEFT_BRACKET)
    {
        advance(parser);
        node = parse_array(parser);
        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_STRING)
    {
        advance(parser);
        node = parse_string(parser);
        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_NUMBER)
    {
        advance(parser);
        node = parse_integer(parser);
        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_FLOAT)
    {
        advance(parser);
        node = parse_float(parser);
        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_LEFT_BRACE)
    {
        advance(parser);
        node = parse_map(parser);
        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_TRUE)
    {
        advance(parser);
        node = ast_create_boolean(1);
        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_FALSE)
    {
        advance(parser);
        node = ast_create_boolean(0);
        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_NONE)
    {
        advance(parser);
        node = ast_create_none();
        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_MINUS)
    {
        TokenType operator = parser->current.type;
        advance(parser);

        node = ast_create_unary(
            operator,
            parse_primary(parser)
        );

        return parse_postfix(parser, node);
    }

    if (parser->current.type == TOKEN_IDENTIFIER)
    {
        advance(parser);

        if (parser->current.type == TOKEN_LEFT_PAREN)
        {
            node = parse_own_call(parser);
        }
        else if (parser->current.type == TOKEN_DOT)
        {
            char *name = parse_member(parser);
            node = parser->current.type == TOKEN_LEFT_PAREN
                ? parse_call(parser, name)
                : ast_create_variable_reference(name);
            free(name);
        }
        else
        {
            char *name = own_name(parser, parser->previous);
            node = ast_create_variable_reference(name);
            free(name);
        }

        return parse_postfix(parser, node);
    }

    parser_error(parser, "Expected an expression.");
    return NULL;
}

static AstNode *parse_index(Parser *parser, AstNode *array)
{
    AstNode *index = parse_expression(parser);

    consume(
        parser,
        TOKEN_RIGHT_BRACKET,
        "Expected ']' after array index."
    );

    return ast_create_index(array, index);
}

static AstNode *parse_multiplication(Parser *parser)
{
    AstNode *left = parse_primary(parser);

    while (
        parser->current.type == TOKEN_STAR ||
        parser->current.type == TOKEN_SLASH ||
        parser->current.type == TOKEN_PERCENT
    )
    {
        TokenType operator = parser->current.type;
        advance(parser);

        AstNode *right = parse_primary(parser);

        left = ast_create_binary(left, operator, right);
    }

    return left;
}

static AstNode *parse_addition(Parser *parser)
{
    AstNode *left = parse_multiplication(parser);

    while (
        parser->current.type == TOKEN_PLUS ||
        parser->current.type == TOKEN_MINUS
    )
    {
        TokenType operator = parser->current.type;
        advance(parser);

        AstNode *right = parse_multiplication(parser);

        left = ast_create_binary(left, operator, right);
    }

    return left;
}

static AstNode *parse_comparison(Parser *parser)
{
    AstNode *left = parse_addition(parser);

    while (
        parser->current.type == TOKEN_EQUAL_EQUAL ||
        parser->current.type == TOKEN_BANG_EQUAL ||
        parser->current.type == TOKEN_LESS ||
        parser->current.type == TOKEN_LESS_EQUAL ||
        parser->current.type == TOKEN_GREATER ||
        parser->current.type == TOKEN_GREATER_EQUAL
    )
    {
        TokenType operator = parser->current.type;
        advance(parser);

        AstNode *right = parse_addition(parser);

        left = ast_create_binary(left, operator, right);
    }

    return left;
}

static AstNode *parse_not(Parser *parser)
{
    if (parser->current.type == TOKEN_NOT)
    {
        TokenType operator = parser->current.type;
        advance(parser);

        AstNode *operand = parse_not(parser);

        return ast_create_unary(
            operator,
            operand
        );
    }

    return parse_comparison(parser);
}

static AstNode *parse_and(Parser *parser)
{
    AstNode *left = parse_not(parser);

    while (parser->current.type == TOKEN_AND)
    {
        TokenType operator = parser->current.type;
        advance(parser);

        AstNode *right = parse_not(parser);

        left = ast_create_binary(
            left,
            operator,
            right
        );
    }

    return left;
}

static AstNode *parse_or(Parser *parser)
{
    AstNode *left = parse_and(parser);

    while (parser->current.type == TOKEN_OR)
    {
        TokenType operator = parser->current.type;
        advance(parser);

        AstNode *right = parse_and(parser);

        left = ast_create_binary(
            left,
            operator,
            right
        );
    }

    return left;
}

static AstNode *parse_expression(Parser *parser)
{
    return parse_or(parser);
}

static AstNode *parse_variable_declaration(Parser *parser)
{
    char *name = own_name(parser, parser->previous);

    consume(
        parser,
        TOKEN_EQUAL,
        "Expected '=' after variable name."
    );

    AstNode *value = parse_expression(parser);

    AstNode *declaration =
        ast_create_variable_declaration(name, value);

    free(name);

    return declaration;
}

static AstNode *parse_index_assignment(Parser *parser, AstNode *array)
{
    while (parser->current.type == TOKEN_LEFT_BRACKET)
    {
        advance(parser);
        array = parse_index(parser, array);
    }

    consume(
        parser,
        TOKEN_EQUAL,
        "Expected '=' after array index."
    );

    AstNode *value = parse_expression(parser);

    if (array->type != AST_INDEX)
    {
        ast_free(array);
        ast_free(value);
        parser_error(parser, "Expected an array index assignment.");
    }

    AstNode *assignment = ast_create_index_assignment(
        array->index.array,
        array->index.index,
        value
    );

    free(array);

    return assignment;
}

static AstNode *parse_call(Parser *parser, const char *name)
{
    consume(
        parser,
        TOKEN_LEFT_PAREN,
        "Expected '(' after function name."
    );

    AstNode **arguments = NULL;
    int argument_count = 0;

    while (parser->current.type != TOKEN_RIGHT_PAREN)
    {
        {
            AstNode *argument = parse_expression(parser);

            AstNode **new_arguments = realloc(
                arguments,
                sizeof(AstNode *) * (argument_count + 1)
            );

            if (new_arguments == NULL)
            {
                fprintf(stderr, "Out of memory.\n");
                exit(1);
            }

            arguments = new_arguments;
            arguments[argument_count] = argument;
            argument_count++;

            if (parser->current.type != TOKEN_COMMA)
            {
                break;
            }

            advance(parser);
        }
    }

    consume(
        parser,
        TOKEN_RIGHT_PAREN,
        "Expected ')' after function arguments."
    );

    return ast_create_call(name, arguments, argument_count);
}

static AstNode *parse_own_call(Parser *parser)
{
    char *name = token_to_string(parser->previous);

    if (!interpreter_is_builtin(name))
    {
        free(name);
        name = own_name(parser, parser->previous);
    }

    AstNode *node = parse_call(parser, name);
    free(name);
    return node;
}

static AstNode *parse_identifier_statement(Parser *parser)
{
    if (parser->current.type != TOKEN_IDENTIFIER)
    {
        parser_error(parser, "Expected a statement.");
    }

    advance(parser);

    if (parser->current.type == TOKEN_EQUAL)
    {
        return parse_variable_declaration(parser);
    }

    if (parser->current.type == TOKEN_LEFT_PAREN)
    {
        return parse_own_call(parser);
    }

    int is_member = parser->current.type == TOKEN_DOT;

    if (!is_member && parser->current.type != TOKEN_LEFT_BRACKET)
    {
        parser_error(parser, "Expected '=' or '(' after identifier.");
    }

    char *name = is_member ? parse_member(parser) : own_name(parser, parser->previous);
    AstNode *statement = NULL;

    if (is_member && parser->current.type == TOKEN_LEFT_PAREN)
    {
        statement = parse_call(parser, name);
    }
    else if (parser->current.type == TOKEN_LEFT_BRACKET)
    {
        statement = parse_index_assignment(parser, ast_create_variable_reference(name));
    }
    else if (parser->current.type == TOKEN_EQUAL)
    {
        parser_error(parser, "Names in an imported file can't be reassigned from outside it.");
    }
    else
    {
        parser_error(parser, "Expected '(' or '[' after an imported name.");
    }

    free(name);
    return statement;
}

static AstNode *parse_if(Parser *parser);
static AstNode *parse_or(Parser *parser);
static AstNode *parse_and(Parser *parser);
static AstNode *parse_not(Parser *parser);
static AstNode *parse_if(Parser *parser);
static AstNode *parse_while(Parser *parser);
static AstNode *parse_function(Parser *parser);
static AstNode *parse_return(Parser *parser);
static AstNode *parse_break(void);
static AstNode *parse_continue(void);

static AstNode *parse_block(Parser *parser);

static AstNode *parse_for(Parser *parser)
{
    if (parser->current.type != TOKEN_IDENTIFIER)
    {
        parser_error(parser, "Expected a variable name after 'for'.");
    }

    advance(parser);
    char *name = own_name(parser, parser->previous);

    consume(parser, TOKEN_IN, "Expected 'in' after the for loop variable.");

    AstNode *iterable = parse_expression(parser);
    AstNode *body = parse_block(parser);
    AstNode *node = ast_create_for(name, iterable, body);

    free(name);
    return node;
}

static char *normalize_path(const char *path)
{
    char *result = checked_alloc(strlen(path) + 2);
    size_t length = 0;
    int absolute = path[0] == '/';

    result[0] = '\0';

    while (*path != '\0')
    {
        size_t part = strcspn(path, "/");

        if (part == 2 && memcmp(path, "..", 2) == 0)
        {
            char *last = strrchr(result, '/');
            const char *name = last != NULL ? last + 1 : result;

            if (length > 0 && strcmp(name, "..") != 0)
            {
                length = last != NULL ? (size_t)(last - result) : 0;
                result[length] = '\0';
                part = 0;
            }
            else if (absolute)
            {
                part = 0;
            }
        }
        else if (part == 1 && path[0] == '.')
        {
            path++;
            part = 0;
        }

        if (part > 0)
        {
            if (length > 0 || absolute)
            {
                result[length++] = '/';
            }

            memcpy(result + length, path, part);
            length += part;
            result[length] = '\0';
            path += part;
        }
        else
        {
            path += strspn(path, ".");
        }

        path += strspn(path, "/");
    }

    return result;
}

static SourceFile *add_file(const char *path, const char *text)
{
    SourceFile *file = checked_alloc(sizeof(SourceFile));
    const char *slash = strrchr(path, '/');
    char *path_copy = join_text(path, "");

    file->source.path = path_copy;
    file->source.text = text;
    file->identity = normalize_path(path);
    file->directory = join_text(path, "");
    file->directory[slash != NULL ? slash - path + 1 : 0] = '\0';
    file->prefix[0] = '\0';
    file->program = NULL;
    file->imports = NULL;
    file->import_count = 0;

    if (file_count > 0)
    {
        snprintf(file->prefix, sizeof(file->prefix), "%d:", file_count);
    }

    files = grow_array(files, file_count, sizeof(SourceFile *));
    files[file_count++] = file;
    return file;
}

static void parse_file(SourceFile *file);

static AstNode *import_file(Parser *parser, const char *name, const char *path, const Token *token)
{
    char *identity = normalize_path(path);
    SourceFile *imported = NULL;
    AstNode *node = NULL;

    for (int i = 0; i < file_count; i++)
    {
        if (strcmp(files[i]->identity, identity) == 0)
        {
            imported = files[i];
        }
    }

    if (imported == NULL)
    {
        int line = ast_current_line;
        diagnostics_line = token->line;
        Value text = builtin_import(identity);
        imported = add_file(identity, join_text(text.string, ""));
        value_free(&text);
        parse_file(imported);
        diagnostics_source = &parser->file->source;
        ast_current_line = line;
        node = ast_create_module(imported->program, &imported->source);
    }
    else if (imported->program == NULL)
    {
        char message[512];
        snprintf(message, sizeof(message), "'%s' is already being imported", imported->source.path);
        diagnostics_syntax_error(token, "E3028", message, "files can't import each other; move the code they share into a third file");
    }
    else
    {
        node = ast_create_program();
    }

    free(identity);

    SourceFile *file = parser->file;
    file->imports = grow_array(file->imports, file->import_count, sizeof(ImportName));
    memmove(file->imports + 1, file->imports, sizeof(ImportName) * (size_t)file->import_count);
    file->imports[0].name = join_text(name, "");
    file->imports[0].file = imported;
    file->import_count++;
    return node;
}

static AstNode *parse_import(Parser *parser)
{
    if (parser->current.type != TOKEN_STRING)
    {
        parser_error(parser, "Expected a file path in quotes after 'import'.");
    }

    advance(parser);
    Token path_token = parser->previous;
    AstNode *path_node = parse_string(parser);
    char *path = path_node->string.value;
    char *name = NULL;

    if (parser->current.type == TOKEN_AS)
    {
        advance(parser);

        if (parser->current.type != TOKEN_IDENTIFIER)
        {
            parser_error(parser, "Expected a name after 'as'.");
        }

        advance(parser);
        name = token_to_string(parser->previous);
    }
    else
    {
        const char *base = strrchr(path, '/');
        base = base ? base + 1 : path;
        size_t length = strcspn(base, ".");
        int valid = length > 0 && !isdigit((unsigned char)base[0]);

        for (size_t i = 0; i < length; i++)
        {
            if (!isalnum((unsigned char)base[i]) && base[i] != '_')
            {
                valid = 0;
            }
        }

        if (!valid)
        {
            parser_error(parser, "This file name can't be used as a variable name; add 'as name'.");
        }

        name = malloc(length + 1);

        if (name == NULL)
        {
            fprintf(stderr, "Syger: out of memory.\n");
            exit(1);
        }

        memcpy(name, base, length);
        name[length] = '\0';
    }

    char *full_path = join_text(path[0] == '/' ? "" : parser->file->directory, path);
    size_t path_length = strlen(path);
    AstNode *node = NULL;

    if (path_length > 3 && strcmp(path + path_length - 3, ".sg") == 0)
    {
        if (parser->block_depth > 0)
        {
            diagnostics_syntax_error(&path_token, "E2001", "Import .sg files at the top level, not inside a block.", NULL);
        }

        node = import_file(parser, name, full_path, &path_token);
    }
    else
    {
        char *variable = join_text(parser->file->prefix, name);
        node = ast_create_variable_declaration(variable, ast_create_import(full_path));
        free(variable);
    }

    free(full_path);
    free(name);
    ast_free(path_node);
    return node;
}

static AstNode *parse_block(Parser *parser)
{
    if (parser->current.type != TOKEN_INDENT)
    {
        parser_error(
            parser,
            "Expected an indented block."
        );
    }

    advance(parser);

    AstNode *block = ast_create_program();
    parser->block_depth++;

    while (
        parser->current.type != TOKEN_DEDENT &&
        parser->current.type != TOKEN_EOF
    )
    {
        int line = parser->current.line;
        
        if (parser->current.type == TOKEN_RETURN)
        {
            advance(parser);
            add_statement(block, line, parse_return(parser));
            continue;
        }

        if (parser->current.type == TOKEN_BREAK)
        {
            advance(parser);
            add_statement(block, line, parse_break());
            continue;
        }

        if (parser->current.type == TOKEN_CONTINUE)
        {
            advance(parser);
            add_statement(block, line, parse_continue());
            continue;
        }
        
        if (parser->current.type == TOKEN_FUNCTION)
        {
            advance(parser);
            add_statement(block, line, parse_function(parser));
            continue;
        }
        
        if (parser->current.type == TOKEN_IF)
        {
            advance(parser);
            add_statement(block, line, parse_if(parser));
            continue;
        }
        
        if (parser->current.type == TOKEN_WHILE)
        {
            advance(parser);
            add_statement(block, line, parse_while(parser));
            continue;
        }

        if (parser->current.type == TOKEN_FOR)
        {
            advance(parser);
            add_statement(block, line, parse_for(parser));
            continue;
        }

        if (parser->current.type == TOKEN_IMPORT)
        {
            advance(parser);
            add_statement(block, line, parse_import(parser));
            continue;
        }

        add_statement(block, line, parse_identifier_statement(parser));
    }

    if (parser->current.type == TOKEN_DEDENT)
    {
        advance(parser);
    }

    parser->block_depth--;
    return block;
}

static AstNode *parse_if(Parser *parser)
{
    AstNode *condition = parse_expression(parser);

    AstNode *body = parse_block(parser);

    AstNode *else_body = NULL;

    if (parser->current.type == TOKEN_ELSE)
    {
        advance(parser);

        if (parser->current.type == TOKEN_IF)
        {
            advance(parser);
            else_body = parse_if(parser);
        }
        else
        {
            else_body = parse_block(parser);
        }
    }
    else if (parser->current.type == TOKEN_ELIF)
    {
        advance(parser);
        else_body = parse_if(parser);
    }

    return ast_create_if(
        condition,
        body,
        else_body
    );
}

static AstNode *parse_while(Parser *parser)
{
    AstNode *condition = parse_expression(parser);
    AstNode *body = parse_block(parser);

    return ast_create_while(
        condition,
        body
    );
}

static AstNode *parse_function(Parser *parser)
{
    if (parser->current.type != TOKEN_IDENTIFIER)
    {
        parser_error(parser, "Expected function name.");
    }

    advance(parser);

    char *name = own_name(parser, parser->previous);

    char **parameters = NULL;
    int parameter_count = 0;

    if (parser->current.type == TOKEN_LEFT_PAREN)
    {
        advance(parser);

        if (parser->current.type != TOKEN_RIGHT_PAREN)
        {
        while (1)
        {
            if (parser->current.type != TOKEN_IDENTIFIER)
            {
                parser_error(parser, "Expected parameter name.");
            }

            char **new_parameters = realloc(
                parameters,
                sizeof(char *) * (parameter_count + 1)
            );

            if (new_parameters == NULL)
            {
                fprintf(stderr, "Out of memory.\n");
                exit(1);
            }

            parameters = new_parameters;
            parameters[parameter_count] =
                own_name(parser, parser->current);

            parameter_count++;
            advance(parser);

            if (parser->current.type != TOKEN_COMMA)
            {
                break;
            }

            advance(parser);
            }
        }

        consume(
            parser,
            TOKEN_RIGHT_PAREN,
            "Expected ')' after function parameters."
        );
    }

    AstNode *body = parse_block(parser);

    AstNode *function = ast_create_function(
        name,
        parameters,
        parameter_count,
        body
    );

    free(name);

    return function;
}

static AstNode *parse_return(Parser *parser)
{
    AstNode *value = parse_expression(parser);

    return ast_create_return(value);
}

static AstNode *parse_break(void)
{
    return ast_create_break();
}

static AstNode *parse_continue(void)
{
    return ast_create_continue();
}


static AstNode *parse_program(Parser *parser)
{
    AstNode *program = ast_create_program();

    while (parser->current.type != TOKEN_EOF)
    {
        int line = parser->current.line;
        
        if (parser->current.type == TOKEN_RETURN)
        {
            advance(parser);
            add_statement(program, line, parse_return(parser));
            continue;
        }

        if (parser->current.type == TOKEN_BREAK)
        {
            advance(parser);
            add_statement(program, line, parse_break());
            continue;
        }

        if (parser->current.type == TOKEN_CONTINUE)
        {
            advance(parser);
            add_statement(program, line, parse_continue());
            continue;
        }
        
        if (parser->current.type == TOKEN_FUNCTION)
        {
            advance(parser);
            add_statement(program, line, parse_function(parser));
            continue;
        }
        
        if (parser->current.type == TOKEN_IF)
        {
            advance(parser);
            add_statement(program, line, parse_if(parser));
            continue;
        }
        
        if (parser->current.type == TOKEN_WHILE)
        {
            advance(parser);
            add_statement(program, line, parse_while(parser));
            continue;
        }

        if (parser->current.type == TOKEN_FOR)
        {
            advance(parser);
            add_statement(program, line, parse_for(parser));
            continue;
        }

        if (parser->current.type == TOKEN_IMPORT)
        {
            advance(parser);
            add_statement(program, line, parse_import(parser));
            continue;
        }
    

        add_statement(program, line, parse_identifier_statement(parser));
    }

    return program;
}

static void parse_file(SourceFile *file)
{
    Lexer lexer;
    Parser parser = {0};

    diagnostics_source = &file->source;
    lexer_init(&lexer, file->source.text);
    parser.lexer = &lexer;
    parser.file = file;
    advance(&parser);
    file->program = parse_program(&parser);
}

AstNode *parser_parse_file(const char *path, const char *text)
{
    SourceFile *file = add_file(path, text);
    parse_file(file);
    return file->program;
}
