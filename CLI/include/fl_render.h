#ifndef FL_RENDER_H
#define FL_RENDER_H

#include "fl_jsonw.h"
#include "fl_recording.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef enum {
    FL_COLOR_RESET = 0,
    FL_COLOR_GREEN,
    FL_COLOR_AMBER,
    FL_COLOR_RED,
    FL_COLOR_DIM,
    FL_COLOR_BOLD
} fl_color;

typedef struct {
    bool color;
    bool json;
    int width;
} fl_ui;

void fl_ui_init(fl_ui *ui, bool no_color, bool json);
const char *fl_ansi(const fl_ui *ui, fl_color color);
fl_color fl_color_for_state(const char *state);
fl_color fl_color_for_outcome(unsigned outcome);
const char *fl_outcome_name(unsigned long long outcome);

/* Terminal width detection (fallback 120 columns). */
int fl_terminal_width(void);
bool fl_stdout_is_tty(void);

/* Human-readable rendering. */
void fl_print_workbench_detail(FILE *out, const fl_ui *ui, const fl_recording *rec,
                               size_t index);
void fl_print_replay_detail(FILE *out, const fl_ui *ui, const fl_recording *rec,
                            size_t index);
void fl_print_qnx_detail(FILE *out, const fl_ui *ui, const fl_recording *rec,
                         size_t index);
void fl_print_recording_summary(FILE *out, const fl_ui *ui, const fl_recording *rec,
                                const char *path);

/* Machine-readable rendering. */
void fl_emit_record_json(fl_jw *jw, const fl_recording *rec, size_t index, const char *key);
void fl_emit_inspect_json(FILE *out, const fl_recording *rec, const char *path,
                          size_t index, const char *command, bool pretty);
void fl_emit_recording_json(FILE *out, const fl_recording *rec, const char *path,
                            const char *schema_id, const char *command,
                            bool include_summary, bool pretty);

/* JSON DOM helpers shared by renderers. */
bool fl_json_u64(const fl_json *object, const char *key, uint64_t *out);
bool fl_json_num(const fl_json *object, const char *key, double *out);
const char *fl_json_str(const fl_json *object, const char *key);
void fl_json_emit_dom(fl_jw *jw, const fl_json *value, const char *key);

#endif
