#include "fl_live.h"
#include "fl.h"
#include "fl_jsonw.h"

#include "verifier.h"

#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#if defined(__QNXNTO__)
#include "ipc.h"
#endif

static void set_message(fl_live_reply *out, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vsnprintf(out->message, sizeof out->message, fmt, args);
    va_end(args);
}

static void initialize(fl_live_reply *out)
{
    memset(out, 0, sizeof *out);
    out->state_name = NULL;
    out->reason_name = NULL;
    out->platform_supported = false;
    out->connected = false;
}

int fl_live_status(fl_live_reply *out)
{
    initialize(out);
#if defined(__QNXNTO__)
    out->platform_supported = true;
    const wire request = ipc_packet(W_STATUS, 0);
    wire reply;
    errno = 0;
    if (ipc_call("safety", &request, &reply, CLI_MS) < 0) {
        const int error = errno != 0 ? errno : EIO;
        out->connection_errno = error;
        set_message(out, "QNX service unavailable: cannot read safety status (%s)", strerror(error));
        return FL_EXIT_UNAVAILABLE;
    }
    fl_pose2 pose;
    if (!ipc_pose(reply.word + R_X, &pose)) {
        out->connection_errno = EPROTO;
        set_message(out, "QNX service unavailable: safety reply contains an invalid pose");
        return FL_EXIT_UNAVAILABLE;
    }
    out->connected = true;
    out->pid = reply.word[R_PID];
    out->state_code = reply.word[R_STATE];
    out->reason_code = reply.word[R_REASON];
    out->state_name = fl_state_name((fl_state)out->state_code);
    out->reason_name = fl_reason_name((fl_reason)out->reason_code);
    out->allow = reply.word[R_ALLOW];
    out->epoch = reply.word[R_EPOCH];
    out->instance = reply.word[R_INSTANCE];
    out->session = reply.word[R_SESSION];
    out->expiry_ns = reply.word[R_EXPIRY];
    out->age_ns = reply.word[R_AGE];
    out->recovery = reply.word[R_RECOVERY];
    out->hypothesis = reply.word[R_HYPOTHESIS];
    out->error = reply.word[R_ERROR];
    out->outcome = reply.word[R_OUTCOME];
    out->commit_ns = reply.word[R_COMMIT_NS];
    out->last_epoch = reply.word[R_LAST_EPOCH];
    out->last_session = reply.word[R_LAST_SESSION];
    out->last_command = reply.word[R_LAST_ID];
    out->x_m = pose.translation.x_m;
    out->y_m = pose.translation.y_m;
    out->heading_rad = pose.heading_rad;
    return FL_EXIT_OK;
#else
    set_message(out, "QNX service unavailable: native IPC requires QNX Neutrino x86-64");
    return FL_EXIT_UNAVAILABLE;
#endif
}

int fl_live_snapshot(fl_live_reply *out)
{
    initialize(out);
#if defined(__QNXNTO__)
    out->platform_supported = true;
    const wire request = ipc_packet(W_POSE, 0);
    wire reply;
    errno = 0;
    if (ipc_call("motion", &request, &reply, CLI_MS) < 0) {
        const int error = errno != 0 ? errno : EIO;
        out->connection_errno = error;
        set_message(out, "QNX service unavailable: cannot read motion pose snapshot (%s)",
                    strerror(error));
        return FL_EXIT_UNAVAILABLE;
    }
    fl_pose2 pose;
    if (!ipc_pose(reply.word + R_X, &pose)) {
        out->connection_errno = EPROTO;
        set_message(out, "QNX service unavailable: motion snapshot contains an invalid pose");
        return FL_EXIT_UNAVAILABLE;
    }
    out->connected = true;
    out->pid = reply.word[R_PID];
    out->state_code = reply.word[R_STATE];
    out->reason_code = reply.word[R_REASON];
    out->state_name = fl_state_name((fl_state)out->state_code);
    out->reason_name = fl_reason_name((fl_reason)out->reason_code);
    out->epoch = reply.word[R_EPOCH];
    out->outcome = reply.word[R_OUTCOME];
    out->error = reply.word[R_ERROR];
    out->last_epoch = reply.word[R_LAST_EPOCH];
    out->last_session = reply.word[R_LAST_SESSION];
    out->last_command = reply.word[R_LAST_ID];
    out->x_m = pose.translation.x_m;
    out->y_m = pose.translation.y_m;
    out->heading_rad = pose.heading_rad;
    return FL_EXIT_OK;
#else
    set_message(out, "QNX service unavailable: native IPC requires QNX Neutrino x86-64");
    return FL_EXIT_UNAVAILABLE;
#endif
}

static void print_header(FILE *out, const fl_ui *ui, const char *title)
{
    fputs(fl_ansi(ui, FL_COLOR_BOLD), out);
    fputs("FRAMELOCK-X", out);
    fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    fputs("  ", out);
    fputs(title, out);
    fputc('\n', out);
}

static void print_connection(FILE *out, const fl_ui *ui, const fl_live_reply *reply)
{
    if (reply->connected) {
        fprintf(out, "  %-22s %sCONNECTED%s\n", "connection",
                fl_ansi(ui, FL_COLOR_GREEN), fl_ansi(ui, FL_COLOR_RESET));
    } else {
        fprintf(out, "  %-22s %sUNAVAILABLE%s\n", "connection",
                fl_ansi(ui, FL_COLOR_AMBER), fl_ansi(ui, FL_COLOR_RESET));
    }
    if (!reply->connected) {
        fprintf(out, "  %-22s %s\n", "detail", reply->message[0] != '\0' ? reply->message
                                                                         : "unavailable");
    }
}

void fl_live_print_status(FILE *out, const fl_ui *ui, const fl_live_reply *reply)
{
    print_header(out, ui, "status");
    fprintf(out, "  %-22s %s\n", "transport",
            reply->platform_supported ? "QNX IPC v2 (read-only W_STATUS)" : "none (host build)");
    fprintf(out, "  %-22s %s\n", "authority",
            reply->connected ? "safety" : "safety (unavailable)");
    print_connection(out, ui, reply);
    if (!reply->connected) {
        fputs("  state                    unavailable\n", out);
        fputs("  epoch                    unavailable\n", out);
        fputs("  pose                     unavailable\n", out);
        return;
    }
    fprintf(out, "  %-22s %" PRIu64 "\n", "authority pid", reply->pid);
    fprintf(out, "  %-22s %s%s%s / %s%s%s\n", "state / reason",
            fl_ansi(ui, fl_color_for_state(reply->state_name)), reply->state_name,
            fl_ansi(ui, FL_COLOR_RESET),
            fl_ansi(ui, fl_color_for_state(reply->state_name)), reply->reason_name,
            fl_ansi(ui, FL_COLOR_RESET));
    fprintf(out, "  %-22s %" PRIu64 "\n", "epoch", reply->epoch);
    fprintf(out, "  %-22s %" PRIu64 "\n", "instance", reply->instance);
    fprintf(out, "  %-22s %" PRIu64 "\n", "session", reply->session);
    fprintf(out, "  %-22s x %.12f m   y %.12f m   heading %.12f rad\n", "pose",
            reply->x_m, reply->y_m, reply->heading_rad);
    fprintf(out, "  %-22s %" PRIu64 "\n", "expiry_ns", reply->expiry_ns);
    fprintf(out, "  %-22s %" PRIu64 "\n", "age_ns", reply->age_ns);
    fprintf(out, "  %-22s %" PRIu64 "\n", "recovery", reply->recovery);
    if (reply->hypothesis == FL_NO_SOURCE) {
        fprintf(out, "  %-22s none (%" PRIu64 ")\n", "hypothesis", reply->hypothesis);
    } else {
        fprintf(out, "  %-22s source %" PRIu64 "\n", "hypothesis", reply->hypothesis);
    }
    fprintf(out, "  %-22s %s%" PRIu64 "%s\n", "error",
            fl_ansi(ui, reply->error == 0 ? FL_COLOR_RESET : FL_COLOR_RED), reply->error,
            fl_ansi(ui, FL_COLOR_RESET));
    fprintf(out, "  %-22s %s%s (%" PRIu64 ")%s\n", "outcome",
            fl_ansi(ui, fl_color_for_outcome((unsigned)reply->outcome)),
            fl_outcome_name((unsigned long long)reply->outcome), reply->outcome,
            fl_ansi(ui, FL_COLOR_RESET));
    fprintf(out, "  %-22s epoch %" PRIu64 "   session %" PRIu64 "   command %" PRIu64 "\n",
            "last committed", reply->last_epoch, reply->last_session, reply->last_command);
    fprintf(out, "  %-22s %" PRIu64 "\n", "commit_ns", reply->commit_ns);
}

void fl_live_print_snapshot(FILE *out, const fl_ui *ui, const fl_live_reply *reply)
{
    print_header(out, ui, "snapshot");
    fprintf(out, "  %-22s %s\n", "transport",
            reply->platform_supported ? "QNX IPC v2 (read-only W_POSE)" : "none (host build)");
    fprintf(out, "  %-22s %s\n", "authority",
            reply->connected ? "motion" : "motion (unavailable)");
    print_connection(out, ui, reply);
    if (!reply->connected) {
        fputs("  state                    unavailable\n", out);
        fputs("  epoch                    unavailable\n", out);
        fputs("  pose                     unavailable\n", out);
        return;
    }
    fprintf(out, "  %-22s %" PRIu64 "\n", "peer pid", reply->pid);
    fprintf(out, "  %-22s %s%s%s / %s%s%s\n", "state / reason",
            fl_ansi(ui, fl_color_for_state(reply->state_name)), reply->state_name,
            fl_ansi(ui, FL_COLOR_RESET),
            fl_ansi(ui, fl_color_for_state(reply->state_name)), reply->reason_name,
            fl_ansi(ui, FL_COLOR_RESET));
    fprintf(out, "  %-22s %" PRIu64 "\n", "epoch", reply->epoch);
    fprintf(out, "  %-22s x %.12f m   y %.12f m   heading %.12f rad\n", "pose",
            reply->x_m, reply->y_m, reply->heading_rad);
    fprintf(out, "  %-22s epoch %" PRIu64 "   session %" PRIu64 "   command %" PRIu64 "\n",
            "last committed", reply->last_epoch, reply->last_session, reply->last_command);
    fprintf(out, "  %-22s %s%" PRIu64 "%s\n", "error",
            fl_ansi(ui, reply->error == 0 ? FL_COLOR_RESET : FL_COLOR_RED), reply->error,
            fl_ansi(ui, FL_COLOR_RESET));
    fprintf(out, "  %-22s %s%s (%" PRIu64 ")%s\n", "outcome",
            fl_ansi(ui, fl_color_for_outcome((unsigned)reply->outcome)),
            fl_outcome_name((unsigned long long)reply->outcome), reply->outcome,
            fl_ansi(ui, FL_COLOR_RESET));
}

static void emit_connection_error(fl_jw *jw, const fl_live_reply *reply)
{
    if (reply->connected) {
        fl_jw_null(jw, "connection_error");
        return;
    }
    fl_jw_begin_object(jw, "connection_error");
    fl_jw_string(jw, "kind", reply->platform_supported
                                   ? "QNX_SERVICE_UNAVAILABLE" : "QNX_IPC_UNAVAILABLE");
    if (reply->connection_errno != 0) fl_jw_u64(jw, "errno", (uint64_t)reply->connection_errno);
    else fl_jw_null(jw, "errno");
    fl_jw_string(jw, "message", reply->message[0] != '\0' ? reply->message : NULL);
    fl_jw_end_object(jw);
}

void fl_live_emit_status_json(FILE *out, const fl_live_reply *reply, bool pretty)
{
    fl_jw jw;
    fl_jw_init(&jw, out, pretty);
    fl_jw_begin_object(&jw, NULL);
    fl_jw_string(&jw, "schema", "framelock-cli-status/1");
    fl_jw_string(&jw, "command", "status");
#if defined(__QNXNTO__)
    fl_jw_string(&jw, "platform", "qnx");
#elif defined(_WIN32)
    fl_jw_string(&jw, "platform", "windows");
#else
    fl_jw_string(&jw, "platform", "host");
#endif
    fl_jw_string(&jw, "transport", reply->platform_supported ? "qnx-ipc-v2" : "none");
    fl_jw_string(&jw, "authority", "safety");
    fl_jw_bool(&jw, "read_only", true);
    fl_jw_bool(&jw, "connected", reply->connected);
    fl_jw_bool(&jw, "available", reply->connected);
    emit_connection_error(&jw, reply);
    if (!reply->connected) {
        fl_jw_null(&jw, "pid");
        fl_jw_null(&jw, "state");
        fl_jw_null(&jw, "reason");
        fl_jw_null(&jw, "allow");
        fl_jw_null(&jw, "epoch");
        fl_jw_null(&jw, "instance");
        fl_jw_null(&jw, "session");
        fl_jw_null(&jw, "pose");
        fl_jw_null(&jw, "expiry_ns");
        fl_jw_null(&jw, "age_ns");
        fl_jw_null(&jw, "recovery");
        fl_jw_null(&jw, "hypothesis");
        fl_jw_null(&jw, "hypothesis_code");
        fl_jw_null(&jw, "error");
        fl_jw_null(&jw, "outcome");
        fl_jw_null(&jw, "outcome_name");
        fl_jw_null(&jw, "commit_ns");
        fl_jw_null(&jw, "last_committed");
    } else {
        fl_jw_u64(&jw, "pid", reply->pid);
        fl_jw_string(&jw, "state", reply->state_name);
        fl_jw_string(&jw, "reason", reply->reason_name);
        fl_jw_bool(&jw, "allow", reply->allow != 0);
        fl_jw_u64(&jw, "epoch", reply->epoch);
        fl_jw_u64(&jw, "instance", reply->instance);
        fl_jw_u64(&jw, "session", reply->session);
        fl_jw_begin_object(&jw, "pose");
        fl_jw_double(&jw, "x_m", reply->x_m);
        fl_jw_double(&jw, "y_m", reply->y_m);
        fl_jw_double(&jw, "heading_rad", reply->heading_rad);
        fl_jw_end_object(&jw);
        fl_jw_u64(&jw, "expiry_ns", reply->expiry_ns);
        fl_jw_u64(&jw, "age_ns", reply->age_ns);
        fl_jw_u64(&jw, "recovery", reply->recovery);
        if (reply->hypothesis == FL_NO_SOURCE) fl_jw_null(&jw, "hypothesis");
        else fl_jw_u64(&jw, "hypothesis", reply->hypothesis);
        fl_jw_u64(&jw, "hypothesis_code", reply->hypothesis);
        fl_jw_u64(&jw, "error", reply->error);
        fl_jw_u64(&jw, "outcome", reply->outcome);
        fl_jw_string(&jw, "outcome_name", fl_outcome_name((unsigned long long)reply->outcome));
        fl_jw_u64(&jw, "commit_ns", reply->commit_ns);
        fl_jw_begin_object(&jw, "last_committed");
        fl_jw_u64(&jw, "epoch", reply->last_epoch);
        fl_jw_u64(&jw, "session", reply->last_session);
        fl_jw_u64(&jw, "command", reply->last_command);
        fl_jw_end_object(&jw);
    }
    fl_jw_end_object(&jw);
}

void fl_live_emit_snapshot_json(FILE *out, const fl_live_reply *reply, bool pretty)
{
    fl_jw jw;
    fl_jw_init(&jw, out, pretty);
    fl_jw_begin_object(&jw, NULL);
    fl_jw_string(&jw, "schema", "framelock-cli-snapshot/1");
    fl_jw_string(&jw, "command", "inspect");
    fl_jw_string(&jw, "mode", "snapshot");
#if defined(__QNXNTO__)
    fl_jw_string(&jw, "platform", "qnx");
#elif defined(_WIN32)
    fl_jw_string(&jw, "platform", "windows");
#else
    fl_jw_string(&jw, "platform", "host");
#endif
    fl_jw_string(&jw, "transport", reply->platform_supported ? "qnx-ipc-v2" : "none");
    fl_jw_string(&jw, "authority", "motion");
    fl_jw_bool(&jw, "read_only", true);
    fl_jw_bool(&jw, "connected", reply->connected);
    fl_jw_bool(&jw, "available", reply->connected);
    emit_connection_error(&jw, reply);
    if (!reply->connected) {
        fl_jw_null(&jw, "pid");
        fl_jw_null(&jw, "state");
        fl_jw_null(&jw, "reason");
        fl_jw_null(&jw, "epoch");
        fl_jw_null(&jw, "pose");
        fl_jw_null(&jw, "last_committed");
        fl_jw_null(&jw, "error");
        fl_jw_null(&jw, "outcome");
        fl_jw_null(&jw, "outcome_name");
    } else {
        fl_jw_u64(&jw, "pid", reply->pid);
        fl_jw_string(&jw, "state", reply->state_name);
        fl_jw_string(&jw, "reason", reply->reason_name);
        fl_jw_u64(&jw, "epoch", reply->epoch);
        fl_jw_begin_object(&jw, "pose");
        fl_jw_double(&jw, "x_m", reply->x_m);
        fl_jw_double(&jw, "y_m", reply->y_m);
        fl_jw_double(&jw, "heading_rad", reply->heading_rad);
        fl_jw_end_object(&jw);
        fl_jw_begin_object(&jw, "last_committed");
        fl_jw_u64(&jw, "epoch", reply->last_epoch);
        fl_jw_u64(&jw, "session", reply->last_session);
        fl_jw_u64(&jw, "command", reply->last_command);
        fl_jw_end_object(&jw);
        fl_jw_u64(&jw, "error", reply->error);
        fl_jw_u64(&jw, "outcome", reply->outcome);
        fl_jw_string(&jw, "outcome_name", fl_outcome_name((unsigned long long)reply->outcome));
    }
    fl_jw_end_object(&jw);
}
