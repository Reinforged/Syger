#ifndef SYGER_DATA_H
#define SYGER_DATA_H

#include <stddef.h>

typedef enum {
    DATA_NONE,
    DATA_BOOL,
    DATA_INT,
    DATA_FLOAT,
    DATA_STRING,
    DATA_ARRAY,
    DATA_MAP
} DataType;

typedef struct DataNode DataNode;

struct DataNode {
    DataType type;
    long integer;
    double number;
    int boolean;
    char *string;
    size_t length;
    DataNode **items;
    DataNode **keys;
    int count;
    int capacity;
};

typedef struct {
    int line;
    char message[256];
} DataError;

const char *data_format_for_path(const char *path);

DataNode *data_parse(const char *text, size_t length, const char *format, DataError *error);

void data_free(DataNode *node);

#endif
