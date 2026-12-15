#ifndef FL_JSON_H
#define FL_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    FL_JSON_NULL,
    FL_JSON_BOOL,
    FL_JSON_NUMBER,
    FL_JSON_STRING,
    FL_JSON_ARRAY,
    FL_JSON_OBJECT
} fl_json_type;

typedef struct fl_json fl_json;

/* Parse one complete JSON value from text. Returns NULL and writes a short
 * diagnostic to error on malformed input or allocation failure. */
fl_json *fl_json_parse(const char *text, size_t length, char *error, size_t error_size);
void fl_json_free(fl_json *value);

fl_json_type fl_json_typeof(const fl_json *value);

const fl_json *fl_json_obj_get(const fl_json *object, const char *key);
size_t fl_json_object_size(const fl_json *object);
const char *fl_json_object_key(const fl_json *object, size_t index);
const fl_json *fl_json_object_value(const fl_json *object, size_t index);

size_t fl_json_array_size(const fl_json *array);
const fl_json *fl_json_array_get(const fl_json *array, size_t index);

const char *fl_json_string(const fl_json *value);
bool fl_json_bool(const fl_json *value, bool *out);
bool fl_json_number(const fl_json *value, double *out);
bool fl_json_uint(const fl_json *value, uint64_t *out);

#endif
