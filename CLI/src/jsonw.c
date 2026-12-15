#include "fl_jsonw.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>

static void write_string(FILE *out, const char *text)
{
    fputc('"', out);
    for (const unsigned char *p = (const unsigned char *)(text == NULL ? "" : text); *p; ++p) {
        const unsigned char c = *p;
        switch (c) {
        case '"': fputs("\\\"", out); break;
        case '\\': fputs("\\\\", out); break;
        case '\b': fputs("\\b", out); break;
        case '\f': fputs("\\f", out); break;
        case '\n': fputs("\\n", out); break;
        case '\r': fputs("\\r", out); break;
        case '\t': fputs("\\t", out); break;
        default:
            if (c < 0x20) fprintf(out, "\\u%04x", (unsigned)c);
            else fputc(c, out);
            break;
        }
    }
    fputc('"', out);
}

static void indent(fl_jw *jw, int depth)
{
    for (int i = 0; i < depth; ++i) fputs("  ", jw->out);
}

static void prefix(fl_jw *jw, const char *key)
{
    if (jw->depth > 0) {
        if (!jw->first[jw->depth - 1]) fputc(',', jw->out);
        jw->first[jw->depth - 1] = false;
        if (jw->pretty) {
            fputc('\n', jw->out);
            indent(jw, jw->depth);
        }
    }
    if (key != NULL) {
        write_string(jw->out, key);
        fputs(jw->pretty ? ": " : ":", jw->out);
    }
}

void fl_jw_init(fl_jw *jw, FILE *out, bool pretty)
{
    jw->out = out;
    jw->pretty = pretty;
    jw->depth = 0;
    for (size_t i = 0; i < sizeof jw->first / sizeof jw->first[0]; ++i) jw->first[i] = true;
}

void fl_jw_begin_object(fl_jw *jw, const char *key)
{
    prefix(jw, key);
    fputc('{', jw->out);
    if (jw->depth < (int)(sizeof jw->first / sizeof jw->first[0])) {
        jw->first[jw->depth] = true;
    }
    jw->depth++;
}

void fl_jw_end_object(fl_jw *jw)
{
    if (jw->depth <= 0) return;
    jw->depth--;
    if (jw->pretty && !jw->first[jw->depth]) {
        fputc('\n', jw->out);
        indent(jw, jw->depth);
    }
    fputc('}', jw->out);
    if (jw->depth == 0 && jw->pretty) fputc('\n', jw->out);
}

void fl_jw_begin_array(fl_jw *jw, const char *key)
{
    prefix(jw, key);
    fputc('[', jw->out);
    if (jw->depth < (int)(sizeof jw->first / sizeof jw->first[0])) {
        jw->first[jw->depth] = true;
    }
    jw->depth++;
}

void fl_jw_end_array(fl_jw *jw)
{
    if (jw->depth <= 0) return;
    jw->depth--;
    if (jw->pretty && !jw->first[jw->depth]) {
        fputc('\n', jw->out);
        indent(jw, jw->depth);
    }
    fputc(']', jw->out);
    if (jw->depth == 0 && jw->pretty) fputc('\n', jw->out);
}

void fl_jw_null(fl_jw *jw, const char *key)
{
    prefix(jw, key);
    fputs("null", jw->out);
}

void fl_jw_bool(fl_jw *jw, const char *key, bool value)
{
    prefix(jw, key);
    fputs(value ? "true" : "false", jw->out);
}

void fl_jw_string(fl_jw *jw, const char *key, const char *value)
{
    if (value == NULL) {
        fl_jw_null(jw, key);
        return;
    }
    prefix(jw, key);
    write_string(jw->out, value);
}

void fl_jw_u64(fl_jw *jw, const char *key, uint64_t value)
{
    prefix(jw, key);
    fprintf(jw->out, "%" PRIu64, value);
}

void fl_jw_double(fl_jw *jw, const char *key, double value)
{
    if (!isfinite(value)) {
        fl_jw_null(jw, key);
        return;
    }
    prefix(jw, key);
    fprintf(jw->out, "%.17g", value);
}
