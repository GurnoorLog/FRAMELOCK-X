#ifndef FL_RECORDING_H
#define FL_RECORDING_H

#include "fl_json.h"
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    FL_RECORDING_NONE = 0,
    FL_RECORDING_WORKBENCH,
    FL_RECORDING_REPLAY,
    FL_RECORDING_QNX_EVENTS
} fl_recording_format;

typedef struct {
    fl_recording_format format;
    int schema;
    bool schema_mixed;
    char *path;
    char *buffer;
    fl_json **lines;
    fl_json **records;
    size_t count;
    size_t capacity;
    size_t skipped;
} fl_recording;

/* Returns an FL_EXIT_* code. On failure error holds a diagnostic. */
int fl_recording_load(const char *path, fl_recording *out, char *error, size_t error_size);
void fl_recording_free(fl_recording *recording);

const char *fl_recording_format_name(fl_recording_format format);
const fl_json *fl_recording_record(const fl_recording *recording, size_t index);
const fl_json *fl_recording_root(const fl_recording *recording, size_t index);
const char *fl_recording_case(const fl_recording *recording, size_t index);

/* Returns true when the file starts with a JSON object/array after whitespace. */
int fl_file_looks_like_json(const char *path, bool *out);

#endif
