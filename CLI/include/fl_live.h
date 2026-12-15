#ifndef FL_LIVE_H
#define FL_LIVE_H

#include "fl_render.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    bool connected;
    bool platform_supported;
    int connection_errno;
    char message[256];
    uint64_t pid;
    uint64_t state_code;
    uint64_t reason_code;
    uint64_t allow;
    uint64_t epoch;
    uint64_t instance;
    uint64_t session;
    uint64_t expiry_ns;
    uint64_t age_ns;
    uint64_t recovery;
    uint64_t hypothesis;
    uint64_t error;
    uint64_t outcome;
    uint64_t commit_ns;
    uint64_t last_epoch;
    uint64_t last_session;
    uint64_t last_command;
    double x_m;
    double y_m;
    double heading_rad;
    const char *state_name;
    const char *reason_name;
} fl_live_reply;

/* Read-only native QNX IPC calls (W_STATUS on safety, W_POSE on motion).
 * Return FL_EXIT_OK when a snapshot was received, FL_EXIT_UNAVAILABLE otherwise. */
int fl_live_status(fl_live_reply *out);
int fl_live_snapshot(fl_live_reply *out);

void fl_live_print_status(FILE *out, const fl_ui *ui, const fl_live_reply *reply);
void fl_live_print_snapshot(FILE *out, const fl_ui *ui, const fl_live_reply *reply);
void fl_live_emit_status_json(FILE *out, const fl_live_reply *reply, bool pretty);
void fl_live_emit_snapshot_json(FILE *out, const fl_live_reply *reply, bool pretty);

#endif
