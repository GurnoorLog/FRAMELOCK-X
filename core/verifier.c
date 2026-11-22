#include "verifier.h"

#include <math.h>

enum { NS_PER_SECOND = 1000000000 };
static const double pi = 3.14159265358979323846;

static bool bounded(double value, double min, double max)
{
    return isfinite(value) && value >= min && value <= max;
}

bool fl_config_valid(const fl_config *c)
{
    return c != NULL && c->version == FL_VERSION &&
           c->recovery_sets >= 2 && c->recovery_sets <= 1000 &&
           c->capture_ttl_ns > 0 && c->capture_ttl_ns <= NS_PER_SECOND &&
           c->capture_window_ns > 0 && c->capture_window_ns <= c->capture_ttl_ns &&
           c->max_decision_age_ns > 0 && c->max_decision_age_ns <= c->capture_ttl_ns &&
           bounded(c->sigma_multiplier, 1.0, 10.0) &&
           bounded(c->max_position_sigma_m, 0.0, 1.0) && c->max_position_sigma_m > 0 &&
           bounded(c->max_heading_sigma_rad, 0.0, 1.0) && c->max_heading_sigma_rad > 0 &&
           bounded(c->max_speed_m_s, 0.0, 10.0) && c->max_speed_m_s > 0 &&
           bounded(c->max_turn_rad_s, 0.0, 20.0) && c->max_turn_rad_s > 0 &&
           bounded(c->max_position_radius_m, c->sigma_multiplier * c->max_position_sigma_m, 1.0) &&
           bounded(c->max_heading_radius_rad, c->sigma_multiplier * c->max_heading_sigma_rad, pi) &&
           bounded(c->position_margin_m, 0.0, c->max_position_radius_m) &&
           bounded(c->heading_margin_rad, 0.0, c->max_heading_radius_rad) &&
           c->position_margin_m < c->max_position_radius_m &&
           c->heading_margin_rad < c->max_heading_radius_rad &&
           2.0 * c->max_heading_radius_rad + c->heading_margin_rad < pi &&
           bounded(c->max_reference_fit_residual_m, 0.0, 1.0) &&
           c->max_reference_fit_residual_m > 0 &&
           bounded(c->max_coordinate_m, c->max_position_radius_m, 10000.0) &&
           bounded(c->max_input_heading_rad, pi, 1000000.0);
}

static bool valid_pose(const fl_config *c, fl_pose2 pose)
{
    return bounded(pose.translation.x_m, -c->max_coordinate_m, c->max_coordinate_m) &&
           bounded(pose.translation.y_m, -c->max_coordinate_m, c->max_coordinate_m) &&
           bounded(pose.heading_rad, -c->max_input_heading_rad, c->max_input_heading_rad);
}

static bool valid_registration(const fl_config *c, const fl_registration *registration)
{
    if (registration == NULL || registration->version != FL_VERSION ||
        registration->epoch == 0 || registration->motion_session == 0 ||
        !valid_pose(c, registration->world_from_camera)) {
        return false;
    }
    for (size_t i = 0; i < FL_SOURCE_COUNT; ++i) {
        if (registration->source_session[i] == 0) {
            return false;
        }
    }
    return true;
}

bool fl_verifier_init(fl_verifier *v, const fl_config *c,
                      const fl_registration *registration, uint64_t now)
{
    if (v == NULL) {
        return false;
    }
    if (now == 0 || !fl_config_valid(c) || !valid_registration(c, registration)) {
        *v = (fl_verifier){.state = FL_HOLD_FAULT};
        return false;
    }
    *v = (fl_verifier){.config = *c, .registration = *registration, .state = FL_INIT,
                       .ready = true, .last_now_ns = now, .epoch_started_ns = now};
    return true;
}

static void latch(fl_verifier *v, fl_state state)
{
    v->state = state;
    v->recovery_count = 0;
    v->pending = false;
    v->capture_until_ns = 0;
    v->decision_until_ns = 0;
}

static fl_decision decision(const fl_verifier *v, uint64_t now)
{
    return (fl_decision){.version = FL_VERSION, .now_ns = now, .hypothesis = FL_NO_SOURCE,
        .state = v == NULL ? FL_HOLD_FAULT : v->state,
        .epoch = v == NULL ? 0 : v->registration.epoch,
        .recovery_count = v == NULL ? 0 : v->recovery_count};
}

static fl_decision report(fl_decision d, const fl_verifier *v, fl_reason reason)
{
    d.reason = reason;
    if (v != NULL) {
        d.state = v->state;
        d.epoch = v->registration.epoch;
        d.recovery_count = v->recovery_count;
    }
    return d;
}

static fl_reason tick(fl_verifier *v, uint64_t now)
{
    if (v == NULL) {
        return FL_BAD_INPUT;
    }
    if (!v->ready) {
        return FL_BAD_CONFIG;
    }
    if (now == 0 || now < v->last_now_ns) {
        latch(v, FL_HOLD_FAULT);
        return FL_CLOCK;
    }
    v->last_now_ns = now;
    return FL_AGREEMENT;
}

static bool holding(fl_state state)
{
    return state == FL_HOLD_FAULT || state == FL_HOLD_STALE || state == FL_HOLD_AMBIGUOUS;
}

static fl_reason check_observation(const fl_verifier *v, const fl_observation *o,
                                   uint64_t now, fl_source_evidence *e, fl_pose2 *world)
{
    const fl_source i = o->source;
    const fl_config *c = &v->config;
    *e = (fl_source_evidence){.seen = true, .epoch = o->epoch, .session = o->session,
        .sequence = o->sequence, .capture_ns = o->capture_ns, .receipt_ns = o->receipt_ns};
    if (o->capture_ns > 0 && o->capture_ns <= now) {
        e->age_known = true;
        e->age_ns = now - o->capture_ns;
    }
    if (o->version != FL_VERSION) return FL_SCHEMA;
    const fl_frame expected_frame = i == FL_OPTICAL ? FL_CAMERA : FL_WORLD;
    if (o->frame != expected_frame) return FL_FRAME;
    if (o->epoch != v->registration.epoch) return FL_EPOCH;
    if (o->session != v->registration.source_session[i]) return FL_SESSION;
    if (o->capture_ns <= v->epoch_started_ns) return FL_CAPTURE_ORDER;
    if (o->capture_ns > now) return FL_FUTURE;
    if (o->receipt_ns < o->capture_ns || o->receipt_ns > now) return FL_RECEIPT;
    if (o->capture_ns > UINT64_MAX - c->capture_ttl_ns) return FL_CLOCK;
    if (e->age_ns >= c->capture_ttl_ns) return FL_STALE;
    if (o->sequence == 0 || o->sequence <= v->sequence[i]) return FL_SEQUENCE;
    if (o->capture_ns <= v->capture[i]) return FL_CAPTURE_ORDER;
    if (o->valid != 1 || o->has_reference_fit > 1) return FL_INVALID_FLAG;
    if ((i != FL_REFERENCE && o->has_reference_fit != 0) ||
        !bounded(o->reference_fit_residual_m, 0.0,
                 o->has_reference_fit != 0 ? c->max_reference_fit_residual_m : 0.0)) {
        return FL_REFERENCE_FIT;
    }
    if (!valid_pose(c, o->pose)) return FL_INVALID_POSE;
    if (!bounded(o->position_sigma_m, 0.0, c->max_position_sigma_m) ||
        !bounded(o->heading_sigma_rad, 0.0, c->max_heading_sigma_rad)) {
        return FL_UNCERTAINTY;
    }
    const double seconds = (double)e->age_ns / (double)NS_PER_SECOND;
    e->radius_m = c->sigma_multiplier * o->position_sigma_m + c->max_speed_m_s * seconds;
    e->radius_rad = c->sigma_multiplier * o->heading_sigma_rad + c->max_turn_rad_s * seconds;
    if (e->radius_m > c->max_position_radius_m || e->radius_rad > c->max_heading_radius_rad) {
        return FL_UNCERTAINTY;
    }
    const fl_pose2 transform = i == FL_OPTICAL ? v->registration.world_from_camera : fl_se2_identity();
    if (!fl_se2_compose(transform, o->pose, world) || !valid_pose(c, *world)) {
        return FL_INVALID_POSE;
    }
    return FL_AGREEMENT;
}

const fl_witness_calibration fl_survey = {FL_WITNESS_CALIBRATION,
    {{-.60, -.38}, {.75, -.31}, {-.16, .83}}};

uint64_t fl_witness_session(uint64_t epoch)
{
    return epoch ^ UINT64_C(0x8000000000000000);
}

bool fl_require_witness(fl_verifier *v, fl_witness_calibration calibration)
{
    if (!v || !v->ready || v->state != FL_INIT || !calibration.id ||
        v->witness_calibration.id) return false;
    v->witness_calibration = calibration;
    return true;
}

static fl_reason check_witness(const fl_verifier *v, const fl_witness_observation *w,
                              fl_point2 comparison, const fl_source_evidence *encoder,
                              uint64_t oldest, uint64_t newest, uint64_t now, fl_witness_evidence *e)
{
    const fl_witness_calibration *survey = &v->witness_calibration;
    e->required = true;
    if (!w) return FL_WITNESS_MISSING;
    e->seen = true;
    e->calibration = w->calibration;
    if (w->capture_ns <= now) e->age_ns = now - w->capture_ns;
    if (w->version != FL_WITNESS_VERSION || w->source != FL_WITNESS_RANGE_SOURCE ||
        w->calibration != survey->id || w->frame != FL_WITNESS_SURVEY_FRAME || w->valid != 1 ||
        w->epoch != v->registration.epoch || !w->session || w->session != fl_witness_session(w->epoch) ||
        w->capture_ns <= v->epoch_started_ns || w->receipt_ns < w->capture_ns ||
        w->receipt_ns > now || w->capture_ns > UINT64_MAX - v->config.capture_ttl_ns ||
        !isfinite(w->sigma_m) || w->sigma_m <= 0 || w->sigma_m > v->config.max_position_sigma_m) {
        return FL_WITNESS_METADATA;
    }
    if (e->age_ns >= v->config.capture_ttl_ns ||
        (w->capture_ns < oldest && newest - w->capture_ns > v->config.capture_window_ns) ||
        (w->capture_ns > newest && w->capture_ns - oldest > v->config.capture_window_ns)) {
        return FL_WITNESS_STALE;
    }
    if (w->sequence <= v->witness_sequence || w->capture_ns <= v->witness_capture)
        return FL_WITNESS_METADATA;
    for (size_t i = 0; i < FL_WITNESS_LANDMARKS; ++i) {
        fl_point2 a = survey->landmarks[i];
        if (!isfinite(a.x_m) || !isfinite(a.y_m) ||
            fabs(a.x_m) > v->config.max_coordinate_m || fabs(a.y_m) > v->config.max_coordinate_m) {
            return FL_WITNESS_UNOBSERVABLE;
        }
        if (!isfinite(w->ranges_m[i]) || w->ranges_m[i] <= 0 ||
            w->ranges_m[i] > 4 * v->config.max_coordinate_m) return FL_WITNESS_METADATA;
    }
    const fl_point2 a = survey->landmarks[0], b = survey->landmarks[1], c = survey->landmarks[2];
    const double area_twice = (b.x_m-a.x_m)*(c.y_m-a.y_m) - (b.y_m-a.y_m)*(c.x_m-a.x_m);
    if (fabs(area_twice) < .1) return FL_WITNESS_UNOBSERVABLE;

    e->compared = true;
    e->sigma_m = w->sigma_m;
    e->limit_m = encoder->radius_m + v->config.sigma_multiplier * w->sigma_m +
                 v->config.max_speed_m_s * (double)e->age_ns / NS_PER_SECOND +
                 v->config.position_margin_m;
    bool agree = true;
    for (size_t i = 0; i < FL_WITNESS_LANDMARKS; ++i) {
        const fl_point2 anchor = survey->landmarks[i];
        e->expected_m[i] = hypot(comparison.x_m-anchor.x_m, comparison.y_m-anchor.y_m);
        e->measured_m[i] = w->ranges_m[i];
        if (fabs(e->expected_m[i]-e->measured_m[i]) > e->limit_m) agree = false;
    }
    return agree ? FL_AGREEMENT : FL_WITNESS_DISAGREEMENT;
}

static fl_decision reject_set(fl_verifier *v, fl_decision d, fl_reason reason)
{
    fl_state state = FL_HOLD_FAULT;
    if (reason == FL_STALE || reason == FL_MISSING) state = FL_HOLD_STALE;
    if (reason == FL_AMBIGUOUS || reason == FL_WINDOW) state = FL_HOLD_AMBIGUOUS;
    if (reason == FL_WITNESS_MISSING || reason == FL_WITNESS_STALE) state = FL_HOLD_STALE;
    if (reason == FL_WITNESS_DISAGREEMENT || reason == FL_WITNESS_UNOBSERVABLE) state = FL_HOLD_AMBIGUOUS;
    latch(v, state);
    return report(d, v, reason);
}

fl_decision fl_evaluate_witness(fl_verifier *v, const fl_observation *observations,
                               size_t count, const fl_witness_observation *witness, uint64_t now)
{
    fl_decision d = decision(v, now);
    const fl_reason clock = tick(v, now);
    if (clock != FL_AGREEMENT) return report(d, v, clock);
    v->pending = false;
    if (count > FL_SOURCE_COUNT || (count > 0 && observations == NULL)) {
        return reject_set(v, d, FL_BAD_INPUT);
    }
    const fl_observation *by_source[FL_SOURCE_COUNT] = {NULL};
    for (size_t i = 0; i < count; ++i) {
        const fl_source s = observations[i].source;
        if (s >= FL_SOURCE_COUNT) return reject_set(v, d, FL_SOURCE);
        if (by_source[s] != NULL) return reject_set(v, d, FL_DUPLICATE_SOURCE);
        by_source[s] = &observations[i];
    }

    fl_pose2 world[FL_SOURCE_COUNT];
    uint64_t oldest = UINT64_MAX;
    uint64_t newest = 0;
    fl_reason failure = FL_AGREEMENT;
    for (size_t i = 0; i < FL_SOURCE_COUNT; ++i) {
        const fl_observation *o = by_source[i];
        fl_source_evidence *e = &d.sources[i];
        e->reason = o == NULL ? FL_MISSING : check_observation(v, o, now, e, &world[i]);
        if (e->reason != FL_AGREEMENT) {
            if (failure == FL_AGREEMENT) failure = e->reason;
            continue;
        }
        if (o->capture_ns < oldest) oldest = o->capture_ns;
        if (o->capture_ns > newest) newest = o->capture_ns;
    }
    if (failure != FL_AGREEMENT) return reject_set(v, d, failure);
    if (newest - oldest > v->config.capture_window_ns) return reject_set(v, d, FL_WINDOW);
    if (v->capture_until_ns != 0 && now >= v->capture_until_ns) {
        return reject_set(v, d, FL_STALE);
    }

    // Pair order is stable for diagnostics. Source IDs are 0, 1 and 2.
    static const fl_source first[] = {FL_ENCODER, FL_ENCODER, FL_OPTICAL};
    static const fl_source second[] = {FL_OPTICAL, FL_REFERENCE, FL_REFERENCE};
    unsigned agreements = 0;
    for (size_t i = 0; i < FL_PAIR_COUNT; ++i) {
        const fl_source a = first[i], b = second[i];
        fl_pair_evidence *p = &d.pairs[i];
        p->first = a;
        p->second = b;
        p->distance_m = hypot(world[a].translation.x_m - world[b].translation.x_m,
                              world[a].translation.y_m - world[b].translation.y_m);
        if (!fl_angle_distance(world[a].heading_rad, world[b].heading_rad, &p->angle_rad)) {
            return reject_set(v, d, FL_INVALID_POSE);
        }
        p->tolerance_m = d.sources[a].radius_m + d.sources[b].radius_m + v->config.position_margin_m;
        p->tolerance_rad = d.sources[a].radius_rad + d.sources[b].radius_rad + v->config.heading_margin_rad;
        p->compared = true;
        p->agree = p->distance_m <= p->tolerance_m && p->angle_rad <= p->tolerance_rad;
        if (p->agree) ++agreements;
    }
    if (v->witness_calibration.id) {
        d.witness.reason = check_witness(v, witness, world[FL_ENCODER].translation,
                                         &d.sources[FL_ENCODER], oldest, newest, now, &d.witness);
    }
    // One agreeing pair cannot distinguish a singleton fault from a correlated pair.
    if (agreements != FL_PAIR_COUNT) return reject_set(v, d, FL_AMBIGUOUS);
    if (d.witness.required && d.witness.reason != FL_AGREEMENT) return reject_set(v, d, d.witness.reason);
    if (holding(v->state)) return report(d, v, FL_RECOVERY_REQUIRED);
    if (now > UINT64_MAX - v->config.max_decision_age_ns) return reject_set(v, d, FL_CLOCK);

    for (size_t i = 0; i < FL_SOURCE_COUNT; ++i) {
        v->capture[i] = by_source[i]->capture_ns;
        v->sequence[i] = by_source[i]->sequence;
    }
    if (d.witness.required) {
        v->witness_sequence = witness->sequence;
        v->witness_capture = witness->capture_ns;
        if (witness->capture_ns < oldest) oldest = witness->capture_ns;
    }
    v->capture_until_ns = oldest + v->config.capture_ttl_ns;
    v->verified_ns = now;
    v->decision_until_ns = now + v->config.max_decision_age_ns;
    if (v->decision_until_ns > v->capture_until_ns) v->decision_until_ns = v->capture_until_ns;
    d.valid_until_ns = v->decision_until_ns;
    if (v->state == FL_REVALIDATING) {
        if (v->recovery_count < v->config.recovery_sets) ++v->recovery_count;
        return report(d, v, FL_RECOVERY_PENDING);
    }
    v->state = FL_VERIFIED;
    return report(d, v, FL_AGREEMENT);
}

fl_decision fl_evaluate(fl_verifier *v, const fl_observation *observations, size_t count, uint64_t now)
{
    return fl_evaluate_witness(v, observations, count, NULL, now);
}

fl_decision fl_begin_revalidation(fl_verifier *v, const fl_registration *r, uint64_t now)
{
    fl_decision d = decision(v, now);
    const fl_reason clock = tick(v, now);
    if (clock != FL_AGREEMENT) return report(d, v, clock);
    if (!holding(v->state) || !valid_registration(&v->config, r)) {
        return reject_set(v, d, FL_BAD_INPUT);
    }
    if (v->registration.epoch == UINT64_MAX || r->epoch != v->registration.epoch + 1) {
        return reject_set(v, d, FL_EPOCH);
    }
    if (r->motion_session == v->registration.motion_session) return reject_set(v, d, FL_SESSION);
    for (size_t i = 0; i < FL_SOURCE_COUNT; ++i) {
        if (r->source_session[i] == v->registration.source_session[i]) {
            return reject_set(v, d, FL_SESSION);
        }
    }
    const fl_config config = v->config;
    const fl_witness_calibration survey = v->witness_calibration;
    if (!fl_verifier_init(v, &config, r, now)) return report(d, v, FL_BAD_INPUT);
    v->witness_calibration = survey;
    v->state = FL_REVALIDATING;
    return report(d, v, FL_RECOVERY_PENDING);
}

fl_decision fl_finish_revalidation(fl_verifier *v, uint64_t now)
{
    fl_decision d = decision(v, now);
    const fl_reason clock = tick(v, now);
    if (clock != FL_AGREEMENT) return report(d, v, clock);
    if (v->state != FL_REVALIDATING) return report(d, v, FL_RECOVERY_REQUIRED);
    if (v->capture_until_ns != 0 && now >= v->capture_until_ns) {
        return reject_set(v, d, FL_STALE);
    }
    if (v->recovery_count < v->config.recovery_sets) return report(d, v, FL_RECOVERY_PENDING);
    if (now >= v->decision_until_ns) return reject_set(v, d, FL_STALE);
    v->state = FL_VERIFIED;
    d.valid_until_ns = v->decision_until_ns;
    return report(d, v, FL_RECOVERED);
}

static fl_reason motion_status(fl_verifier *v, const fl_motion *m, uint64_t now)
{
    const fl_reason clock = tick(v, now);
    if (clock != FL_AGREEMENT) return clock;
    if (v->state == FL_INIT) return FL_STARTUP;
    if (v->state == FL_REVALIDATING) return FL_RECOVERY_PENDING;
    if (v->state != FL_VERIFIED) return FL_RECOVERY_REQUIRED;
    if (now >= v->decision_until_ns) {
        latch(v, FL_HOLD_STALE);
        return FL_STALE;
    }
    if (m == NULL) return FL_BAD_INPUT;
    if (m->version != FL_VERSION) return FL_SCHEMA;
    if (m->epoch != v->registration.epoch) return FL_EPOCH;
    if (m->session != v->registration.motion_session) return FL_SESSION;
    if (m->id == 0) return FL_COMMAND_ORDER;
    if (m->created_ns < v->verified_ns || m->created_ns > now ||
        m->expires_ns <= m->created_ns ||
        m->expires_ns - m->created_ns > v->config.max_decision_age_ns ||
        m->duration_ns == 0 || m->duration_ns > v->config.capture_ttl_ns ||
        !valid_pose(&v->config, m->delta)) {
        return FL_COMMAND;
    }
    if (now >= m->expires_ns) return FL_EXPIRED;
    const double seconds = (double)m->duration_ns / (double)NS_PER_SECOND;
    if (hypot(m->delta.translation.x_m, m->delta.translation.y_m) > v->config.max_speed_m_s * seconds ||
        fabs(m->delta.heading_rad) > v->config.max_turn_rad_s * seconds) {
        return FL_COMMAND;
    }
    return FL_AGREEMENT;
}

fl_decision fl_authorize(fl_verifier *v, const fl_motion *m, uint64_t now)
{
    fl_decision d = decision(v, now);
    if (m != NULL) d.command = *m;
    const fl_reason reason = motion_status(v, m, now);
    if (v != NULL) v->pending = false;
    if (reason != FL_AGREEMENT) return report(d, v, reason);
    if (m->id <= v->last_command) return report(d, v, FL_COMMAND_ORDER);
    v->last_command = m->id;
    v->pending = true;
    v->pending_command = *m;
    v->pending_until_ns = m->expires_ns < v->decision_until_ns ? m->expires_ns : v->decision_until_ns;
    d.allow = true;
    d.valid_until_ns = v->pending_until_ns;
    return report(d, v, FL_GRANTED);
}

static bool same_motion(const fl_motion *a, const fl_motion *b)
{
    return a->version == b->version && a->epoch == b->epoch && a->session == b->session &&
           a->id == b->id && a->created_ns == b->created_ns && a->expires_ns == b->expires_ns &&
           a->duration_ns == b->duration_ns && a->delta.translation.x_m == b->delta.translation.x_m &&
           a->delta.translation.y_m == b->delta.translation.y_m && a->delta.heading_rad == b->delta.heading_rad;
}

fl_decision fl_consume(fl_verifier *v, const fl_motion *m, uint64_t now)
{
    fl_decision d = decision(v, now);
    if (m != NULL) d.command = *m;
    const fl_reason reason = motion_status(v, m, now);
    const bool pending = v != NULL && v->pending;
    if (v != NULL) v->pending = false;
    if (reason != FL_AGREEMENT) return report(d, v, reason);
    if (!pending || !same_motion(m, &v->pending_command)) return report(d, v, FL_COMMAND_ORDER);
    d.allow = true;
    d.valid_until_ns = v->pending_until_ns;
    return report(d, v, FL_CONSUMED);
}

const char *fl_reason_name(fl_reason reason)
{
    static const char *const names[] = {
        "AGREEMENT", "STARTUP", "BAD_INPUT", "BAD_CONFIG", "CLOCK", "SCHEMA",
        "SOURCE", "FRAME", "EPOCH", "SESSION", "SEQUENCE", "CAPTURE_ORDER",
        "FUTURE", "RECEIPT", "STALE", "WINDOW", "INVALID_POSE", "INVALID_FLAG",
        "UNCERTAINTY", "REFERENCE_FIT", "MISSING", "DUPLICATE_SOURCE",
        "OUTLIER_HYPOTHESIS", "AMBIGUOUS", "RECOVERY_REQUIRED", "RECOVERY_PENDING",
        "RECOVERED", "COMMAND", "COMMAND_ORDER", "EXPIRED", "GRANTED", "CONSUMED",
        "WITNESS_MISSING", "WITNESS_METADATA", "WITNESS_STALE", "WITNESS_UNOBSERVABLE",
        "WITNESS_DISAGREEMENT"
    };
    return reason < sizeof names / sizeof names[0] ? names[reason] : "UNKNOWN";
}

const char *fl_state_name(fl_state state)
{
    static const char *const names[] = {
        "INIT", "VERIFIED", "HOLD_FAULT", "HOLD_STALE", "HOLD_AMBIGUOUS", "REVALIDATING"
    };
    return state < sizeof names / sizeof names[0] ? names[state] : "UNKNOWN";
}
