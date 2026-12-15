#ifndef FL_JSONW_H
#define FL_JSONW_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* Small streaming JSON writer used for valid, source-derived output. */
typedef struct {
    FILE *out;
    bool pretty;
    int depth;
    bool first[64];
} fl_jw;

void fl_jw_init(fl_jw *jw, FILE *out, bool pretty);
void fl_jw_begin_object(fl_jw *jw, const char *key);
void fl_jw_end_object(fl_jw *jw);
void fl_jw_begin_array(fl_jw *jw, const char *key);
void fl_jw_end_array(fl_jw *jw);
void fl_jw_null(fl_jw *jw, const char *key);
void fl_jw_bool(fl_jw *jw, const char *key, bool value);
void fl_jw_string(fl_jw *jw, const char *key, const char *value);
void fl_jw_u64(fl_jw *jw, const char *key, uint64_t value);
void fl_jw_double(fl_jw *jw, const char *key, double value);

#endif
