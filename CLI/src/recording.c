#include "fl_recording.h"
#include "fl.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *copy_text(const char *text)
{
    const size_t len = strlen(text);
    char *copy = malloc(len + 1);
    if (copy != NULL) memcpy(copy, text, len + 1);
    return copy;
}

static bool fail(char *error, size_t error_size, const char *fmt, ...)
{
    if (error != NULL && error_size > 0) {
        va_list args;
        va_start(args, fmt);
        vsnprintf(error, error_size, fmt, args);
        va_end(args);
    }
    return false;
}

const char *fl_recording_format_name(fl_recording_format format)
{
    switch (format) {
    case FL_RECORDING_WORKBENCH: return "workbench_frame";
    case FL_RECORDING_REPLAY: return "replay_event";
    case FL_RECORDING_QNX_EVENTS: return "qnx_event";
    default: return "unknown";
    }
}

const fl_json *fl_recording_record(const fl_recording *recording, size_t index)
{
    if (recording == NULL || index >= recording->count) return NULL;
    return recording->records[index];
}

const fl_json *fl_recording_root(const fl_recording *recording, size_t index)
{
    if (recording == NULL || index >= recording->count) return NULL;
    return recording->lines[index];
}

const char *fl_recording_case(const fl_recording *recording, size_t index)
{
    const fl_recording *r = recording;
    if (r == NULL || index >= r->count) return NULL;
    const fl_json *root = r->lines[index];
    const fl_json *c = fl_json_obj_get(root, "case");
    return fl_json_string(c);
}

void fl_recording_free(fl_recording *recording)
{
    if (recording == NULL) return;
    for (size_t i = 0; i < recording->count; ++i) {
        fl_json_free(recording->lines[i]);
    }
    free(recording->lines);
    free(recording->records);
    free(recording->buffer);
    free(recording->path);
    memset(recording, 0, sizeof *recording);
}

static bool field_uint(const fl_json *o, const char *key, bool required, const char *path,
                       char *error, size_t error_size)
{
    const fl_json *v = fl_json_obj_get(o, key);
    if (v == NULL) {
        if (required) return fail(error, error_size, "%s.%s is missing", path, key);
        return true;
    }
    uint64_t ignored;
    if (!fl_json_uint(v, &ignored)) {
        return fail(error, error_size, "%s.%s must be an unsigned integer", path, key);
    }
    return true;
}

static bool field_num(const fl_json *o, const char *key, bool required, const char *path,
                      char *error, size_t error_size)
{
    const fl_json *v = fl_json_obj_get(o, key);
    if (v == NULL) {
        if (required) return fail(error, error_size, "%s.%s is missing", path, key);
        return true;
    }
    double ignored;
    if (!fl_json_number(v, &ignored)) {
        return fail(error, error_size, "%s.%s must be a number", path, key);
    }
    return true;
}

static bool field_str(const fl_json *o, const char *key, bool required, const char *path,
                      char *error, size_t error_size)
{
    const fl_json *v = fl_json_obj_get(o, key);
    if (v == NULL) {
        if (required) return fail(error, error_size, "%s.%s is missing", path, key);
        return true;
    }
    if (fl_json_typeof(v) != FL_JSON_STRING) {
        return fail(error, error_size, "%s.%s must be a string", path, key);
    }
    return true;
}

static bool field_bool(const fl_json *o, const char *key, bool required, const char *path,
                       char *error, size_t error_size)
{
    const fl_json *v = fl_json_obj_get(o, key);
    if (v == NULL) {
        if (required) return fail(error, error_size, "%s.%s is missing", path, key);
        return true;
    }
    if (fl_json_typeof(v) != FL_JSON_BOOL) {
        return fail(error, error_size, "%s.%s must be a boolean", path, key);
    }
    return true;
}

static bool vec3_ok(const fl_json *v)
{
    if (v == NULL || fl_json_typeof(v) != FL_JSON_ARRAY || fl_json_array_size(v) != 3) {
        return false;
    }
    for (size_t i = 0; i < 3; ++i) {
        const fl_json *item = fl_json_array_get(v, i);
        if (fl_json_typeof(item) == FL_JSON_NULL) continue;
        double ignored;
        if (!fl_json_number(item, &ignored)) return false;
    }
    return true;
}

static bool validate_observations(const fl_json *obs, const char *path, char *error,
                                  size_t error_size)
{
    if (fl_json_typeof(obs) != FL_JSON_ARRAY) {
        return fail(error, error_size, "%s must be an array", path);
    }
    const size_t n = fl_json_array_size(obs);
    for (size_t i = 0; i < n; ++i) {
        const fl_json *item = fl_json_array_get(obs, i);
        if (fl_json_typeof(item) != FL_JSON_OBJECT) {
            return fail(error, error_size, "%s[%zu] must be an object", path, i);
        }
        char p[96];
        snprintf(p, sizeof p, "%s[%zu]", path, i);
        if (!field_uint(item, "source", true, p, error, error_size) ||
            !field_uint(item, "capture_ns", true, p, error, error_size) ||
            !field_uint(item, "valid", true, p, error, error_size) ||
            !field_num(item, "sigma_m", true, p, error, error_size) ||
            !field_num(item, "sigma_rad", true, p, error, error_size) ||
            !field_num(item, "age_ms", false, p, error, error_size)) {
            return false;
        }
        const fl_json *pose = fl_json_obj_get(item, "pose");
        if (!vec3_ok(pose)) {
            return fail(error, error_size, "%s.pose must be a 3-element numeric/null array", p);
        }
        const fl_json *world = fl_json_obj_get(item, "world");
        if (world == NULL ||
            (fl_json_typeof(world) != FL_JSON_NULL && !vec3_ok(world))) {
            return fail(error, error_size, "%s.world must be null or a 3-element array", p);
        }
    }
    return true;
}

static bool validate_witness(const fl_json *w, const char *path, char *error, size_t error_size)
{
    if (fl_json_typeof(w) != FL_JSON_OBJECT) {
        return fail(error, error_size, "%s must be an object", path);
    }
    if (!field_str(w, "reason", false, path, error, error_size) ||
        !field_bool(w, "seen", false, path, error, error_size) ||
        !field_bool(w, "compared", false, path, error, error_size) ||
        !field_uint(w, "age_ns", false, path, error, error_size) ||
        !field_uint(w, "calibration", false, path, error, error_size) ||
        !field_num(w, "sigma_m", false, path, error, error_size) ||
        !field_num(w, "limit_m", false, path, error, error_size)) {
        return false;
    }
    const char *vec_keys[] = {"expected_m", "measured_m"};
    for (size_t i = 0; i < sizeof vec_keys / sizeof vec_keys[0]; ++i) {
        const fl_json *v = fl_json_obj_get(w, vec_keys[i]);
        if (v != NULL && !vec3_ok(v) && fl_json_typeof(v) != FL_JSON_NULL) {
            return fail(error, error_size, "%s.%s must be a 3-element array", path, vec_keys[i]);
        }
    }
    return true;
}

static bool validate_workbench(const fl_json *frame, int *schema_out, char *error,
                               size_t error_size)
{
    if (fl_json_typeof(frame) != FL_JSON_OBJECT) {
        return fail(error, error_size, "workbench frame must be a JSON object");
    }
    const char *event = fl_json_string(fl_json_obj_get(frame, "event"));
    if (event == NULL || strcmp(event, "workbench_frame") != 0) {
        return fail(error, error_size, "frame.event must be \"workbench_frame\"");
    }
    const fl_json *schema_value = fl_json_obj_get(frame, "schema");
    uint64_t schema = 0;
    if (!fl_json_uint(schema_value, &schema) || (schema != 1 && schema != 2)) {
        return fail(error, error_size, "frame.schema must be 1 or 2");
    }
    if (!field_str(frame, "action", true, "frame", error, error_size)) return false;
    const fl_json *time_value = fl_json_obj_get(frame, "time_ns");
    if (time_value == NULL) return fail(error, error_size, "frame.time_ns is missing");
    if (fl_json_typeof(time_value) != FL_JSON_NULL) {
        uint64_t ignored = 0;
        if (!fl_json_uint(time_value, &ignored)) {
            return fail(error, error_size, "frame.time_ns must be null or an unsigned integer");
        }
    }
    const fl_json *result = fl_json_obj_get(frame, "result");
    if (fl_json_typeof(result) != FL_JSON_OBJECT) {
        return fail(error, error_size, "frame.result must be an object");
    }
    if (!field_str(result, "state", true, "result", error, error_size) ||
        !field_str(result, "reason", true, "result", error, error_size) ||
        !field_uint(result, "allow", true, "result", error, error_size) ||
        !field_uint(result, "epoch", true, "result", error, error_size) ||
        !field_uint(result, "instance", true, "result", error, error_size) ||
        !field_uint(result, "session", true, "result", error, error_size) ||
        !field_uint(result, "command", true, "result", error, error_size) ||
        !field_uint(result, "command_epoch", true, "result", error, error_size) ||
        !field_uint(result, "expiry_ns", true, "result", error, error_size) ||
        !field_uint(result, "age_ns", true, "result", error, error_size) ||
        !field_uint(result, "recovery", true, "result", error, error_size) ||
        !field_uint(result, "error", true, "result", error, error_size) ||
        !field_uint(result, "outcome", true, "result", error, error_size) ||
        !field_uint(result, "last_epoch", false, "result", error, error_size) ||
        !field_uint(result, "last_session", false, "result", error, error_size) ||
        !field_uint(result, "last_command", false, "result", error, error_size) ||
        !field_num(result, "x_m", true, "result", error, error_size) ||
        !field_num(result, "y_m", true, "result", error, error_size) ||
        !field_num(result, "heading_rad", true, "result", error, error_size)) {
        return false;
    }
    const fl_json *decision = fl_json_obj_get(frame, "decision");
    if (fl_json_typeof(decision) != FL_JSON_OBJECT) {
        return fail(error, error_size, "frame.decision must be an object");
    }
    if (!field_str(decision, "state", false, "decision", error, error_size) ||
        !field_str(decision, "reason", false, "decision", error, error_size) ||
        !field_uint(decision, "allow", false, "decision", error, error_size) ||
        !field_uint(decision, "epoch", false, "decision", error, error_size) ||
        !field_uint(decision, "instance", false, "decision", error, error_size) ||
        !field_uint(decision, "now_ns", false, "decision", error, error_size) ||
        !field_uint(decision, "expiry_ns", false, "decision", error, error_size) ||
        !field_uint(decision, "age_ns", false, "decision", error, error_size) ||
        !field_uint(decision, "recovery", false, "decision", error, error_size) ||
        !field_uint(decision, "hypothesis", false, "decision", error, error_size) ||
        !field_uint(decision, "commit_ns", false, "decision", error, error_size) ||
        !field_num(decision, "ab_m", false, "decision", error, error_size) ||
        !field_num(decision, "ac_m", false, "decision", error, error_size) ||
        !field_num(decision, "bc_m", false, "decision", error, error_size) ||
        !field_num(decision, "ab_limit_m", false, "decision", error, error_size) ||
        !field_num(decision, "x_m", false, "decision", error, error_size) ||
        !field_num(decision, "y_m", false, "decision", error, error_size) ||
        !field_num(decision, "heading_rad", false, "decision", error, error_size)) {
        return false;
    }
    const fl_json *witness = fl_json_obj_get(decision, "witness");
    if (witness != NULL && !validate_witness(witness, "decision.witness", error, error_size)) {
        return false;
    }
    const fl_json *motion = fl_json_obj_get(frame, "motion");
    if (fl_json_typeof(motion) != FL_JSON_OBJECT) {
        return fail(error, error_size, "frame.motion must be an object");
    }
    if (!field_str(motion, "state", false, "motion", error, error_size) ||
        !field_str(motion, "reason", false, "motion", error, error_size) ||
        !field_uint(motion, "tick", false, "motion", error, error_size) ||
        !field_uint(motion, "mode", false, "motion", error, error_size) ||
        !field_uint(motion, "epoch", false, "motion", error, error_size) ||
        !field_uint(motion, "instance", false, "motion", error, error_size) ||
        !field_uint(motion, "command", false, "motion", error, error_size) ||
        !field_uint(motion, "command_epoch", false, "motion", error, error_size) ||
        !field_uint(motion, "command_session", false, "motion", error, error_size) ||
        !field_uint(motion, "error", false, "motion", error, error_size) ||
        !field_uint(motion, "applied", false, "motion", error, error_size) ||
        !field_uint(motion, "check_ns", false, "motion", error, error_size) ||
        !field_uint(motion, "expiry_ns", false, "motion", error, error_size) ||
        !field_num(motion, "dx_m", false, "motion", error, error_size) ||
        !field_num(motion, "dy_m", false, "motion", error, error_size) ||
        !field_num(motion, "dtheta_rad", false, "motion", error, error_size) ||
        !field_num(motion, "x_m", false, "motion", error, error_size) ||
        !field_num(motion, "y_m", false, "motion", error, error_size) ||
        !field_num(motion, "heading_rad", false, "motion", error, error_size)) {
        return false;
    }
    const fl_json *observations = fl_json_obj_get(frame, "observations");
    if (!validate_observations(observations, "frame.observations", error, error_size)) {
        return false;
    }
    const fl_json *registration = fl_json_obj_get(frame, "registration");
    if (!vec3_ok(registration)) {
        return fail(error, error_size, "frame.registration must be a 3-element array");
    }
    const fl_json *planned = fl_json_obj_get(frame, "planned");
    if (planned != NULL && fl_json_typeof(planned) != FL_JSON_NULL && !vec3_ok(planned)) {
        return fail(error, error_size, "frame.planned must be null or a 3-element array");
    }
    const fl_json *derived = fl_json_obj_get(frame, "derived_limits");
    if (derived != NULL) {
        if (fl_json_typeof(derived) != FL_JSON_OBJECT) {
            return fail(error, error_size, "frame.derived_limits must be an object");
        }
        if (!field_num(derived, "ac_m", false, "derived_limits", error, error_size) ||
            !field_num(derived, "bc_m", false, "derived_limits", error, error_size)) {
            return false;
        }
    }
    const fl_json *events = fl_json_obj_get(frame, "events");
    if (events != NULL && fl_json_typeof(events) != FL_JSON_ARRAY) {
        return fail(error, error_size, "frame.events must be an array");
    }
    *schema_out = (int)schema;
    return true;
}

static bool replay_event_name(const char *name)
{
    return name != NULL && (strcmp(name, "evaluate") == 0 || strcmp(name, "authorize") == 0 ||
                            strcmp(name, "consume") == 0 || strcmp(name, "begin") == 0 ||
                            strcmp(name, "finish") == 0);
}

static bool validate_replay(const fl_json *root, char *error, size_t error_size)
{
    if (fl_json_typeof(root) != FL_JSON_OBJECT) {
        return fail(error, error_size, "replay event must be a JSON object");
    }
    const char *event = fl_json_string(fl_json_obj_get(root, "event"));
    if (!replay_event_name(event)) {
        return fail(error, error_size, "unsupported replay event name");
    }
    const fl_json *version = fl_json_obj_get(root, "version");
    uint64_t version_value = 0;
    if (!fl_json_uint(version, &version_value) || version_value != 1) {
        return fail(error, error_size, "replay event version must be 1");
    }
    if (!field_str(root, "state", true, "event", error, error_size) ||
        !field_str(root, "reason", true, "event", error, error_size) ||
        !field_str(root, "authorization", true, "event", error, error_size) ||
        !field_uint(root, "now_ns", true, "event", error, error_size) ||
        !field_uint(root, "epoch", true, "event", error, error_size) ||
        !field_uint(root, "valid_until_ns", true, "event", error, error_size) ||
        !field_uint(root, "recovery_count", true, "event", error, error_size)) {
        return false;
    }
    const fl_json *hypothesis = fl_json_obj_get(root, "hypothesis");
    if (hypothesis != NULL && fl_json_typeof(hypothesis) != FL_JSON_NULL) {
        uint64_t ignored;
        if (!fl_json_uint(hypothesis, &ignored)) {
            return fail(error, error_size, "event.hypothesis must be null or an integer");
        }
    }
    const fl_json *command = fl_json_obj_get(root, "command");
    if (command != NULL && fl_json_typeof(command) != FL_JSON_NULL) {
        if (fl_json_typeof(command) != FL_JSON_OBJECT) {
            return fail(error, error_size, "event.command must be null or an object");
        }
        if (!field_uint(command, "id", true, "command", error, error_size) ||
            !field_uint(command, "epoch", true, "command", error, error_size) ||
            !field_uint(command, "session", true, "command", error, error_size)) {
            return false;
        }
    }
    const fl_json *sources = fl_json_obj_get(root, "sources");
    if (fl_json_typeof(sources) != FL_JSON_ARRAY) {
        return fail(error, error_size, "event.sources must be an array");
    }
    for (size_t i = 0; i < fl_json_array_size(sources); ++i) {
        const fl_json *item = fl_json_array_get(sources, i);
        if (fl_json_typeof(item) != FL_JSON_OBJECT) {
            return fail(error, error_size, "event.sources[%zu] must be an object", i);
        }
        char p[64];
        snprintf(p, sizeof p, "sources[%zu]", i);
        if (!field_uint(item, "source", true, p, error, error_size) ||
            !field_str(item, "reason", true, p, error, error_size) ||
            !field_uint(item, "epoch", true, p, error, error_size) ||
            !field_uint(item, "session", true, p, error, error_size) ||
            !field_uint(item, "sequence", true, p, error, error_size) ||
            !field_uint(item, "capture_ns", true, p, error, error_size) ||
            !field_uint(item, "receipt_ns", true, p, error, error_size) ||
            !field_num(item, "radius_m", true, p, error, error_size) ||
            !field_num(item, "radius_rad", true, p, error, error_size)) {
            return false;
        }
        const fl_json *age = fl_json_obj_get(item, "age_ns");
        if (age == NULL || (fl_json_typeof(age) != FL_JSON_NULL && fl_json_typeof(age) != FL_JSON_NUMBER)) {
            return fail(error, error_size, "%s.age_ns must be null or an integer", p);
        }
        if (fl_json_typeof(age) == FL_JSON_NUMBER) {
            uint64_t ignored;
            if (!fl_json_uint(age, &ignored)) {
                return fail(error, error_size, "%s.age_ns must be null or an integer", p);
            }
        }
    }
    const fl_json *pairs = fl_json_obj_get(root, "pairs");
    if (fl_json_typeof(pairs) != FL_JSON_ARRAY) {
        return fail(error, error_size, "event.pairs must be an array");
    }
    for (size_t i = 0; i < fl_json_array_size(pairs); ++i) {
        const fl_json *item = fl_json_array_get(pairs, i);
        if (fl_json_typeof(item) != FL_JSON_OBJECT) {
            return fail(error, error_size, "event.pairs[%zu] must be an object", i);
        }
        char p[64];
        snprintf(p, sizeof p, "pairs[%zu]", i);
        if (!field_uint(item, "first", true, p, error, error_size) ||
            !field_uint(item, "second", true, p, error, error_size) ||
            !field_bool(item, "agree", true, p, error, error_size) ||
            !field_num(item, "distance_m", true, p, error, error_size) ||
            !field_num(item, "angle_rad", true, p, error, error_size) ||
            !field_num(item, "tolerance_m", true, p, error, error_size) ||
            !field_num(item, "tolerance_rad", true, p, error, error_size)) {
            return false;
        }
    }
    const fl_json *witness = fl_json_obj_get(root, "witness");
    if (witness != NULL && !validate_witness(witness, "event.witness", error, error_size)) {
        return false;
    }
    return true;
}

static bool validate_qnx_event(const fl_json *root, char *error, size_t error_size)
{
    if (fl_json_typeof(root) != FL_JSON_OBJECT) {
        return fail(error, error_size, "QNX event must be a JSON object");
    }
    const char *env = fl_json_string(fl_json_obj_get(root, "env"));
    if (env == NULL || strcmp(env, "qnx") != 0) {
        return fail(error, error_size, "QNX event env must be \"qnx\"");
    }
    const char *event = fl_json_string(fl_json_obj_get(root, "event"));
    if (event == NULL || event[0] == '\0') {
        return fail(error, error_size, "QNX event must have a string event name");
    }
    return true;
}

static bool is_workbench(const fl_json *v)
{
    if (fl_json_typeof(v) != FL_JSON_OBJECT) return false;
    const char *event = fl_json_string(fl_json_obj_get(v, "event"));
    return event != NULL && strcmp(event, "workbench_frame") == 0;
}

static bool is_harness_summary(const fl_json *root)
{
    if (fl_json_typeof(root) != FL_JSON_OBJECT) return false;
    if (fl_json_obj_get(root, "frame") != NULL) return false;
    if (fl_json_obj_get(root, "event") != NULL) return false;
    if (fl_json_obj_get(root, "schema") != NULL) return false;
    if (fl_json_string(fl_json_obj_get(root, "case")) == NULL) return false;
    const fl_json *status = fl_json_obj_get(root, "status");
    return fl_json_typeof(status) == FL_JSON_OBJECT;
}

static fl_recording_format detect_format(const fl_json *root, fl_json **frame_out,
                                         char *error, size_t error_size)
{
    if (is_workbench(root)) {
        *frame_out = (fl_json *)root;
        return FL_RECORDING_WORKBENCH;
    }
    const fl_json *wrapped = fl_json_obj_get(root, "frame");
    if (is_workbench(wrapped)) {
        *frame_out = (fl_json *)wrapped;
        return FL_RECORDING_WORKBENCH;
    }
    const char *env = fl_json_string(fl_json_obj_get(root, "env"));
    const char *event = fl_json_string(fl_json_obj_get(root, "event"));
    if (env != NULL && strcmp(env, "qnx") == 0 && event != NULL) {
        *frame_out = (fl_json *)root;
        return FL_RECORDING_QNX_EVENTS;
    }
    if (replay_event_name(event) && fl_json_obj_get(root, "authorization") != NULL) {
        *frame_out = (fl_json *)root;
        return FL_RECORDING_REPLAY;
    }
    fail(error, error_size,
         "unrecognized JSONL record (expected workbench_frame, portable replay event, or qnx event)");
    *frame_out = NULL;
    return FL_RECORDING_NONE;
}

static int read_file(const char *path, char **data, size_t *length, char *error,
                     size_t error_size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fail(error, error_size, "cannot open recording '%s': %s", path, strerror(errno));
        return FL_EXIT_MISSING;
    }
    size_t cap = 8192, len = 0;
    char *buffer = malloc(cap);
    if (buffer == NULL) {
        fclose(file);
        fail(error, error_size, "out of memory");
        return FL_EXIT_IO;
    }
    for (;;) {
        if (len + 4096 + 1 > cap) {
            const size_t next = cap * 2;
            char *grown = realloc(buffer, next);
            if (grown == NULL) {
                free(buffer);
                fclose(file);
                fail(error, error_size, "out of memory");
                return FL_EXIT_IO;
            }
            buffer = grown;
            cap = next;
        }
        const size_t got = fread(buffer + len, 1, 4096, file);
        len += got;
        if (got < 4096) {
            if (ferror(file)) {
                free(buffer);
                fclose(file);
                fail(error, error_size, "cannot read recording '%s'", path);
                return FL_EXIT_IO;
            }
            break;
        }
    }
    fclose(file);
    buffer[len] = '\0';
    *data = buffer;
    *length = len;
    return FL_EXIT_OK;
}

static bool append_record(fl_recording *rec, fl_json *root, fl_json *record)
{
    if (rec->count == rec->capacity) {
        const size_t next = rec->capacity == 0 ? 16 : rec->capacity * 2;
        fl_json **lines = realloc(rec->lines, next * sizeof *lines);
        if (lines == NULL) return false;
        rec->lines = lines;
        fl_json **records = realloc(rec->records, next * sizeof *records);
        if (records == NULL) return false;
        rec->records = records;
        rec->capacity = next;
    }
    rec->lines[rec->count] = root;
    rec->records[rec->count] = record;
    rec->count++;
    return true;
}

int fl_recording_load(const char *path, fl_recording *out, char *error, size_t error_size)
{
    if (error != NULL && error_size > 0) error[0] = '\0';
    memset(out, 0, sizeof *out);
    out->path = copy_text(path == NULL ? "" : path);
    if (out->path == NULL) {
        fail(error, error_size, "out of memory");
        return FL_EXIT_IO;
    }
    size_t length = 0;
    char *buffer = NULL;
    const int open_status = read_file(path, &buffer, &length, error, error_size);
    if (open_status != FL_EXIT_OK) {
        fl_recording_free(out);
        return open_status;
    }
    out->buffer = buffer;
    char *start = buffer;
    if (length >= 3 && (unsigned char)start[0] == 0xEF &&
        (unsigned char)start[1] == 0xBB && (unsigned char)start[2] == 0xBF) {
        start += 3;
    }
    char *cursor = start;
    size_t line_number = 0;
    size_t records_limit = 0;
    while (cursor < buffer + length) {
        line_number++;
        char *newline = memchr(cursor, '\n', (size_t)((buffer + length) - cursor));
        size_t line_len = newline == NULL ? (size_t)((buffer + length) - cursor)
                                          : (size_t)(newline - cursor);
        char *next = newline == NULL ? buffer + length : newline + 1;
        if (line_len > 0 && cursor[line_len - 1] == '\r') line_len--;
        if (memchr(cursor, '\0', line_len) != NULL) {
            fail(error, error_size, "line %zu: embedded NUL byte", line_number);
            fl_recording_free(out);
            return FL_EXIT_EVIDENCE;
        }
        size_t first = 0;
        while (first < line_len && (cursor[first] == ' ' || cursor[first] == '\t' ||
                                    cursor[first] == '\r')) {
            first++;
        }
        if (first < line_len) {
            if (line_len > 8388608) {
                fail(error, error_size, "line %zu: record exceeds 8 MiB limit", line_number);
                fl_recording_free(out);
                return FL_EXIT_EVIDENCE;
            }
            char saved_terminator = cursor[line_len];
            cursor[line_len] = '\0';
            char parse_error[192];
            fl_json *root = fl_json_parse(cursor + first, line_len - first, parse_error,
                                          sizeof parse_error);
            cursor[line_len] = saved_terminator;
            if (root == NULL) {
                fail(error, error_size, "line %zu: %s", line_number, parse_error);
                fl_recording_free(out);
                return FL_EXIT_EVIDENCE;
            }
            if (fl_json_typeof(root) != FL_JSON_OBJECT) {
                fail(error, error_size, "line %zu: expected a JSON object", line_number);
                fl_json_free(root);
                fl_recording_free(out);
                return FL_EXIT_EVIDENCE;
            }
            if (is_harness_summary(root)) {
                out->skipped++;
                fl_json_free(root);
                cursor = next;
                continue;
            }
            fl_json *record = NULL;
            const fl_recording_format format = detect_format(root, &record, parse_error,
                                                             sizeof parse_error);
            if (format == FL_RECORDING_NONE) {
                fail(error, error_size, "line %zu: %s", line_number, parse_error);
                fl_json_free(root);
                fl_recording_free(out);
                return FL_EXIT_EVIDENCE;
            }
            if (out->count == 0) {
                out->format = format;
            } else if (out->format != format) {
                fail(error, error_size, "line %zu: mixed recording formats", line_number);
                fl_json_free(root);
                fl_recording_free(out);
                return FL_EXIT_EVIDENCE;
            }
            char why[192];
            bool valid = false;
            if (format == FL_RECORDING_WORKBENCH) {
                int schema = 0;
                valid = validate_workbench(record, &schema, why, sizeof why);
                if (valid) {
                    if (out->count == 0) out->schema = schema;
                    else if (out->schema != schema) out->schema_mixed = true;
                }
            } else if (format == FL_RECORDING_REPLAY) {
                valid = validate_replay(record, why, sizeof why);
            } else {
                valid = validate_qnx_event(record, why, sizeof why);
            }
            if (!valid) {
                fail(error, error_size, "line %zu: %s", line_number, why);
                fl_json_free(root);
                fl_recording_free(out);
                return FL_EXIT_EVIDENCE;
            }
            if (!append_record(out, root, record)) {
                fail(error, error_size, "out of memory");
                fl_json_free(root);
                fl_recording_free(out);
                return FL_EXIT_IO;
            }
            records_limit++;
            if (records_limit > 100000) {
                fail(error, error_size, "line %zu: recording exceeds 100000 records", line_number);
                fl_recording_free(out);
                return FL_EXIT_EVIDENCE;
            }
        }
        cursor = next;
    }
    if (out->count == 0) {
        fail(error, error_size, "line %zu: recording contains no records", line_number == 0 ? 1 : line_number);
        fl_recording_free(out);
        return FL_EXIT_EVIDENCE;
    }
    /* Parsed records own all strings; the raw input buffer is no longer needed. */
    free(out->buffer);
    out->buffer = NULL;
    return FL_EXIT_OK;
}

int fl_file_looks_like_json(const char *path, bool *out)
{
    *out = false;
    FILE *file = fopen(path, "rb");
    if (file == NULL) return FL_EXIT_MISSING;
    unsigned char buffer[4096];
    const size_t got = fread(buffer, 1, sizeof buffer, file);
    const bool failed = ferror(file) != 0;
    fclose(file);
    if (failed) return FL_EXIT_IO;
    size_t i = 0;
    if (got >= 3 && buffer[0] == 0xEF && buffer[1] == 0xBB && buffer[2] == 0xBF) i = 3;
    while (i < got && (buffer[i] == ' ' || buffer[i] == '\t' || buffer[i] == '\r' ||
                       buffer[i] == '\n')) {
        i++;
    }
    *out = i < got && (buffer[i] == '{' || buffer[i] == '[');
    return FL_EXIT_OK;
}
