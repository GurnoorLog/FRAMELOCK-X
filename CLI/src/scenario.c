#include "fl_scenario.h"
#include "fl.h"
#include "fl_jsonw.h"

#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_LINE = 512, MAX_EVENTS = 256, MAX_LINES = 2048, MAX_FIELDS = 17 };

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

static bool tokens(FILE *file, char *line, char *fields[], size_t *n, bool *done)
{
    *n = 0;
    *done = false;
    size_t length = 0;
    int ch;
    while ((ch = fgetc(file)) != EOF && ch != '\n') {
        if (ch == 0 || length == MAX_LINE) return false;
        line[length++] = (char)ch;
    }
    if (ch == EOF && ferror(file)) return false;
    if (ch == EOF && length == 0) {
        *done = true;
        return true;
    }
    line[length] = '\0';
    char *comment = strchr(line, '#');
    if (comment != NULL) *comment = '\0';
    for (char *word = strtok(line, " \t\r"); word != NULL; word = strtok(NULL, " \t\r")) {
        if (*n == MAX_FIELDS) return false;
        fields[(*n)++] = word;
    }
    return true;
}

static bool u64(const char *word, uint64_t *out)
{
    if (*word == '\0' || word[strspn(word, "0123456789")] != '\0') return false;
    char *end = NULL;
    errno = 0;
    const unsigned long long value = strtoull(word, &end, 10);
    if (*end != '\0' || errno == ERANGE) return false;
    *out = (uint64_t)value;
    return true;
}

static bool u32(const char *word, uint32_t *out)
{
    uint64_t value = 0;
    if (!u64(word, &value) || value > UINT32_MAX) return false;
    *out = (uint32_t)value;
    return true;
}

static bool number(const char *word, double *out)
{
    char *end = NULL;
    errno = 0;
    const double value = strtod(word, &end);
    if (end == word || *end != '\0' || errno == ERANGE) return false;
    *out = value;
    return true;
}

static bool pose(char *const *f, fl_pose2 *p)
{
    return number(f[0], &p->translation.x_m) && number(f[1], &p->translation.y_m) &&
           number(f[2], &p->heading_rad);
}

static bool load_config(FILE *file, fl_config *c)
{
    enum { REAL, U32, MILLISECONDS };
    const struct { const char *name; void *output; int type; } keys[] = {
        {"schema_version", &c->version, U32}, {"recovery_sets", &c->recovery_sets, U32},
        {"capture_ttl_ms", &c->capture_ttl_ns, MILLISECONDS},
        {"capture_window_ms", &c->capture_window_ns, MILLISECONDS},
        {"max_decision_age_ms", &c->max_decision_age_ns, MILLISECONDS},
        {"sigma_multiplier", &c->sigma_multiplier, REAL},
        {"max_position_sigma_m", &c->max_position_sigma_m, REAL},
        {"max_heading_sigma_rad", &c->max_heading_sigma_rad, REAL},
        {"max_speed_m_s", &c->max_speed_m_s, REAL}, {"max_turn_rad_s", &c->max_turn_rad_s, REAL},
        {"position_margin_m", &c->position_margin_m, REAL},
        {"heading_margin_rad", &c->heading_margin_rad, REAL},
        {"max_position_radius_m", &c->max_position_radius_m, REAL},
        {"max_heading_radius_rad", &c->max_heading_radius_rad, REAL},
        {"max_reference_fit_residual_m", &c->max_reference_fit_residual_m, REAL},
        {"max_coordinate_m", &c->max_coordinate_m, REAL},
        {"max_input_heading_rad", &c->max_input_heading_rad, REAL}
    };
    enum { KEY_COUNT = sizeof keys / sizeof keys[0] };
    bool seen[KEY_COUNT] = {false};
    size_t matched = 0;
    for (size_t row = 0; row < MAX_LINES; ++row) {
        char line[MAX_LINE + 1], *f[MAX_FIELDS];
        size_t n = 0;
        bool done = false;
        if (!tokens(file, line, f, &n, &done)) return false;
        if (done) return matched == KEY_COUNT && fl_config_valid(c);
        if (n == 0) continue;
        if (n != 3 || strcmp(f[1], "=") != 0) return false;
        size_t i = 0;
        while (i < KEY_COUNT && strcmp(f[0], keys[i].name) != 0) ++i;
        if (i == KEY_COUNT || seen[i]) return false;
        if (keys[i].type == REAL && !number(f[2], keys[i].output)) return false;
        if (keys[i].type == U32 && !u32(f[2], keys[i].output)) return false;
        if (keys[i].type == MILLISECONDS) {
            uint64_t ms = 0;
            if (!u64(f[2], &ms) || ms > UINT64_MAX / 1000000) return false;
            *(uint64_t *)keys[i].output = ms * 1000000;
        }
        seen[i] = true;
        ++matched;
    }
    return false;
}

static bool registration(char *const *f, fl_registration *r)
{
    r->version = FL_VERSION;
    return u64(f[0], &r->epoch) && u64(f[1], &r->motion_session) &&
           u64(f[2], &r->source_session[0]) && u64(f[3], &r->source_session[1]) &&
           u64(f[4], &r->source_session[2]) && pose(f + 5, &r->world_from_camera);
}

static bool observation(char *const *f, fl_observation *o)
{
    return u32(f[0], &o->version) && u32(f[1], &o->source) &&
           u32(f[2], &o->frame) && u32(f[3], &o->valid) &&
           u32(f[4], &o->has_reference_fit) && u64(f[5], &o->epoch) &&
           u64(f[6], &o->session) && u64(f[7], &o->sequence) &&
           u64(f[8], &o->capture_ns) && u64(f[9], &o->receipt_ns) &&
           pose(f + 10, &o->pose) && number(f[13], &o->position_sigma_m) &&
           number(f[14], &o->heading_sigma_rad) && number(f[15], &o->reference_fit_residual_m);
}

static bool motion(char *const *f, fl_motion *m)
{
    return u32(f[0], &m->version) && u64(f[1], &m->epoch) &&
           u64(f[2], &m->session) && u64(f[3], &m->id) &&
           u64(f[4], &m->created_ns) && u64(f[5], &m->expires_ns) &&
           u64(f[6], &m->duration_ns) && pose(f + 7, &m->delta);
}

static bool load_scenario(FILE *file, const fl_config *c, fl_scenario_event events[],
                          size_t *size, size_t *bad_line)
{
    fl_verifier v;
    memset(&v, 0, sizeof v);
    fl_observation batch[FL_SOURCE_COUNT];
    fl_witness_observation witness;
    memset(&witness, 0, sizeof witness);
    bool has_witness = false;
    size_t count = 0;
    bool initialized = false;
    for (size_t row = 1; row <= MAX_LINES; ++row) {
        *bad_line = row;
        char line[MAX_LINE + 1], *f[MAX_FIELDS];
        size_t n = 0;
        bool done = false;
        if (!tokens(file, line, f, &n, &done)) return false;
        if (done && initialized && count == 0 && !has_witness && *size != 0) return true;
        if (done) break;
        if (n == 0) continue;
        uint64_t now = 0;
        fl_registration r;
        memset(&r, 0, sizeof r);
        if (!initialized) {
            const bool degenerate = strcmp(f[0], "init_degenerate") == 0;
            const bool required = degenerate || strcmp(f[0], "init_witness") == 0;
            if (n != 10 || (!required && strcmp(f[0], "init") != 0) || !u64(f[1], &now) ||
                !registration(f + 2, &r) || !fl_verifier_init(&v, c, &r, now)) {
                return false;
            }
            fl_witness_calibration survey = fl_survey;
            if (degenerate) survey.landmarks[2] = survey.landmarks[0];
            if (required && !fl_require_witness(&v, survey)) return false;
            initialized = true;
            continue;
        }
        if (strcmp(f[0], "witness") == 0) {
            if (n != 15 || has_witness || !v.witness_calibration.id ||
                !u64(f[1], &witness.version) || !u64(f[2], &witness.source) ||
                !u64(f[3], &witness.calibration) || !u64(f[4], &witness.frame) ||
                !u64(f[5], &witness.valid) || !u64(f[6], &witness.epoch) ||
                !u64(f[7], &witness.session) || !u64(f[8], &witness.sequence) ||
                !u64(f[9], &witness.capture_ns) || !u64(f[10], &witness.receipt_ns) ||
                !number(f[11], &witness.ranges_m[0]) || !number(f[12], &witness.ranges_m[1]) ||
                !number(f[13], &witness.ranges_m[2]) || !number(f[14], &witness.sigma_m)) {
                return false;
            }
            has_witness = true;
            continue;
        }
        if (strcmp(f[0], "obs") == 0) {
            if (n != 17 || count == FL_SOURCE_COUNT || !observation(f + 1, &batch[count])) {
                return false;
            }
            ++count;
            continue;
        }
        if (n < 2 || *size == MAX_EVENTS || !u64(f[1], &now)) return false;
        fl_scenario_event *event = &events[*size];
        fl_motion m;
        if (n == 2 && strcmp(f[0], "evaluate") == 0) {
            *event = (fl_scenario_event){"evaluate",
                fl_evaluate_witness(&v, batch, count, has_witness ? &witness : NULL, now)};
            count = 0;
            has_witness = false;
        } else if (count != 0 || has_witness) {
            return false;
        } else if (n == 10 && strcmp(f[0], "begin") == 0 && registration(f + 2, &r)) {
            *event = (fl_scenario_event){"begin", fl_begin_revalidation(&v, &r, now)};
        } else if (n == 2 && strcmp(f[0], "finish") == 0) {
            *event = (fl_scenario_event){"finish", fl_finish_revalidation(&v, now)};
        } else if (n == 12 && strcmp(f[0], "authorize") == 0 && motion(f + 2, &m)) {
            *event = (fl_scenario_event){"authorize", fl_authorize(&v, &m, now)};
        } else if (n == 12 && strcmp(f[0], "consume") == 0 && motion(f + 2, &m)) {
            *event = (fl_scenario_event){"consume", fl_consume(&v, &m, now)};
        } else {
            return false;
        }
        ++*size;
    }
    return false;
}

int fl_scenario_run(const char *config_path, const char *scenario_path,
                    fl_scenario_result *out, char *error, size_t error_size)
{
    if (error != NULL && error_size > 0) error[0] = '\0';
    memset(out, 0, sizeof *out);
    FILE *config_file = fopen(config_path, "rb");
    if (config_file == NULL) {
        fail(error, error_size, "cannot open config '%s': %s", config_path, strerror(errno));
        return FL_EXIT_MISSING;
    }
    fl_config config;
    memset(&config, 0, sizeof config);
    const bool valid_config = load_config(config_file, &config);
    fclose(config_file);
    if (!valid_config) {
        fail(error, error_size, "invalid verifier configuration '%s'", config_path);
        return FL_EXIT_EVIDENCE;
    }
    FILE *scenario_file = fopen(scenario_path, "rb");
    if (scenario_file == NULL) {
        fail(error, error_size, "cannot open scenario '%s': %s", scenario_path, strerror(errno));
        return FL_EXIT_MISSING;
    }
    fl_scenario_event *events = calloc(MAX_EVENTS, sizeof *events);
    if (events == NULL) {
        fclose(scenario_file);
        fail(error, error_size, "out of memory");
        return FL_EXIT_IO;
    }
    size_t count = 0, bad_line = 1;
    const bool ok = load_scenario(scenario_file, &config, events, &count, &bad_line);
    fclose(scenario_file);
    if (!ok) {
        free(events);
        fail(error, error_size, "invalid scenario record or limit exceeded at line %zu", bad_line);
        return FL_EXIT_EVIDENCE;
    }
    out->events = events;
    out->count = count;
    return FL_EXIT_OK;
}

void fl_scenario_free(fl_scenario_result *result)
{
    if (result == NULL) return;
    free(result->events);
    result->events = NULL;
    result->count = 0;
}

static void emit_scenario_event(fl_jw *jw, const fl_scenario_event *event, size_t index,
                                const char *key)
{
    const fl_decision *d = &event->decision;
    fl_jw_begin_object(jw, key);
    fl_jw_u64(jw, "index", (uint64_t)index);
    fl_jw_string(jw, "event", event->name);
    fl_jw_string(jw, "state", fl_state_name(d->state));
    fl_jw_string(jw, "reason", fl_reason_name(d->reason));
    fl_jw_bool(jw, "verifier_allow", d->allow);
    fl_jw_string(jw, "verifier_verdict", d->allow ? "ALLOW" : "HOLD");
    fl_jw_u64(jw, "now_ns", d->now_ns);
    fl_jw_u64(jw, "epoch", d->epoch);
    fl_jw_u64(jw, "valid_until_ns", d->valid_until_ns);
    fl_jw_u64(jw, "recovery_count", d->recovery_count);
    if (d->hypothesis == FL_NO_SOURCE) fl_jw_null(jw, "hypothesis");
    else fl_jw_u64(jw, "hypothesis", d->hypothesis);
    if (strcmp(event->name, "authorize") == 0 || strcmp(event->name, "consume") == 0) {
        fl_jw_begin_object(jw, "command");
        fl_jw_u64(jw, "id", d->command.id);
        fl_jw_u64(jw, "epoch", d->command.epoch);
        fl_jw_u64(jw, "session", d->command.session);
        fl_jw_end_object(jw);
    } else {
        fl_jw_null(jw, "command");
    }
    fl_jw_begin_array(jw, "sources");
    for (size_t i = 0; i < FL_SOURCE_COUNT; ++i) {
        const fl_source_evidence *s = &d->sources[i];
        fl_jw_begin_object(jw, NULL);
        fl_jw_u64(jw, "source", (uint64_t)i);
        fl_jw_string(jw, "reason", !s->seen && s->reason != FL_MISSING
                                   ? "NOT_EVALUATED" : fl_reason_name(s->reason));
        if (s->age_known) fl_jw_u64(jw, "age_ns", s->age_ns);
        else fl_jw_null(jw, "age_ns");
        fl_jw_u64(jw, "epoch", s->epoch);
        fl_jw_u64(jw, "session", s->session);
        fl_jw_u64(jw, "sequence", s->sequence);
        fl_jw_u64(jw, "capture_ns", s->capture_ns);
        fl_jw_u64(jw, "receipt_ns", s->receipt_ns);
        fl_jw_double(jw, "radius_m", s->radius_m);
        fl_jw_double(jw, "radius_rad", s->radius_rad);
        fl_jw_end_object(jw);
    }
    fl_jw_end_array(jw);
    fl_jw_begin_array(jw, "pairs");
    for (size_t i = 0; i < FL_PAIR_COUNT; ++i) {
        const fl_pair_evidence *p = &d->pairs[i];
        if (!p->compared) continue;
        fl_jw_begin_object(jw, NULL);
        fl_jw_u64(jw, "first", p->first);
        fl_jw_u64(jw, "second", p->second);
        fl_jw_bool(jw, "agree", p->agree);
        fl_jw_double(jw, "distance_m", p->distance_m);
        fl_jw_double(jw, "angle_rad", p->angle_rad);
        fl_jw_double(jw, "tolerance_m", p->tolerance_m);
        fl_jw_double(jw, "tolerance_rad", p->tolerance_rad);
        fl_jw_end_object(jw);
    }
    fl_jw_end_array(jw);
    if (d->witness.required) {
        const fl_witness_evidence *w = &d->witness;
        fl_jw_begin_object(jw, "witness");
        fl_jw_string(jw, "reason", fl_reason_name(w->reason));
        fl_jw_bool(jw, "compared", w->compared);
        fl_jw_u64(jw, "age_ns", w->age_ns);
        fl_jw_u64(jw, "calibration", w->calibration);
        if (w->compared) {
            fl_jw_begin_array(jw, "expected_m");
            for (size_t i = 0; i < FL_WITNESS_LANDMARKS; ++i) fl_jw_double(jw, NULL, w->expected_m[i]);
            fl_jw_end_array(jw);
            fl_jw_begin_array(jw, "measured_m");
            for (size_t i = 0; i < FL_WITNESS_LANDMARKS; ++i) fl_jw_double(jw, NULL, w->measured_m[i]);
            fl_jw_end_array(jw);
            fl_jw_double(jw, "limit_m", w->limit_m);
        }
        fl_jw_end_object(jw);
    }
    fl_jw_end_object(jw);
}

typedef struct {
    char **keys;
    size_t *counts;
    size_t len;
    size_t cap;
} local_counter;

static char *copy_text(const char *text)
{
    const size_t len = strlen(text);
    char *copy = malloc(len + 1);
    if (copy != NULL) memcpy(copy, text, len + 1);
    return copy;
}

static void local_counter_add(local_counter *c, const char *key)
{
    if (key == NULL) key = "(null)";
    for (size_t i = 0; i < c->len; ++i) {
        if (strcmp(c->keys[i], key) == 0) {
            c->counts[i]++;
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
    c->counts[c->len] = 1;
    c->len++;
}

static void local_counter_emit(fl_jw *jw, const char *key, const local_counter *c)
{
    fl_jw_begin_object(jw, key);
    for (size_t i = 0; i < c->len; ++i) fl_jw_u64(jw, c->keys[i], (uint64_t)c->counts[i]);
    fl_jw_end_object(jw);
}

static void local_counter_free(local_counter *c)
{
    for (size_t i = 0; i < c->len; ++i) free(c->keys[i]);
    free(c->keys);
    free(c->counts);
    memset(c, 0, sizeof *c);
}

void fl_scenario_emit_report(FILE *out, const fl_scenario_result *result,
                             const char *config_path, const char *scenario_path,
                             const char *schema_id, const char *command, bool pretty)
{
    fl_jw jw;
    fl_jw_init(&jw, out, pretty);
    fl_jw_begin_object(&jw, NULL);
    fl_jw_string(&jw, "schema", schema_id);
    fl_jw_string(&jw, "command", command);
    fl_jw_string(&jw, "mode", "offline-portable-verifier");
    fl_jw_bool(&jw, "offline_only", true);
    fl_jw_bool(&jw, "qnx_authority_contacted", false);
    fl_jw_bool(&jw, "motion_authorized", false);
    fl_jw_string(&jw, "scope",
                 "Offline evaluation through the portable verifier library only. "
                 "This is not a QNX motion decision and does not authorize movement.");
    fl_jw_begin_object(&jw, "source");
    fl_jw_string(&jw, "file", scenario_path);
    fl_jw_string(&jw, "format", "flx-scenario");
    fl_jw_string(&jw, "config", config_path);
    fl_jw_end_object(&jw);
    local_counter states = {0}, reasons = {0}, verdicts = {0};
    for (size_t i = 0; i < result->count; ++i) {
        const fl_decision *d = &result->events[i].decision;
        local_counter_add(&states, fl_state_name(d->state));
        local_counter_add(&reasons, fl_reason_name(d->reason));
        local_counter_add(&verdicts, d->allow ? "ALLOW" : "HOLD");
    }
    fl_jw_begin_object(&jw, "summary");
    fl_jw_u64(&jw, "event_count", (uint64_t)result->count);
    local_counter_emit(&jw, "states", &states);
    local_counter_emit(&jw, "reasons", &reasons);
    local_counter_emit(&jw, "verifier_verdicts", &verdicts);
    fl_jw_end_object(&jw);
    local_counter_free(&states);
    local_counter_free(&reasons);
    local_counter_free(&verdicts);
    fl_jw_begin_array(&jw, "events");
    for (size_t i = 0; i < result->count; ++i) {
        emit_scenario_event(&jw, &result->events[i], i, NULL);
    }
    fl_jw_end_array(&jw);
    fl_jw_end_object(&jw);
}

static void pad_left(FILE *out, const fl_ui *ui, const char *text, int width, fl_color color)
{
    const size_t len = strlen(text);
    if (color != FL_COLOR_RESET) fputs(fl_ansi(ui, color), out);
    fputs(text, out);
    if (color != FL_COLOR_RESET) fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    for (size_t i = len; i < (size_t)width; ++i) fputc(' ', out);
}

static void pad_right(FILE *out, const char *text, int width)
{
    const size_t len = strlen(text);
    for (size_t i = len; i < (size_t)width; ++i) fputc(' ', out);
    fputs(text, out);
}

static int local_digits(size_t count)
{
    int digits = 1;
    size_t value = count == 0 ? 0 : count - 1;
    while (value >= 10) {
        value /= 10;
        digits++;
    }
    return digits < 3 ? 3 : digits;
}

void fl_scenario_print(FILE *out, const fl_ui *ui, const fl_scenario_result *result,
                       const char *config_path, const char *scenario_path)
{
    fputs(fl_ansi(ui, FL_COLOR_BOLD), out);
    fputs("FRAMELOCK-X", out);
    fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    fputs("  offline verification\n", out);
    fprintf(out, "  %-22s %s\n", "scope",
            "portable verifier library (core/verifier.c)");
    fprintf(out, "  %-22s %s\n", "authority",
            "offline evaluation only; no QNX service contacted; no motion authorized");
    fprintf(out, "  %-22s %s\n", "config", config_path);
    fprintf(out, "  %-22s %s\n", "file", scenario_path);
    fputc('\n', out);

    int w_index = local_digits(result->count);
    int w_event = (int)strlen("EVENT");
    int w_now = (int)strlen("NOW_NS");
    int w_state = (int)strlen("STATE");
    int w_verdict = (int)strlen("VERIFIER");
    int w_reason = (int)strlen("REASON");
    int w_recov = (int)strlen("RECOV");
    int w_epoch = (int)strlen("EPOCH");
    for (size_t i = 0; i < result->count; ++i) {
        const fl_scenario_event *ev = &result->events[i];
        const fl_decision *d = &ev->decision;
        char buffer[32];
        if ((int)strlen(ev->name) > w_event) w_event = (int)strlen(ev->name);
        snprintf(buffer, sizeof buffer, "%" PRIu64, d->now_ns);
        if ((int)strlen(buffer) > w_now) w_now = (int)strlen(buffer);
        const char *state = fl_state_name(d->state);
        if ((int)strlen(state) > w_state) w_state = (int)strlen(state);
        const char *verdict = d->allow ? "ALLOW" : "HOLD";
        if ((int)strlen(verdict) > w_verdict) w_verdict = (int)strlen(verdict);
        const char *reason = fl_reason_name(d->reason);
        if ((int)strlen(reason) > w_reason) w_reason = (int)strlen(reason);
        snprintf(buffer, sizeof buffer, "%u", d->recovery_count);
        if ((int)strlen(buffer) > w_recov) w_recov = (int)strlen(buffer);
        snprintf(buffer, sizeof buffer, "%" PRIu64, d->epoch);
        if ((int)strlen(buffer) > w_epoch) w_epoch = (int)strlen(buffer);
    }
    const int full_width = w_index + w_event + w_now + w_state + w_verdict + w_reason +
                           w_recov + w_epoch + 7 * 2;
    const bool show_tail = ui->width >= full_width;
    fputs(fl_ansi(ui, FL_COLOR_BOLD), out);
    printf("%*s  %-*s  %*s  %-*s  %-*s  %-*s", w_index, "#", w_event, "EVENT", w_now,
           "NOW_NS", w_state, "STATE", w_verdict, "VERIFIER", w_reason, "REASON");
    if (show_tail) printf("  %*s  %*s", w_recov, "RECOV", w_epoch, "EPOCH");
    fputs(fl_ansi(ui, FL_COLOR_RESET), out);
    fputc('\n', out);
    for (size_t i = 0; i < result->count; ++i) {
        const fl_scenario_event *ev = &result->events[i];
        const fl_decision *d = &ev->decision;
        char index_text[32], now_text[32], recov_text[32], epoch_text[32];
        snprintf(index_text, sizeof index_text, "%zu", i);
        snprintf(now_text, sizeof now_text, "%" PRIu64, d->now_ns);
        snprintf(recov_text, sizeof recov_text, "%u", d->recovery_count);
        snprintf(epoch_text, sizeof epoch_text, "%" PRIu64, d->epoch);
        pad_right(out, index_text, w_index);
        fputs("  ", out);
        pad_left(out, ui, ev->name, w_event, FL_COLOR_RESET);
        fputs("  ", out);
        pad_right(out, now_text, w_now);
        fputs("  ", out);
        const char *state = fl_state_name(d->state);
        pad_left(out, ui, state, w_state, fl_color_for_state(state));
        fputs("  ", out);
        const char *verdict = d->allow ? "ALLOW" : "HOLD";
        pad_left(out, ui, verdict, w_verdict, d->allow ? FL_COLOR_BOLD : FL_COLOR_AMBER);
        fputs("  ", out);
        pad_left(out, ui, fl_reason_name(d->reason), w_reason,
                 d->allow ? FL_COLOR_BOLD : FL_COLOR_AMBER);
        if (show_tail) {
            fputs("  ", out);
            pad_right(out, recov_text, w_recov);
            fputs("  ", out);
            pad_right(out, epoch_text, w_epoch);
        }
        fputc('\n', out);
    }
    fputc('\n', out);
    fputs("VERIFIER ALLOW is an offline portable-verifier result only; "
          "it never grants QNX motion authority.\n", out);
}
