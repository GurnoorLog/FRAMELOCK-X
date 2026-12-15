#ifndef FL_SCENARIO_H
#define FL_SCENARIO_H

#include "fl_jsonw.h"
#include "fl_render.h"
#include "verifier.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    const char *name;
    fl_decision decision;
} fl_scenario_event;

typedef struct {
    fl_scenario_event *events;
    size_t count;
} fl_scenario_result;

/* Evaluate a .flx scenario with the portable verifier library. Returns an
 * FL_EXIT_* code. The verifier never authorizes real or simulated motion here. */
int fl_scenario_run(const char *config_path, const char *scenario_path,
                    fl_scenario_result *out, char *error, size_t error_size);
void fl_scenario_free(fl_scenario_result *result);

void fl_scenario_print(FILE *out, const fl_ui *ui, const fl_scenario_result *result,
                       const char *config_path, const char *scenario_path);
void fl_scenario_emit_report(FILE *out, const fl_scenario_result *result,
                             const char *config_path, const char *scenario_path,
                             const char *schema_id, const char *command, bool pretty);

#endif
