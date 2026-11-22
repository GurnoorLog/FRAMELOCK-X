#include "verifier.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_LINE = 512, MAX_EVENTS = 256, MAX_LINES = 2048, MAX_FIELDS = 17 };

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
    char *end;
    errno = 0;
    const unsigned long long value = strtoull(word, &end, 10);
    if (*end != '\0' || errno == ERANGE) return false;
    *out = (uint64_t)value;
    return true;
}

static bool u32(const char *word, uint32_t *out)
{
    uint64_t value;
    if (!u64(word, &value) || value > UINT32_MAX) return false;
    *out = (uint32_t)value;
    return true;
}

static bool number(const char *word, double *out)
{
    char *end;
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
        {"position_margin_m", &c->position_margin_m, REAL}, {"heading_margin_rad", &c->heading_margin_rad, REAL},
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
        size_t n;
        bool done;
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
            uint64_t ms;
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

typedef struct {
    const char *name;
    fl_decision decision;
} replay_event;

static bool load_scenario(FILE *file, const fl_config *c, replay_event events[], size_t *size)
{
    fl_verifier v = {0};
    fl_observation batch[FL_SOURCE_COUNT];
    fl_witness_observation witness;
    bool has_witness = false;
    size_t count = 0;
    bool initialized = false;
    size_t row = 0;
    for (row = 1; row <= MAX_LINES; ++row) {
        char line[MAX_LINE + 1], *f[MAX_FIELDS];
        size_t n;
        bool done;
        if (!tokens(file, line, f, &n, &done)) break;
        if (done && initialized && count == 0 && !has_witness && *size != 0) return true;
        if (done) break;
        if (n == 0) continue;
        uint64_t now;
        fl_registration r;
        if (!initialized) {
            const bool degenerate = strcmp(f[0], "init_degenerate") == 0;
            const bool required = degenerate || strcmp(f[0], "init_witness") == 0;
            if (n != 10 || (!required && strcmp(f[0], "init") != 0) || !u64(f[1], &now) ||
                !registration(f + 2, &r) || !fl_verifier_init(&v, c, &r, now)) break;
            fl_witness_calibration survey = fl_survey;
            if (degenerate) survey.landmarks[2] = survey.landmarks[0];
            if (required && !fl_require_witness(&v, survey)) break;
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
                !number(f[13], &witness.ranges_m[2]) || !number(f[14], &witness.sigma_m)) break;
            has_witness = true;
            continue;
        }
        if (strcmp(f[0], "obs") == 0) {
            if (n != 17 || count == FL_SOURCE_COUNT || !observation(f + 1, &batch[count])) break;
            ++count;
            continue;
        }
        if (n < 2 || *size == MAX_EVENTS || !u64(f[1], &now)) break;
        replay_event *event = &events[*size];
        fl_motion m;
        if (n == 2 && strcmp(f[0], "evaluate") == 0) {
            *event = (replay_event){"evaluate", fl_evaluate_witness(&v, batch, count,
                                      has_witness ? &witness : NULL, now)};
            count = 0;
            has_witness = false;
        } else if (count != 0 || has_witness) {
            break;
        } else if (n == 10 && strcmp(f[0], "begin") == 0 && registration(f + 2, &r)) {
            *event = (replay_event){"begin", fl_begin_revalidation(&v, &r, now)};
        } else if (n == 2 && strcmp(f[0], "finish") == 0) {
            *event = (replay_event){"finish", fl_finish_revalidation(&v, now)};
        } else if (n == 12 && strcmp(f[0], "authorize") == 0 && motion(f + 2, &m)) {
            *event = (replay_event){"authorize", fl_authorize(&v, &m, now)};
        } else if (n == 12 && strcmp(f[0], "consume") == 0 && motion(f + 2, &m)) {
            *event = (replay_event){"consume", fl_consume(&v, &m, now)};
        } else {
            break;
        }
        ++*size;
    }
    fprintf(stderr, "Invalid scenario record or limit exceeded at line %zu\n", row);
    return false;
}

static const char *boolean(bool value)
{
    return value ? "true" : "false";
}

static void emit(const replay_event *event)
{
    const fl_decision *d = &event->decision;
    printf("{\"version\":%u,\"event\":\"%s\",\"state\":\"%s\",\"authorization\":\"%s\","
           "\"reason\":\"%s\",\"now_ns\":%" PRIu64 ",\"epoch\":%" PRIu64
           ",\"valid_until_ns\":%" PRIu64 ",\"recovery_count\":%u,\"hypothesis\":",
           d->version, event->name, fl_state_name(d->state), d->allow ? "ALLOW" : "HOLD",
           fl_reason_name(d->reason), d->now_ns, d->epoch, d->valid_until_ns, d->recovery_count);
    if (d->hypothesis == FL_NO_SOURCE) printf("null"); else printf("%u", d->hypothesis);
    if (strcmp(event->name, "authorize") == 0 || strcmp(event->name, "consume") == 0) {
        printf(",\"command\":{\"id\":%" PRIu64 ",\"epoch\":%" PRIu64 ",\"session\":%" PRIu64 "}",
               d->command.id, d->command.epoch, d->command.session);
    } else {
        printf(",\"command\":null");
    }
    printf(",\"sources\":[");
    for (size_t i = 0; i < FL_SOURCE_COUNT; ++i) {
        const fl_source_evidence *s = &d->sources[i];
        printf("%s{\"source\":%zu,\"reason\":\"%s\",\"age_ns\":", i == 0 ? "" : ",", i,
               !s->seen && s->reason != FL_MISSING ? "NOT_EVALUATED" : fl_reason_name(s->reason));
        if (s->age_known) printf("%" PRIu64, s->age_ns); else printf("null");
        printf(",\"epoch\":%" PRIu64 ",\"session\":%" PRIu64 ",\"sequence\":%" PRIu64
               ",\"capture_ns\":%" PRIu64 ",\"receipt_ns\":%" PRIu64
               ",\"radius_m\":%.17g,\"radius_rad\":%.17g}",
               s->epoch, s->session, s->sequence, s->capture_ns, s->receipt_ns, s->radius_m, s->radius_rad);
    }
    printf("],\"pairs\":[");
    bool first = true;
    for (size_t i = 0; i < FL_PAIR_COUNT; ++i) {
        const fl_pair_evidence *p = &d->pairs[i];
        if (!p->compared) continue;
        printf("%s{\"first\":%u,\"second\":%u,\"agree\":%s,\"distance_m\":%.17g,"
               "\"angle_rad\":%.17g,\"tolerance_m\":%.17g,\"tolerance_rad\":%.17g}",
               first ? "" : ",", p->first, p->second, boolean(p->agree), p->distance_m,
               p->angle_rad, p->tolerance_m, p->tolerance_rad);
        first = false;
    }
    putchar(']');
    if (d->witness.required) {
        const fl_witness_evidence *w = &d->witness;
        printf(",\"witness\":{\"reason\":\"%s\",\"compared\":%s,\"age_ns\":%" PRIu64
               ",\"calibration\":%" PRIu64, fl_reason_name(w->reason), boolean(w->compared),
               w->age_ns, w->calibration);
        if (w->compared) {
            printf(",\"expected_m\":[%.17g,%.17g,%.17g],\"measured_m\":[%.17g,%.17g,%.17g],\"limit_m\":%.17g",
                   w->expected_m[0], w->expected_m[1], w->expected_m[2],
                   w->measured_m[0], w->measured_m[1], w->measured_m[2], w->limit_m);
        }
        putchar('}');
    }
    puts("}");
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Usage: framelock_replay CONFIG SCENARIO\n");
        return 2;
    }
    FILE *file = fopen(argv[1], "rb");
    fl_config config = {0};
    if (file == NULL) {
        fprintf(stderr, "Cannot open config: %s\n", argv[1]);
        return 2;
    }
    const bool valid_config = load_config(file, &config);
    fclose(file);
    if (!valid_config) {
        fprintf(stderr, "Invalid verifier configuration\n");
        return 2;
    }
    file = fopen(argv[2], "rb");
    if (file == NULL) {
        fprintf(stderr, "Cannot open scenario: %s\n", argv[2]);
        return 2;
    }
    replay_event *events = calloc(MAX_EVENTS, sizeof *events);
    size_t count = 0;
    const bool ok = events != NULL && load_scenario(file, &config, events, &count);
    fclose(file);
    if (events == NULL) fprintf(stderr, "Cannot allocate replay buffer\n");
    if (ok) {
        for (size_t i = 0; i < count; ++i) emit(&events[i]);
    }
    free(events);
    return ok && fflush(stdout) == 0 && !ferror(stdout) ? 0 : 2;
}
