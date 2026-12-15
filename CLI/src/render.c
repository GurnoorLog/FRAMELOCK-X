#include "fl_render.h"
#include "fl.h"
#include "fl_json.h"
#include "verifier.h"

#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <io.h>
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

/* ------------------------------------------------------------------ */
/* UI state and color                                                  */
/* ------------------------------------------------------------------ */

bool fl_stdout_is_tty(void)
{
#if defined(_WIN32)
    return _isatty(_fileno(stdout)) != 0;
#else
    return isatty(fileno(stdout)) != 0;
#endif
}

int fl_terminal_width(void)
{
    const char *columns = getenv("COLUMNS");
    if (columns != NULL && columns[0] != '\0') {
        char *end = NULL;
        errno = 0;
        const long value = strtol(columns, &end, 10);
        if (errno == 0 && end != columns && *end == '\0' && value >= 40 && value <= 400) {
            return (int)value;
        }
    }
#if defined(_WIN32)
    const HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (handle != INVALID_HANDLE_VALUE && GetConsoleScreenBufferInfo(handle, &info)) {
        const int width = (int)(info.srWindow.Right - info.srWindow.Left + 1);
        if (width >= 40) return width;
    }
#else
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col >= 40) return (int)ws.ws_col;
#endif
    return 120;
}

void fl_ui_init(fl_ui *ui, bool no_color, bool json)
{
    ui->json = json;
    ui->width = fl_terminal_width();
    const char *no_color_env = getenv("NO_COLOR");
    const bool env_disables = no_color_env != NULL && no_color_env[0] != '\0';
    ui->color = !no_color && !json && !env_disables && fl_stdout_is_tty();
#if defined(_WIN32)
    if (ui->color) {
        const HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if (handle != INVALID_HANDLE_VALUE && GetConsoleMode(handle, &mode)) {
            (void)SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
#endif
}

const char *fl_ansi(const fl_ui *ui, fl_color color)
{
    if (ui == NULL || !ui->color) return "";
    switch (color) {
    case FL_COLOR_RESET: return "\x1b[0m";
    case FL_COLOR_GREEN: return "\x1b[32m";
    case FL_COLOR_AMBER: return "\x1b[33m";
    case FL_COLOR_RED: return "\x1b[31m";
    case FL_COLOR_DIM: return "\x1b[2m";
    case FL_COLOR_BOLD: return "\x1b[1m";
    default: return "";
    }
}

fl_color fl_color_for_state(const char *state)
{
    if (state == NULL) return FL_COLOR_DIM;
    if (strcmp(state, "VERIFIED") == 0) return FL_COLOR_GREEN;
    if (strcmp(state, "INIT") == 0) return FL_COLOR_DIM;
    if (strcmp(state, "REVALIDATING") == 0) return FL_COLOR_AMBER;
    if (strncmp(state, "HOLD", 4) == 0) return FL_COLOR_AMBER;
    return FL_COLOR_RESET;
}

static fl_color color_for_reason(const char *reason)
{
    if (reason == NULL) return FL_COLOR_DIM;
    if (strcmp(reason, "AGREEMENT") == 0 || strcmp(reason, "CONSUMED") == 0 ||
        strcmp(reason, "RECOVERED") == 0 || strcmp(reason, "GRANTED") == 0) {
        return FL_COLOR_GREEN;
    }
    if (strstr(reason, "AMBIGUOUS") != NULL || strstr(reason, "RECOVERY") != NULL ||
        strstr(reason, "STALE") != NULL || strstr(reason, "MISSING") != NULL ||
        strncmp(reason, "WITNESS_", 8) == 0 || strcmp(reason, "EXPIRED") == 0 ||
        strcmp(reason, "OUTLIER_HYPOTHESIS") == 0) {
        return FL_COLOR_AMBER;
    }
    return FL_COLOR_RESET;
}

fl_color fl_color_for_outcome(unsigned outcome)
{
    if (outcome == 0) return FL_COLOR_RESET;
    if (outcome <= 2) return FL_COLOR_AMBER;
    return FL_COLOR_RED;
}

const char *fl_outcome_name(unsigned long long outcome)
{
    switch (outcome) {
    case 0: return "KNOWN";
    case 1: return "UNAVAILABLE";
    case 2: return "UNKNOWN";
    default: return "INVALID";
    }
}

/* ------------------------------------------------------------------ */
/* JSON DOM helpers                                                    */
/* ------------------------------------------------------------------ */

bool fl_json_u64(const fl_json *object, const char *key, uint64_t *out)
{
    return fl_json_uint(fl_json_obj_get(object, key), out);
}

bool fl_json_num(const fl_json *object, const char *key, double *out)
{
    return fl_json_number(fl_json_obj_get(object, key), out);
}

const char *fl_json_str(const fl_json *object, const char *key)
{
    return fl_json_string(fl_json_obj_get(object, key));
}

void fl_json_emit_dom(fl_jw *jw, const fl_json *value, const char *key)
{
    switch (fl_json_typeof(value)) {
    case FL_JSON_NULL:
        fl_jw_null(jw, key);
        break;
    case FL_JSON_BOOL: {
        bool flag = false;
        (void)fl_json_bool(value, &flag);
        fl_jw_bool(jw, key, flag);
        break;
    }
    case FL_JSON_NUMBER: {
        uint64_t u = 0;
        double d = 0;
        if (fl_json_uint(value, &u)) fl_jw_u64(jw, key, u);
        else if (fl_json_number(value, &d)) fl_jw_double(jw, key, d);
        else fl_jw_null(jw, key);
        break;
    }
    case FL_JSON_STRING:
        fl_jw_string(jw, key, fl_json_string(value));
        break;
    case FL_JSON_ARRAY:
        fl_jw_begin_array(jw, key);
        for (size_t i = 0; i < fl_json_array_size(value); ++i) {
            fl_json_emit_dom(jw, fl_json_array_get(value, i), NULL);
        }
        fl_jw_end_array(jw);
        break;
    case FL_JSON_OBJECT:
        fl_jw_begin_object(jw, key);
        for (size_t i = 0; i < fl_json_object_size(value); ++i) {
            fl_json_emit_dom(jw, fl_json_object_value(value, i),
                             fl_json_object_key(value, i));
        }
        fl_jw_end_object(jw);
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Small text helpers                                                  */
/* ------------------------------------------------------------------ */

static void header(FILE *out, const fl_ui *ui, const char *title)
{
    fputs(fl_ansi(ui, FL_COLOR_BOLD), out);
    fputs("FRAMELOCK-X", out);
    fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    fputs("  ", out);
    fputs(title, out);
    fputc('\n', out);
}

static void section(FILE *out, const fl_ui *ui, const char *name)
{
    fputc('\n', out);
    fputs(fl_ansi(ui, FL_COLOR_BOLD), out);
    fputs(name, out);
    fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    fputc('\n', out);
}

static void kv_text(FILE *out, const char *label, const char *value)
{
    fprintf(out, "  %-24s %s\n", label, value == NULL ? "unavailable" : value);
}

static void kv_fmt(FILE *out, const char *label, const char *fmt, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof buffer, fmt, args);
    va_end(args);
    kv_text(out, label, buffer);
}

static void kv_state(FILE *out, const fl_ui *ui, const char *label, const char *state,
                     const char *reason)
{
    fprintf(out, "  %-24s ", label);
    if (state == NULL) {
        fputs(fl_ansi(ui, FL_COLOR_DIM), out);
        fputs("none recorded", out);
        fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    } else {
        fputs(fl_ansi(ui, fl_color_for_state(state)), out);
        fputs(state, out);
        fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    }
    if (reason != NULL) {
        fputs(" / ", out);
        fputs(fl_ansi(ui, color_for_reason(reason)), out);
        fputs(reason, out);
        fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    }
    fputc('\n', out);
}

static void kv_outcome(FILE *out, const fl_ui *ui, const char *label, uint64_t outcome)
{
    char buffer[64];
    snprintf(buffer, sizeof buffer, "%s (%" PRIu64 ")", fl_outcome_name(outcome), outcome);
    fprintf(out, "  %-24s %s%s%s\n", label, fl_ansi(ui, fl_color_for_outcome((unsigned)outcome)),
            buffer, fl_ansi(ui, FL_COLOR_RESET));
}

static void kv_error(FILE *out, const fl_ui *ui, const char *label, uint64_t error)
{
    const fl_color color = error == 0 ? FL_COLOR_RESET : FL_COLOR_RED;
    fprintf(out, "  %-24s %s%" PRIu64 "%s\n", label, fl_ansi(ui, color), error,
            fl_ansi(ui, FL_COLOR_RESET));
}

static void kv_present_u64(FILE *out, const fl_json *object, const char *key,
                           const char *label)
{
    uint64_t value = 0;
    if (fl_json_u64(object, key, &value)) kv_fmt(out, label, "%" PRIu64, value);
    else kv_text(out, label, "unavailable");
}

static void print_triplet(FILE *out, const fl_json *array, const char *label)
{
    fprintf(out, "    %-18s", label);
    if (array == NULL || fl_json_typeof(array) != FL_JSON_ARRAY ||
        fl_json_array_size(array) != 3) {
        fputs("unavailable\n", out);
        return;
    }
    const char *names[3] = {"x", "y", "heading"};
    const char *units[3] = {"m", "m", "rad"};
    for (size_t i = 0; i < 3; ++i) {
        const fl_json *item = fl_json_array_get(array, i);
        double value = 0;
        if (fl_json_number(item, &value)) {
            fprintf(out, "%s %s %.12f %s", i == 0 ? "" : "   ", names[i], value, units[i]);
        } else {
            fprintf(out, "%s %s unavailable", i == 0 ? "" : "   ", names[i]);
        }
    }
    fputc('\n', out);
}

static void left_cell(FILE *out, const fl_ui *ui, const char *text, int width,
                      fl_color color)
{
    const size_t len = strlen(text);
    if (color != FL_COLOR_RESET) {
        fputs(fl_ansi(ui, color), out);
        fputs(text, out);
        fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    } else {
        fputs(text, out);
    }
    for (size_t i = len; i < (size_t)width; ++i) fputc(' ', out);
}

static void right_cell(FILE *out, const fl_ui *ui, const char *text, int width,
                       fl_color color)
{
    const size_t len = strlen(text);
    for (size_t i = len; i < (size_t)width; ++i) fputc(' ', out);
    if (color != FL_COLOR_RESET) {
        fputs(fl_ansi(ui, color), out);
        fputs(text, out);
        fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    } else {
        fputs(text, out);
    }
}

static int digits_for(size_t count)
{
    int digits = 1;
    size_t value = count == 0 ? 0 : count - 1;
    while (value >= 10) {
        value /= 10;
        digits++;
    }
    return digits < 3 ? 3 : digits;
}

static void combined_state_reason(const fl_json *object, const char *state_key,
                                  const char *reason_key, char *buffer, size_t size)
{
    const char *state = fl_json_str(object, state_key);
    const char *reason = fl_json_str(object, reason_key);
    if (state != NULL && reason != NULL) snprintf(buffer, size, "%s/%s", state, reason);
    else if (state != NULL) snprintf(buffer, size, "%s", state);
    else if (reason != NULL) snprintf(buffer, size, "%s", reason);
    else snprintf(buffer, size, "-");
}

static const char *motion_category(const fl_json *frame, const fl_json *result,
                                   const fl_json *motion, bool *has_applied,
                                   uint64_t *applied_out)
{
    bool applied_present = false;
    uint64_t applied = 0;
    if (motion != NULL) applied_present = fl_json_u64(motion, "applied", &applied);
    if (has_applied != NULL) *has_applied = applied_present;
    if (applied_out != NULL) *applied_out = applied;
    uint64_t outcome = 0;
    const bool has_outcome = result != NULL && fl_json_u64(result, "outcome", &outcome);
    if (has_outcome && outcome == 2) return "unknown";
    if (has_outcome && outcome == 1) return "unavailable";
    if (applied_present) return applied == 1 ? "committed" : "not committed";
    (void)frame;
    return "no transaction";
}

static fl_color motion_category_color(const char *category)
{
    if (strcmp(category, "committed") == 0) return FL_COLOR_GREEN;
    if (strcmp(category, "no transaction") == 0) return FL_COLOR_DIM;
    if (strcmp(category, "unknown") == 0 || strcmp(category, "unavailable") == 0) {
        return FL_COLOR_AMBER;
    }
    return FL_COLOR_AMBER;
}

/* ------------------------------------------------------------------ */
/* Workbench frame rendering                                           */
/* ------------------------------------------------------------------ */

static void print_workbench_header(FILE *out, const fl_ui *ui, const fl_recording *rec,
                                   const char *path, size_t index, bool summary)
{
    header(out, ui, summary ? "recording replay" : "event inspection");
    kv_text(out, "file", path);
    char format[96];
    if (rec->schema_mixed) {
        snprintf(format, sizeof format, "workbench_frame (schemas 1 and 2 mixed)  events: %zu",
                 rec->count);
    } else {
        snprintf(format, sizeof format, "workbench_frame (schema %d)  events: %zu", rec->schema,
                 rec->count);
    }
    kv_text(out, "format", format);
    if (rec->skipped > 0) {
        kv_fmt(out, "note", "%zu harness summary line%s skipped (no workbench frame)",
               rec->skipped, rec->skipped == 1 ? "" : "s");
    }
    if (!summary) {
        kv_fmt(out, "event index", "%zu", index);
        const char *case_name = fl_recording_case(rec, index);
        if (case_name != NULL) kv_text(out, "case", case_name);
    }
    kv_text(out, "scope", "recorded data; offline inspection (no live service contacted)");
}

static void print_witness(FILE *out, const fl_ui *ui, const fl_json *witness)
{
    if (witness == NULL || fl_json_typeof(witness) != FL_JSON_OBJECT) return;
    section(out, ui, "INDEPENDENT WITNESS (recorded)");
    const char *reason = fl_json_str(witness, "reason");
    if (reason != NULL) {
        fl_color color = color_for_reason(reason);
        fprintf(out, "  %-24s %s%s%s\n", "reason", fl_ansi(ui, color), reason,
                fl_ansi(ui, FL_COLOR_RESET));
    }
    bool seen = false, compared = false;
    if (fl_json_bool(fl_json_obj_get(witness, "seen"), &seen)) {
        kv_text(out, "seen", seen ? "yes" : "no");
    }
    if (fl_json_bool(fl_json_obj_get(witness, "compared"), &compared)) {
        kv_text(out, "compared", compared ? "yes" : "no");
    }
    kv_present_u64(out, witness, "age_ns", "age_ns");
    kv_present_u64(out, witness, "calibration", "calibration");
    double sigma = 0, limit = 0;
    if (fl_json_num(witness, "sigma_m", &sigma)) kv_fmt(out, "sigma_m", "%.9f m", sigma);
    if (fl_json_num(witness, "limit_m", &limit)) kv_fmt(out, "limit_m", "%.9f m", limit);
    const fl_json *expected = fl_json_obj_get(witness, "expected_m");
    const fl_json *measured = fl_json_obj_get(witness, "measured_m");
    if (expected != NULL && measured != NULL &&
        fl_json_typeof(expected) == FL_JSON_ARRAY && fl_json_typeof(measured) == FL_JSON_ARRAY) {
        const size_t count = fl_json_array_size(expected) < fl_json_array_size(measured)
                                 ? fl_json_array_size(expected)
                                 : fl_json_array_size(measured);
        for (size_t i = 0; i < count; ++i) {
            double e = 0, m = 0;
            const bool has_e = fl_json_number(fl_json_array_get(expected, i), &e);
            const bool has_m = fl_json_number(fl_json_array_get(measured, i), &m);
            if (has_e && has_m) {
                kv_fmt(out, "range", "landmark %zu  expected %.9f m  measured %.9f m  delta %+.9f m",
                       i, e, m, m - e);
            }
        }
    }
}

static void print_workbench_detail(FILE *out, const fl_ui *ui, const fl_recording *rec,
                                   const char *path, size_t index)
{
    const fl_json *frame = fl_recording_record(rec, index);
    const fl_json *result = fl_json_obj_get(frame, "result");
    const fl_json *decision = fl_json_obj_get(frame, "decision");
    const fl_json *motion = fl_json_obj_get(frame, "motion");
    const fl_json *observations = fl_json_obj_get(frame, "observations");
    const fl_json *derived = fl_json_obj_get(frame, "derived_limits");

    print_workbench_header(out, ui, rec, path, index, false);

    section(out, ui, "EVENT");
    kv_text(out, "action", fl_json_str(frame, "action"));
    kv_present_u64(out, frame, "time_ns", "time_ns");
    print_triplet(out, fl_json_obj_get(frame, "registration"), "registration (m/rad)");
    const fl_json *planned = fl_json_obj_get(frame, "planned");
    if (planned == NULL || fl_json_typeof(planned) == FL_JSON_NULL) {
        kv_text(out, "planned (m/rad)", "none recorded");
    } else {
        print_triplet(out, planned, "planned (m/rad)");
    }

    section(out, ui, "AUTHORITY RESULT (recorded QNX CLI reply)");
    uint64_t result_error = 0, result_outcome = 0, motion_applied = 0;
    bool has_applied = false;
    (void)fl_json_u64(result, "error", &result_error);
    (void)fl_json_u64(result, "outcome", &result_outcome);
    if (motion != NULL) has_applied = fl_json_u64(motion, "applied", &motion_applied);
    kv_state(out, ui, "state / reason", fl_json_str(result, "state"),
             fl_json_str(result, "reason"));
    uint64_t allow = 0;
    if (fl_json_u64(result, "allow", &allow)) {
        kv_fmt(out, "allow", "%s (%" PRIu64 ")", allow ? "yes" : "no", allow);
    }
    kv_present_u64(out, result, "epoch", "epoch");
    kv_present_u64(out, result, "instance", "instance");
    kv_present_u64(out, result, "session", "session");
    kv_present_u64(out, result, "command", "command id");
    kv_present_u64(out, result, "command_epoch", "command epoch");
    kv_present_u64(out, result, "expiry_ns", "expiry_ns");
    kv_present_u64(out, result, "age_ns", "age_ns");
    kv_present_u64(out, result, "recovery", "recovery");
    kv_error(out, ui, "error", result_error);
    kv_outcome(out, ui, "transaction outcome", result_outcome);
    uint64_t last_epoch = 0, last_session = 0, last_command = 0;
    const bool has_last = fl_json_u64(result, "last_epoch", &last_epoch);
    if (has_last) {
        (void)fl_json_u64(result, "last_session", &last_session);
        (void)fl_json_u64(result, "last_command", &last_command);
        kv_fmt(out, "last committed", "epoch %" PRIu64 "  session %" PRIu64
               "  command %" PRIu64, last_epoch, last_session, last_command);
    }
    double x = 0, y = 0, heading = 0;
    if (fl_json_num(result, "x_m", &x) && fl_json_num(result, "y_m", &y) &&
        fl_json_num(result, "heading_rad", &heading)) {
        kv_fmt(out, "pose", "x %.12f m  y %.12f m  heading %.12f rad", x, y, heading);
    }

    section(out, ui, "OBSERVATION DECISION (recorded QNX safety reply)");
    const char *decision_state = fl_json_str(decision, "state");
    if (decision_state == NULL) {
        fputs(fl_ansi(ui, FL_COLOR_DIM), out);
        fputs("  none recorded for this event\n", out);
        fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    } else {
        kv_state(out, ui, "state / reason", decision_state, fl_json_str(decision, "reason"));
        uint64_t decision_allow = 0;
        if (fl_json_u64(decision, "allow", &decision_allow)) {
            kv_fmt(out, "allow", "%s (%" PRIu64 ")", decision_allow ? "yes" : "no",
                   decision_allow);
        }
        kv_present_u64(out, decision, "epoch", "epoch");
        kv_present_u64(out, decision, "instance", "instance");
        kv_present_u64(out, decision, "now_ns", "now_ns");
        kv_present_u64(out, decision, "expiry_ns", "expiry_ns");
        kv_present_u64(out, decision, "age_ns", "age_ns");
        kv_present_u64(out, decision, "recovery", "recovery");
        uint64_t hypothesis = 0;
        if (fl_json_u64(decision, "hypothesis", &hypothesis)) {
            if (hypothesis == FL_NO_SOURCE) kv_fmt(out, "hypothesis", "none (%" PRIu64 ")", hypothesis);
            else kv_fmt(out, "hypothesis", "source %" PRIu64, hypothesis);
        }
        kv_present_u64(out, decision, "commit_ns", "commit_ns");
        if (fl_json_num(decision, "x_m", &x) && fl_json_num(decision, "y_m", &y) &&
            fl_json_num(decision, "heading_rad", &heading)) {
            kv_fmt(out, "decision pose", "x %.12f m  y %.12f m  heading %.12f rad", x, y, heading);
        }
        const struct {
            const char *name;
            const char *distance_key;
            const char *limit_key;
            const char *derived_key;
        } pairs[] = {
            {"ab", "ab_m", "ab_limit_m", NULL},
            {"ac", "ac_m", "ab_limit_m", "ac_m"},
            {"bc", "bc_m", "ab_limit_m", "bc_m"}
        };
        bool used_derived = false;
        for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; ++i) {
            double distance = 0, limit = 0;
            const bool has_distance = fl_json_num(decision, pairs[i].distance_key, &distance);
            bool has_limit = false;
            const char *limit_note = "";
            if (pairs[i].derived_key == NULL) {
                has_limit = fl_json_num(decision, pairs[i].limit_key, &limit);
            } else if (derived != NULL && fl_json_num(derived, pairs[i].derived_key, &limit)) {
                has_limit = true;
                limit_note = " (recorded derived_limits)";
                used_derived = true;
            }
            if (!has_distance && !has_limit) continue;
            char distance_text[80], limit_text[80];
            if (has_distance) {
                snprintf(distance_text, sizeof distance_text, "%.9f m (%.6f mm)", distance,
                         distance * 1000.0);
            } else {
                snprintf(distance_text, sizeof distance_text, "unavailable");
            }
            if (has_limit) {
                snprintf(limit_text, sizeof limit_text, "%.9f m (%.6f mm)", limit,
                         limit * 1000.0);
            } else {
                snprintf(limit_text, sizeof limit_text, "unavailable");
            }
            fputs("  pair ", out);
            fputs(pairs[i].name, out);
            fprintf(out, "  distance %-32s  limit %-32s  ", distance_text, limit_text);
            if (has_distance && has_limit) {
                const bool exceeds = distance > limit;
                fputs(fl_ansi(ui, exceeds ? FL_COLOR_AMBER : FL_COLOR_GREEN), out);
                fputs(exceeds ? "EXCEEDS" : "WITHIN", out);
                fputs(fl_ansi(ui, FL_COLOR_RESET), out);
            } else {
                fputs(fl_ansi(ui, FL_COLOR_DIM), out);
                fputs("incomplete", out);
                fputs(fl_ansi(ui, FL_COLOR_RESET), out);
            }
            if (limit_note[0] != '\0') {
                fputs("  (limit from recorded derived_limits)", out);
            }
            fputc('\n', out);
        }
        if (used_derived) {
            kv_text(out, "pair limits", "ac/bc limits taken from recorded derived_limits");
        }
        const fl_json *witness = fl_json_obj_get(decision, "witness");
        if (witness != NULL) print_witness(out, ui, witness);
    }

    section(out, ui, "OBSERVATIONS (recorded capture)");
    if (observations == NULL || fl_json_typeof(observations) != FL_JSON_ARRAY ||
        fl_json_array_size(observations) == 0) {
        fputs("  none recorded\n", out);
    } else {
        for (size_t i = 0; i < fl_json_array_size(observations); ++i) {
            const fl_json *obs = fl_json_array_get(observations, i);
            uint64_t source = 0, capture_ns = 0, valid = 0;
            double age = 0, sigma_m = 0, sigma_rad = 0;
            const bool has_age = fl_json_num(obs, "age_ms", &age);
            (void)fl_json_u64(obs, "source", &source);
            (void)fl_json_u64(obs, "capture_ns", &capture_ns);
            (void)fl_json_u64(obs, "valid", &valid);
            (void)fl_json_num(obs, "sigma_m", &sigma_m);
            (void)fl_json_num(obs, "sigma_rad", &sigma_rad);
            if (has_age) {
                fprintf(out, "  source %" PRIu64 "  capture_ns %" PRIu64
                        "  age_ms %.6f  valid %" PRIu64 "  sigma %.6f m / %.6f rad\n",
                        source, capture_ns, age, valid, sigma_m, sigma_rad);
            } else {
                fprintf(out, "  source %" PRIu64 "  capture_ns %" PRIu64
                        "  age_ms unavailable  valid %" PRIu64 "  sigma %.6f m / %.6f rad\n",
                        source, capture_ns, valid, sigma_m, sigma_rad);
            }
            print_triplet(out, fl_json_obj_get(obs, "pose"), "pose (m/rad)");
            const fl_json *world = fl_json_obj_get(obs, "world");
            if (world == NULL || fl_json_typeof(world) == FL_JSON_NULL) {
                kv_text(out, "world (m/rad)", "unavailable");
            } else {
                print_triplet(out, world, "world (m/rad)");
            }
        }
    }

    section(out, ui, "MOTION TRANSACTION (recorded motion client)");
    if (motion == NULL || fl_json_object_size(motion) == 0) {
        fputs(fl_ansi(ui, FL_COLOR_DIM), out);
        fputs("  none recorded\n", out);
        fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    } else {
        kv_present_u64(out, motion, "tick", "tick");
        kv_present_u64(out, motion, "mode", "mode");
        kv_present_u64(out, motion, "command", "command id");
        kv_present_u64(out, motion, "command_epoch", "command epoch");
        kv_present_u64(out, motion, "command_session", "command session");
        uint64_t motion_error = 0;
        (void)fl_json_u64(motion, "error", &motion_error);
        kv_state(out, ui, "state / reason", fl_json_str(motion, "state"),
                 fl_json_str(motion, "reason"));
        kv_fmt(out, "applied", "%s (%" PRIu64 ")", motion_applied ? "yes" : "no", motion_applied);
        kv_error(out, ui, "error", motion_error);
        kv_present_u64(out, motion, "check_ns", "check_ns");
        kv_present_u64(out, motion, "expiry_ns", "expiry_ns");
        double dx = 0, dy = 0, dtheta = 0;
        if (fl_json_num(motion, "dx_m", &dx) && fl_json_num(motion, "dy_m", &dy) &&
            fl_json_num(motion, "dtheta_rad", &dtheta)) {
            kv_fmt(out, "delta", "dx %.12f m  dy %.12f m  dtheta %.12f rad", dx, dy, dtheta);
        }
        if (fl_json_num(motion, "x_m", &x) && fl_json_num(motion, "y_m", &y) &&
            fl_json_num(motion, "heading_rad", &heading)) {
            kv_fmt(out, "reported pose", "x %.12f m  y %.12f m  heading %.12f rad", x, y, heading);
        }
    }

    section(out, ui, "TRANSACTION OUTCOME");
    if (result_outcome == 2) {
        fprintf(out, "  %sUNKNOWN%s - no confirmed commit; reconcile with the authority snapshot.\n",
                fl_ansi(ui, FL_COLOR_AMBER), fl_ansi(ui, FL_COLOR_RESET));
    } else if (result_outcome == 1) {
        fprintf(out, "  %sUNAVAILABLE%s - transport/service error %" PRIu64
                "; no commit is confirmed by this record.\n",
                fl_ansi(ui, FL_COLOR_AMBER), fl_ansi(ui, FL_COLOR_RESET), result_error);
    } else if (has_applied) {
        if (motion_applied == 1) {
            fprintf(out, "  %sCOMMITTED%s - motion applied (recorded result allow=%" PRIu64 ").\n",
                    fl_ansi(ui, FL_COLOR_GREEN), fl_ansi(ui, FL_COLOR_RESET), allow);
        } else {
            fprintf(out, "  %sNOT COMMITTED%s - proposal rejected or held; pose unchanged.\n",
                    fl_ansi(ui, FL_COLOR_AMBER), fl_ansi(ui, FL_COLOR_RESET));
        }
    } else {
        fprintf(out, "  %sNO MOTION TRANSACTION RECORDED%s\n",
                fl_ansi(ui, FL_COLOR_DIM), fl_ansi(ui, FL_COLOR_RESET));
    }
}

/* ------------------------------------------------------------------ */
/* Workbench summary table                                             */
/* ------------------------------------------------------------------ */

static void print_workbench_summary(FILE *out, const fl_ui *ui, const fl_recording *rec,
                                    const char *path)
{
    print_workbench_header(out, ui, rec, path, 0, true);
    fputc('\n', out);

    int w_index = digits_for(rec->count);
    int w_action = (int)strlen("ACTION");
    int w_result = (int)strlen("RESULT STATE/REASON");
    int w_decision = (int)strlen("DECISION STATE/REASON");
    int w_sep = (int)strlen("SEP_MM");
    int w_limit = (int)strlen("LIMIT_MM");
    int w_motion = (int)strlen("MOTION");

    for (size_t i = 0; i < rec->count; ++i) {
        const fl_json *frame = fl_recording_record(rec, i);
        const char *action = fl_json_str(frame, "action");
        if (action != NULL && (int)strlen(action) > w_action) w_action = (int)strlen(action);
        const fl_json *result = fl_json_obj_get(frame, "result");
        const fl_json *decision = fl_json_obj_get(frame, "decision");
        const fl_json *motion = fl_json_obj_get(frame, "motion");
        char buffer[256];
        combined_state_reason(result, "state", "reason", buffer, sizeof buffer);
        if ((int)strlen(buffer) > w_result) w_result = (int)strlen(buffer);
        combined_state_reason(decision, "state", "reason", buffer, sizeof buffer);
        if ((int)strlen(buffer) > w_decision) w_decision = (int)strlen(buffer);
        double value = 0;
        if (fl_json_num(decision, "ab_m", &value)) {
            snprintf(buffer, sizeof buffer, "%.6f", value * 1000.0);
            if ((int)strlen(buffer) > w_sep) w_sep = (int)strlen(buffer);
        }
        if (fl_json_num(decision, "ab_limit_m", &value)) {
            snprintf(buffer, sizeof buffer, "%.6f", value * 1000.0);
            if ((int)strlen(buffer) > w_limit) w_limit = (int)strlen(buffer);
        }
        const char *category = motion_category(frame, result, motion, NULL, NULL);
        if ((int)strlen(category) > w_motion) w_motion = (int)strlen(category);
    }

    const int full_width = w_index + w_action + w_result + w_decision + w_sep + w_limit +
                           w_motion + 6 * 2;
    const int base_width = w_index + w_action + w_result + w_decision + 3 * 2;
    bool show_sep = true, show_motion = true;
    if (ui->width < full_width) {
        show_sep = false;
        show_motion = ui->width >= base_width + 2 + w_motion;
    }

    fputs(fl_ansi(ui, FL_COLOR_BOLD), out);
    printf("%*s  %-*s  %-*s  %-*s", w_index, "#", w_action, "ACTION", w_result,
           "RESULT STATE/REASON", w_decision, "DECISION STATE/REASON");
    if (show_sep) printf("  %*s  %*s", w_sep, "SEP_MM", w_limit, "LIMIT_MM");
    if (show_motion) printf("  %-*s", w_motion, "MOTION");
    fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    fputc('\n', out);

    for (size_t i = 0; i < rec->count; ++i) {
        const fl_json *frame = fl_recording_record(rec, i);
        const fl_json *result = fl_json_obj_get(frame, "result");
        const fl_json *decision = fl_json_obj_get(frame, "decision");
        const fl_json *motion = fl_json_obj_get(frame, "motion");
        const char *action = fl_json_str(frame, "action");
        char index_text[32], result_text[256], decision_text[256], sep_text[32], limit_text[32];
        snprintf(index_text, sizeof index_text, "%zu", i);
        combined_state_reason(result, "state", "reason", result_text, sizeof result_text);
        combined_state_reason(decision, "state", "reason", decision_text, sizeof decision_text);
        uint64_t error = 0;
        (void)fl_json_u64(result, "error", &error);
        fl_color result_color = fl_color_for_state(fl_json_str(result, "state"));
        if (error != 0) result_color = FL_COLOR_RED;
        fl_color decision_color = fl_color_for_state(fl_json_str(decision, "state"));
        const char *category = motion_category(frame, result, motion, NULL, NULL);
        double value = 0;
        if (fl_json_num(decision, "ab_m", &value)) snprintf(sep_text, sizeof sep_text, "%.6f", value * 1000.0);
        else snprintf(sep_text, sizeof sep_text, "-");
        if (fl_json_num(decision, "ab_limit_m", &value)) {
            snprintf(limit_text, sizeof limit_text, "%.6f", value * 1000.0);
        } else {
            snprintf(limit_text, sizeof limit_text, "-");
        }

        right_cell(out, ui, index_text, w_index, FL_COLOR_RESET);
        fputs("  ", out);
        left_cell(out, ui, action == NULL ? "-" : action, w_action, FL_COLOR_RESET);
        fputs("  ", out);
        left_cell(out, ui, result_text, w_result, result_color);
        fputs("  ", out);
        left_cell(out, ui, decision_text, w_decision, decision_color);
        if (show_sep) {
            fputs("  ", out);
            right_cell(out, ui, sep_text, w_sep, FL_COLOR_RESET);
            fputs("  ", out);
            right_cell(out, ui, limit_text, w_limit, FL_COLOR_RESET);
        }
        if (show_motion) {
            fputs("  ", out);
            left_cell(out, ui, category, w_motion, motion_category_color(category));
        }
        fputc('\n', out);
    }
    fputc('\n', out);
    fprintf(out, "units: separation and limit in millimetres; %zu recorded events\n",
            rec->count);
}

/* ------------------------------------------------------------------ */
/* Portable replay event rendering                                     */
/* ------------------------------------------------------------------ */

static void print_replay_header(FILE *out, const fl_ui *ui, const fl_recording *rec,
                                const char *path, size_t index, bool summary)
{
    header(out, ui, summary ? "replay" : "event inspection");
    kv_text(out, "file", path);
    char format[96];
    snprintf(format, sizeof format, "replay_event  events: %zu", rec->count);
    kv_text(out, "format", format);
    if (!summary) kv_fmt(out, "event index", "%zu", index);
    kv_text(out, "scope", "portable verifier replay (offline; not a QNX authority decision)");
}

static void print_replay_detail(FILE *out, const fl_ui *ui, const fl_recording *rec,
                                const char *path, size_t index)
{
    const fl_json *event = fl_recording_record(rec, index);
    print_replay_header(out, ui, rec, path, index, false);

    section(out, ui, "REPLAY EVENT");
    kv_text(out, "event", fl_json_str(event, "event"));
    kv_present_u64(out, event, "now_ns", "now_ns");
    kv_state(out, ui, "state / reason", fl_json_str(event, "state"),
             fl_json_str(event, "reason"));
    const char *authorization = fl_json_str(event, "authorization");
    fprintf(out, "  %-24s %s%s%s\n", "verifier result (offline)",
            fl_ansi(ui, authorization != NULL && strcmp(authorization, "HOLD") == 0
                            ? FL_COLOR_AMBER : FL_COLOR_BOLD),
            authorization == NULL ? "unavailable" : authorization,
            fl_ansi(ui, FL_COLOR_RESET));
    kv_present_u64(out, event, "epoch", "epoch");
    kv_present_u64(out, event, "valid_until_ns", "valid_until_ns");
    kv_present_u64(out, event, "recovery_count", "recovery_count");
    const fl_json *hypothesis = fl_json_obj_get(event, "hypothesis");
    if (fl_json_typeof(hypothesis) == FL_JSON_NULL || hypothesis == NULL) {
        kv_text(out, "hypothesis", "none (null)");
    } else {
        uint64_t h = 0;
        if (fl_json_uint(hypothesis, &h)) kv_fmt(out, "hypothesis", "source %" PRIu64, h);
        else kv_text(out, "hypothesis", "unavailable");
    }
    const fl_json *command = fl_json_obj_get(event, "command");
    if (command == NULL || fl_json_typeof(command) == FL_JSON_NULL) {
        kv_text(out, "command", "none");
    } else {
        uint64_t id = 0, epoch = 0, session = 0;
        (void)fl_json_u64(command, "id", &id);
        (void)fl_json_u64(command, "epoch", &epoch);
        (void)fl_json_u64(command, "session", &session);
        kv_fmt(out, "command", "id %" PRIu64 "  epoch %" PRIu64 "  session %" PRIu64,
               id, epoch, session);
    }

    section(out, ui, "SOURCES");
    const fl_json *sources = fl_json_obj_get(event, "sources");
    if (fl_json_typeof(sources) != FL_JSON_ARRAY || fl_json_array_size(sources) == 0) {
        fputs("  none recorded\n", out);
    } else {
        for (size_t i = 0; i < fl_json_array_size(sources); ++i) {
            const fl_json *src = fl_json_array_get(sources, i);
            uint64_t source = 0, epoch = 0, session = 0, sequence = 0, capture = 0, receipt = 0;
            double radius_m = 0, radius_rad = 0;
            (void)fl_json_u64(src, "source", &source);
            (void)fl_json_u64(src, "epoch", &epoch);
            (void)fl_json_u64(src, "session", &session);
            (void)fl_json_u64(src, "sequence", &sequence);
            (void)fl_json_u64(src, "capture_ns", &capture);
            (void)fl_json_u64(src, "receipt_ns", &receipt);
            (void)fl_json_num(src, "radius_m", &radius_m);
            (void)fl_json_num(src, "radius_rad", &radius_rad);
            const char *reason = fl_json_str(src, "reason");
            fprintf(out, "  source %" PRIu64 "  reason %s  age_ns ", source,
                    reason == NULL ? "unavailable" : reason);
            const fl_json *age = fl_json_obj_get(src, "age_ns");
            if (fl_json_typeof(age) == FL_JSON_NULL || age == NULL) fputs("null", out);
            else {
                uint64_t age_ns = 0;
                if (fl_json_uint(age, &age_ns)) fprintf(out, "%" PRIu64, age_ns);
                else fputs("unavailable", out);
            }
            fprintf(out, "  epoch %" PRIu64 "  session %" PRIu64 "  sequence %" PRIu64 "\n",
                    epoch, session, sequence);
            fprintf(out, "           capture_ns %" PRIu64 "  receipt_ns %" PRIu64
                    "  radius %.9f m / %.9f rad\n", capture, receipt, radius_m, radius_rad);
        }
    }

    section(out, ui, "PAIRS");
    const fl_json *pairs = fl_json_obj_get(event, "pairs");
    if (fl_json_typeof(pairs) != FL_JSON_ARRAY || fl_json_array_size(pairs) == 0) {
        fputs("  none recorded\n", out);
    } else {
        for (size_t i = 0; i < fl_json_array_size(pairs); ++i) {
            const fl_json *pair = fl_json_array_get(pairs, i);
            uint64_t first = 0, second = 0;
            double distance = 0, angle = 0, tolerance_m = 0, tolerance_rad = 0;
            (void)fl_json_u64(pair, "first", &first);
            (void)fl_json_u64(pair, "second", &second);
            (void)fl_json_num(pair, "distance_m", &distance);
            (void)fl_json_num(pair, "angle_rad", &angle);
            (void)fl_json_num(pair, "tolerance_m", &tolerance_m);
            (void)fl_json_num(pair, "tolerance_rad", &tolerance_rad);
            bool agree = false;
            (void)fl_json_bool(fl_json_obj_get(pair, "agree"), &agree);
            fprintf(out, "  pair %" PRIu64 "-%" PRIu64 "  %s%s%s  distance %.9f m (%.6f mm)"
                    "  angle %.9f rad  tolerance %.9f m / %.9f rad\n",
                    first, second, fl_ansi(ui, agree ? FL_COLOR_GREEN : FL_COLOR_AMBER),
                    agree ? "AGREE" : "DISAGREE", fl_ansi(ui, FL_COLOR_RESET), distance,
                    distance * 1000.0, angle, tolerance_m, tolerance_rad);
        }
    }
    const fl_json *witness = fl_json_obj_get(event, "witness");
    if (witness != NULL) print_witness(out, ui, witness);
}

static void print_replay_summary(FILE *out, const fl_ui *ui, const fl_recording *rec,
                                 const char *path)
{
    print_replay_header(out, ui, rec, path, 0, true);
    fputc('\n', out);
    int w_index = digits_for(rec->count);
    int w_event = (int)strlen("EVENT");
    int w_now = (int)strlen("NOW_NS");
    int w_state = (int)strlen("STATE");
    int w_reason = (int)strlen("REASON");
    int w_verdict = (int)strlen("VERIFIER");
    int w_epoch = (int)strlen("EPOCH");
    int w_recov = (int)strlen("RECOV");
    for (size_t i = 0; i < rec->count; ++i) {
        const fl_json *event = fl_recording_record(rec, i);
        const char *s = NULL;
        char buffer[64];
        s = fl_json_str(event, "event");
        if (s != NULL && (int)strlen(s) > w_event) w_event = (int)strlen(s);
        s = fl_json_str(event, "state");
        if (s != NULL && (int)strlen(s) > w_state) w_state = (int)strlen(s);
        s = fl_json_str(event, "reason");
        if (s != NULL && (int)strlen(s) > w_reason) w_reason = (int)strlen(s);
        s = fl_json_str(event, "authorization");
        if (s != NULL && (int)strlen(s) > w_verdict) w_verdict = (int)strlen(s);
        uint64_t value = 0;
        if (fl_json_u64(event, "now_ns", &value)) {
            snprintf(buffer, sizeof buffer, "%" PRIu64, value);
            if ((int)strlen(buffer) > w_now) w_now = (int)strlen(buffer);
        }
        if (fl_json_u64(event, "epoch", &value)) {
            snprintf(buffer, sizeof buffer, "%" PRIu64, value);
            if ((int)strlen(buffer) > w_epoch) w_epoch = (int)strlen(buffer);
        }
        if (fl_json_u64(event, "recovery_count", &value)) {
            snprintf(buffer, sizeof buffer, "%" PRIu64, value);
            if ((int)strlen(buffer) > w_recov) w_recov = (int)strlen(buffer);
        }
    }
    const int full_width = w_index + w_event + w_now + w_state + w_reason + w_verdict +
                           w_epoch + w_recov + 7 * 2;
    const bool show_tail = ui->width >= full_width;
    const int base_width = w_index + w_event + w_now + w_state + w_reason + w_verdict + 5 * 2;
    const bool show_verdict = ui->width >= base_width;
    fputs(fl_ansi(ui, FL_COLOR_BOLD), out);
    printf("%*s  %-*s", w_index, "#", w_event, "EVENT");
    if (show_tail) printf("  %*s", w_now, "NOW_NS");
    printf("  %-*s  %-*s", w_state, "STATE", w_reason, "REASON");
    if (show_verdict) printf("  %-*s", w_verdict, "VERIFIER");
    if (show_tail) printf("  %*s  %*s", w_epoch, "EPOCH", w_recov, "RECOV");
    fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    fputc('\n', out);
    for (size_t i = 0; i < rec->count; ++i) {
        const fl_json *event = fl_recording_record(rec, i);
        char index_text[32], now_text[32], epoch_text[32], recov_text[32];
        uint64_t value = 0;
        snprintf(index_text, sizeof index_text, "%zu", i);
        if (fl_json_u64(event, "now_ns", &value)) snprintf(now_text, sizeof now_text, "%" PRIu64, value);
        else snprintf(now_text, sizeof now_text, "-");
        if (fl_json_u64(event, "epoch", &value)) snprintf(epoch_text, sizeof epoch_text, "%" PRIu64, value);
        else snprintf(epoch_text, sizeof epoch_text, "-");
        if (fl_json_u64(event, "recovery_count", &value)) snprintf(recov_text, sizeof recov_text, "%" PRIu64, value);
        else snprintf(recov_text, sizeof recov_text, "-");
        right_cell(out, ui, index_text, w_index, FL_COLOR_RESET);
        fputs("  ", out);
        left_cell(out, ui, fl_json_str(event, "event"), w_event, FL_COLOR_RESET);
        if (show_tail) {
            fputs("  ", out);
            right_cell(out, ui, now_text, w_now, FL_COLOR_RESET);
        }
        fputs("  ", out);
        left_cell(out, ui, fl_json_str(event, "state"), w_state,
                  fl_color_for_state(fl_json_str(event, "state")));
        fputs("  ", out);
        left_cell(out, ui, fl_json_str(event, "reason"), w_reason,
                  color_for_reason(fl_json_str(event, "reason")));
        if (show_verdict) {
            const char *auth = fl_json_str(event, "authorization");
            fputs("  ", out);
            left_cell(out, ui, auth == NULL ? "-" : auth, w_verdict,
                      auth != NULL && strcmp(auth, "HOLD") == 0 ? FL_COLOR_AMBER : FL_COLOR_BOLD);
        }
        if (show_tail) {
            fputs("  ", out);
            right_cell(out, ui, epoch_text, w_epoch, FL_COLOR_RESET);
            fputs("  ", out);
            right_cell(out, ui, recov_text, w_recov, FL_COLOR_RESET);
        }
        fputc('\n', out);
    }
    fputc('\n', out);
    fprintf(out, "verifier verdict column is an offline evaluator result, not QNX motion authority\n");
}

/* ------------------------------------------------------------------ */
/* Raw QNX event rendering                                             */
/* ------------------------------------------------------------------ */

static void print_inline_json(FILE *out, const fl_json *value)
{
    switch (fl_json_typeof(value)) {
    case FL_JSON_NULL: fputs("null", out); break;
    case FL_JSON_BOOL: {
        bool flag = false;
        (void)fl_json_bool(value, &flag);
        fputs(flag ? "true" : "false", out);
        break;
    }
    case FL_JSON_NUMBER: {
        uint64_t u = 0;
        double d = 0;
        if (fl_json_uint(value, &u)) fprintf(out, "%" PRIu64, u);
        else if (fl_json_number(value, &d)) fprintf(out, "%.12g", d);
        else fputs("null", out);
        break;
    }
    case FL_JSON_STRING: fputs(fl_json_string(value), out); break;
    case FL_JSON_ARRAY:
        fputc('[', out);
        for (size_t i = 0; i < fl_json_array_size(value); ++i) {
            if (i > 0) fputs(", ", out);
            print_inline_json(out, fl_json_array_get(value, i));
        }
        fputc(']', out);
        break;
    case FL_JSON_OBJECT:
        fputc('{', out);
        for (size_t i = 0; i < fl_json_object_size(value); ++i) {
            if (i > 0) fputs(", ", out);
            fputs(fl_json_object_key(value, i), out);
            fputc('=', out);
            print_inline_json(out, fl_json_object_value(value, i));
        }
        fputc('}', out);
        break;
    }
}

static void print_qnx_header(FILE *out, const fl_ui *ui, const fl_recording *rec,
                             const char *path, size_t index, bool summary)
{
    header(out, ui, summary ? "recording replay" : "event inspection");
    kv_text(out, "file", path);
    char format[96];
    snprintf(format, sizeof format, "qnx_event  events: %zu", rec->count);
    kv_text(out, "format", format);
    if (!summary) kv_fmt(out, "event index", "%zu", index);
    kv_text(out, "scope", "recorded QNX event log; offline inspection (no live service contacted)");
}

static void print_qnx_detail(FILE *out, const fl_ui *ui, const fl_recording *rec,
                             const char *path, size_t index)
{
    const fl_json *event = fl_recording_record(rec, index);
    print_qnx_header(out, ui, rec, path, index, false);
    section(out, ui, "EVENT FIELDS");
    if (fl_json_object_size(event) == 0) {
        fputs("  none recorded\n", out);
        return;
    }
    for (size_t i = 0; i < fl_json_object_size(event); ++i) {
        const char *key = fl_json_object_key(event, i);
        const fl_json *value = fl_json_object_value(event, i);
        fprintf(out, "  %-24s ", key);
        if (fl_json_typeof(value) == FL_JSON_NUMBER) {
            uint64_t u = 0;
            double d = 0;
            if (fl_json_uint(value, &u)) fprintf(out, "%" PRIu64, u);
            else if (fl_json_number(value, &d)) fprintf(out, "%.17g", d);
            else fputs("null", out);
        } else {
            print_inline_json(out, value);
        }
        fputc('\n', out);
    }
}

static void u64_text(const fl_json *object, const char *key, char *buffer, size_t size)
{
    uint64_t value = 0;
    if (fl_json_u64(object, key, &value)) snprintf(buffer, size, "%" PRIu64, value);
    else snprintf(buffer, size, "unavailable");
}

static void qnx_event_summary(const fl_json *event, char *buffer, size_t size)
{
    const char *kind = fl_json_str(event, "event");
    if (kind == NULL) kind = "(missing)";
    char a[32], b[32], c[32], d[32];
    if (strcmp(kind, "cli") == 0 || strcmp(kind, "sensor") == 0) {
        const char *action = fl_json_str(event, "action");
        const char *state = fl_json_str(event, "state");
        const char *reason = fl_json_str(event, "reason");
        u64_text(event, "allow", a, sizeof a);
        u64_text(event, "epoch", b, sizeof b);
        u64_text(event, "command", c, sizeof c);
        u64_text(event, "error", d, sizeof d);
        if (action != NULL) {
            snprintf(buffer, size, "action=%s state=%s/%s allow=%s epoch=%s command=%s error=%s",
                     action, state ? state : "unavailable", reason ? reason : "unavailable",
                     a, b, c, d);
        } else {
            snprintf(buffer, size, "state=%s/%s allow=%s epoch=%s error=%s",
                     state ? state : "unavailable", reason ? reason : "unavailable", a, b, d);
        }
    } else if (strcmp(kind, "observations") == 0) {
        const char *state = fl_json_str(event, "state");
        const char *reason = fl_json_str(event, "reason");
        double ab = 0, limit = 0;
        const bool has_ab = fl_json_num(event, "ab_m", &ab);
        const bool has_limit = fl_json_num(event, "ab_limit_m", &limit);
        u64_text(event, "epoch", a, sizeof a);
        u64_text(event, "hypothesis", b, sizeof b);
        if (has_ab && has_limit) {
            snprintf(buffer, size, "state=%s/%s epoch=%s ab=%.6f mm limit=%.6f mm hypothesis=%s",
                     state ? state : "unavailable", reason ? reason : "unavailable", a,
                     ab * 1000.0, limit * 1000.0, b);
        } else {
            snprintf(buffer, size, "state=%s/%s epoch=%s hypothesis=%s",
                     state ? state : "unavailable", reason ? reason : "unavailable", a, b);
        }
    } else if (strcmp(kind, "authorization") == 0) {
        const char *state = fl_json_str(event, "state");
        const char *reason = fl_json_str(event, "reason");
        u64_text(event, "allow", a, sizeof a);
        u64_text(event, "command", b, sizeof b);
        u64_text(event, "epoch", c, sizeof c);
        snprintf(buffer, size, "state=%s/%s allow=%s command=%s epoch=%s",
                 state ? state : "unavailable", reason ? reason : "unavailable", a, b, c);
    } else if (strcmp(kind, "motion") == 0) {
        const char *state = fl_json_str(event, "state");
        const char *reason = fl_json_str(event, "reason");
        u64_text(event, "tick", a, sizeof a);
        u64_text(event, "applied", b, sizeof b);
        u64_text(event, "error", c, sizeof c);
        snprintf(buffer, size, "tick=%s state=%s/%s applied=%s error=%s", a,
                 state ? state : "unavailable", reason ? reason : "unavailable", b, c);
    } else if (strcmp(kind, "capture") == 0) {
        const fl_json *obs = fl_json_obj_get(event, "observations");
        snprintf(buffer, size, "observations=%zu", fl_json_array_size(obs));
    } else if (strcmp(kind, "mark") == 0) {
        const char *test = fl_json_str(event, "test");
        snprintf(buffer, size, "test=%s", test ? test : "unavailable");
    } else if (strcmp(kind, "probe") == 0) {
        const char *probe = fl_json_str(event, "kind");
        const char *passed = "unavailable";
        bool flag = false;
        if (fl_json_bool(fl_json_obj_get(event, "passed"), &flag)) passed = flag ? "true" : "false";
        u64_text(event, "errno", a, sizeof a);
        snprintf(buffer, size, "kind=%s passed=%s errno=%s", probe ? probe : "unavailable",
                 passed, a);
    } else if (strcmp(kind, "start") == 0) {
        const char *role = fl_json_str(event, "role");
        u64_text(event, "pid", a, sizeof a);
        u64_text(event, "chid", b, sizeof b);
        snprintf(buffer, size, "role=%s pid=%s chid=%s", role ? role : "unavailable", a, b);
    } else if (strcmp(kind, "protocol_reject") == 0 || strcmp(kind, "role_reject") == 0) {
        u64_text(event, "pid", a, sizeof a);
        u64_text(event, "client_pid", b, sizeof b);
        u64_text(event, "type", c, sizeof c);
        const char *reason = fl_json_str(event, "reason");
        if (reason != NULL) {
            snprintf(buffer, size, "pid=%s client_pid=%s type=%s reason=%s", a, b, c, reason);
        } else {
            snprintf(buffer, size, "pid=%s client_pid=%s type=%s", a, b, c);
        }
    } else {
        snprintf(buffer, size, "(no summary for this event type)");
    }
}

static void print_qnx_summary(FILE *out, const fl_ui *ui, const fl_recording *rec,
                              const char *path)
{
    print_qnx_header(out, ui, rec, path, 0, true);
    fputc('\n', out);
    int w_index = digits_for(rec->count);
    int w_event = (int)strlen("EVENT");
    for (size_t i = 0; i < rec->count; ++i) {
        const char *kind = fl_json_str(fl_recording_record(rec, i), "event");
        if (kind != NULL && (int)strlen(kind) > w_event) w_event = (int)strlen(kind);
    }
    fputs(fl_ansi(ui, FL_COLOR_BOLD), out);
    printf("%*s  %-*s  %s\n", w_index, "#", w_event, "EVENT", "SUMMARY");
    fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    for (size_t i = 0; i < rec->count; ++i) {
        const fl_json *event = fl_recording_record(rec, i);
        const char *kind = fl_json_str(event, "event");
        char index_text[32], summary[256];
        snprintf(index_text, sizeof index_text, "%zu", i);
        qnx_event_summary(event, summary, sizeof summary);
        right_cell(out, ui, index_text, w_index, FL_COLOR_RESET);
        fputs("  ", out);
        left_cell(out, ui, kind == NULL ? "-" : kind, w_event, FL_COLOR_RESET);
        fputs("  ", out);
        fputs(summary, out);
        fputc('\n', out);
    }
}

void fl_print_recording_summary(FILE *out, const fl_ui *ui, const fl_recording *rec,
                                const char *path)
{
    if (rec->format == FL_RECORDING_WORKBENCH) {
        print_workbench_summary(out, ui, rec, path);
    } else if (rec->format == FL_RECORDING_REPLAY) {
        print_replay_summary(out, ui, rec, path);
    } else {
        print_qnx_summary(out, ui, rec, path);
    }
}

void fl_print_workbench_detail(FILE *out, const fl_ui *ui, const fl_recording *rec,
                               size_t index)
{
    print_workbench_detail(out, ui, rec, rec->path == NULL ? "" : rec->path, index);
}

void fl_print_replay_detail(FILE *out, const fl_ui *ui, const fl_recording *rec, size_t index)
{
    print_replay_detail(out, ui, rec, rec->path == NULL ? "" : rec->path, index);
}

void fl_print_qnx_detail(FILE *out, const fl_ui *ui, const fl_recording *rec, size_t index)
{
    print_qnx_detail(out, ui, rec, rec->path == NULL ? "" : rec->path, index);
}

/* ------------------------------------------------------------------ */
/* JSON emission                                                       */
/* ------------------------------------------------------------------ */

void fl_emit_record_json(fl_jw *jw, const fl_recording *rec, size_t index, const char *key)
{
    const fl_json *root = fl_recording_root(rec, index);
    const fl_json *record = fl_recording_record(rec, index);
    fl_jw_begin_object(jw, key);
    fl_jw_u64(jw, "index", (uint64_t)index);
    if (rec->format == FL_RECORDING_WORKBENCH) {
        fl_jw_string(jw, "kind", "workbench_frame");
        uint64_t schema = 0, time_ns = 0;
        (void)fl_json_u64(record, "schema", &schema);
        fl_jw_u64(jw, "schema", schema);
        fl_jw_string(jw, "action", fl_json_str(record, "action"));
        if (fl_json_u64(record, "time_ns", &time_ns)) fl_jw_u64(jw, "time_ns", time_ns);
        else fl_jw_null(jw, "time_ns");
        const char *case_name = fl_recording_case(rec, index);
        if (case_name != NULL) fl_jw_string(jw, "case", case_name);
        const char *keys[] = {"result", "decision", "motion", "observations",
                              "registration", "planned", "derived_limits", "events"};
        for (size_t i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
            const fl_json *value = fl_json_obj_get(record, keys[i]);
            if (value != NULL) fl_json_emit_dom(jw, value, keys[i]);
        }
    } else {
        fl_jw_string(jw, "kind", fl_recording_format_name(rec->format));
        (void)root;
        for (size_t i = 0; i < fl_json_object_size(record); ++i) {
            fl_json_emit_dom(jw, fl_json_object_value(record, i),
                             fl_json_object_key(record, i));
        }
    }
    fl_jw_end_object(jw);
}

void fl_emit_inspect_json(FILE *out, const fl_recording *rec, const char *path,
                          size_t index, const char *command, bool pretty)
{
    fl_jw jw;
    fl_jw_init(&jw, out, pretty);
    fl_jw_begin_object(&jw, NULL);
    fl_jw_string(&jw, "schema", "framelock-cli-event/1");
    fl_jw_string(&jw, "command", command);
    fl_jw_bool(&jw, "offline_only", true);
    fl_jw_string(&jw, "file", path);
    fl_jw_string(&jw, "format", fl_recording_format_name(rec->format));
    if (rec->format == FL_RECORDING_WORKBENCH && !rec->schema_mixed) {
        fl_jw_u64(&jw, "schema_version", (uint64_t)rec->schema);
    }
    if (rec->skipped > 0) fl_jw_u64(&jw, "skipped_source_lines", (uint64_t)rec->skipped);
    fl_jw_u64(&jw, "index", (uint64_t)index);
    fl_emit_record_json(&jw, rec, index, "event");
    fl_jw_end_object(&jw);
}

typedef struct {
    char **keys;
    size_t *counts;
    size_t len;
    size_t cap;
} counter;

static char *copy_text(const char *text)
{
    const size_t len = strlen(text);
    char *copy = malloc(len + 1);
    if (copy != NULL) memcpy(copy, text, len + 1);
    return copy;
}

static void counter_add(counter *c, const char *key, size_t amount)
{
    if (key == NULL) key = "(null)";
    for (size_t i = 0; i < c->len; ++i) {
        if (strcmp(c->keys[i], key) == 0) {
            c->counts[i] += amount;
            return;
        }
    }
    if (c->len == c->cap) {
        const size_t next = c->cap == 0 ? 8 : c->cap * 2;
        char **keys = realloc(c->keys, next * sizeof *keys);
        if (keys == NULL) return;
        c->keys = keys;
        size_t *counts = realloc(c->counts, next * sizeof *counts);
        if (counts == NULL) return;
        c->counts = counts;
        c->cap = next;
    }
    char *copy = copy_text(key);
    if (copy == NULL) return;
    c->keys[c->len] = copy;
    c->counts[c->len] = amount;
    c->len++;
}

static void counter_free(counter *c)
{
    for (size_t i = 0; i < c->len; ++i) free(c->keys[i]);
    free(c->keys);
    free(c->counts);
    memset(c, 0, sizeof *c);
}

static void counter_emit(fl_jw *jw, const char *key, const counter *c)
{
    fl_jw_begin_object(jw, key);
    for (size_t i = 0; i < c->len; ++i) {
        fl_jw_u64(jw, c->keys[i], (uint64_t)c->counts[i]);
    }
    fl_jw_end_object(jw);
}

static void build_summary_json(fl_jw *jw, const fl_recording *rec)
{
    counter first = {0}, second = {0}, third = {0}, fourth = {0}, fifth = {0}, sixth = {0};
    if (rec->format == FL_RECORDING_WORKBENCH) {
        counter_add(&sixth, "committed", 0);
        counter_add(&sixth, "not_committed", 0);
        counter_add(&sixth, "unknown", 0);
        counter_add(&sixth, "unavailable", 0);
        counter_add(&sixth, "no_transaction", 0);
        counter_add(&fifth, "KNOWN", 0);
        counter_add(&fifth, "UNAVAILABLE", 0);
        counter_add(&fifth, "UNKNOWN", 0);
        for (size_t i = 0; i < rec->count; ++i) {
            const fl_json *frame = fl_recording_record(rec, i);
            const fl_json *result = fl_json_obj_get(frame, "result");
            const fl_json *decision = fl_json_obj_get(frame, "decision");
            const fl_json *motion = fl_json_obj_get(frame, "motion");
            counter_add(&first, fl_json_str(frame, "action"), 1);
            counter_add(&second, fl_json_str(result, "state"), 1);
            counter_add(&third, fl_json_str(result, "reason"), 1);
            uint64_t outcome = 0;
            if (fl_json_u64(result, "outcome", &outcome)) {
                counter_add(&fifth, fl_outcome_name((unsigned long long)outcome), 1);
            }
            const char *category = motion_category(frame, result, motion, NULL, NULL);
            const char *category_key = strcmp(category, "committed") == 0 ? "committed"
                                        : strcmp(category, "not committed") == 0 ? "not_committed"
                                        : strcmp(category, "unknown") == 0 ? "unknown"
                                        : strcmp(category, "unavailable") == 0 ? "unavailable"
                                        : "no_transaction";
            counter_add(&sixth, category_key, 1);
            const char *dstate = fl_json_str(decision, "state");
            if (dstate != NULL) counter_add(&fourth, dstate, 1);
            else counter_add(&fourth, "none", 1);
        }
        fl_jw_begin_object(jw, "summary");
        fl_jw_u64(jw, "event_count", (uint64_t)rec->count);
        counter_emit(jw, "actions", &first);
        counter_emit(jw, "result_states", &second);
        counter_emit(jw, "result_reasons", &third);
        counter_emit(jw, "decision_states", &fourth);
        counter_emit(jw, "transaction_outcomes", &fifth);
        counter_emit(jw, "motion", &sixth);
        fl_jw_end_object(jw);
    } else if (rec->format == FL_RECORDING_REPLAY) {
        for (size_t i = 0; i < rec->count; ++i) {
            const fl_json *event = fl_recording_record(rec, i);
            counter_add(&first, fl_json_str(event, "event"), 1);
            counter_add(&second, fl_json_str(event, "state"), 1);
            counter_add(&third, fl_json_str(event, "reason"), 1);
            counter_add(&fourth, fl_json_str(event, "authorization"), 1);
        }
        fl_jw_begin_object(jw, "summary");
        fl_jw_u64(jw, "event_count", (uint64_t)rec->count);
        counter_emit(jw, "events", &first);
        counter_emit(jw, "states", &second);
        counter_emit(jw, "reasons", &third);
        counter_emit(jw, "verifier_verdicts", &fourth);
        fl_jw_end_object(jw);
    } else {
        for (size_t i = 0; i < rec->count; ++i) {
            const fl_json *event = fl_recording_record(rec, i);
            counter_add(&first, fl_json_str(event, "event"), 1);
            const char *state = fl_json_str(event, "state");
            if (state != NULL) counter_add(&second, state, 1);
            const char *reason = fl_json_str(event, "reason");
            if (reason != NULL) counter_add(&third, reason, 1);
        }
        fl_jw_begin_object(jw, "summary");
        fl_jw_u64(jw, "event_count", (uint64_t)rec->count);
        counter_emit(jw, "events", &first);
        counter_emit(jw, "states", &second);
        counter_emit(jw, "reasons", &third);
        fl_jw_end_object(jw);
    }
    counter_free(&first);
    counter_free(&second);
    counter_free(&third);
    counter_free(&fourth);
    counter_free(&fifth);
    counter_free(&sixth);
}

void fl_emit_recording_json(FILE *out, const fl_recording *rec, const char *path,
                            const char *schema_id, const char *command,
                            bool include_summary, bool pretty)
{
    fl_jw jw;
    fl_jw_init(&jw, out, pretty);
    fl_jw_begin_object(&jw, NULL);
    fl_jw_string(&jw, "schema", schema_id);
    fl_jw_string(&jw, "command", command);
    fl_jw_bool(&jw, "offline_only", true);
    fl_jw_begin_object(&jw, "source");
    fl_jw_string(&jw, "file", path);
    fl_jw_string(&jw, "format", fl_recording_format_name(rec->format));
    if (rec->format == FL_RECORDING_WORKBENCH) {
        if (rec->schema_mixed) {
            fl_jw_begin_array(&jw, "schema_versions");
            fl_jw_u64(&jw, NULL, 1);
            fl_jw_u64(&jw, NULL, 2);
            fl_jw_end_array(&jw);
        } else {
            fl_jw_u64(&jw, "schema_version", (uint64_t)rec->schema);
        }
    }
    fl_jw_u64(&jw, "event_count", (uint64_t)rec->count);
    if (rec->skipped > 0) fl_jw_u64(&jw, "skipped_source_lines", (uint64_t)rec->skipped);
    fl_jw_end_object(&jw);
    if (include_summary) build_summary_json(&jw, rec);
    fl_jw_begin_array(&jw, "events");
    for (size_t i = 0; i < rec->count; ++i) {
        fl_emit_record_json(&jw, rec, i, NULL);
    }
    fl_jw_end_array(&jw);
    fl_jw_end_object(&jw);
}
