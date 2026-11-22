#include "verifier.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

#define MS(value) (UINT64_C(1000000) * (value))
static const double pi = 3.14159265358979323846;
static const fl_config config = {
    .version = FL_VERSION, .recovery_sets = 2, .capture_ttl_ns = MS(150),
    .capture_window_ns = MS(40), .max_decision_age_ns = MS(20), .sigma_multiplier = 3.0,
    .max_position_sigma_m = 0.015, .max_heading_sigma_rad = 0.03,
    .max_speed_m_s = 0.2, .max_turn_rad_s = 0.5, .position_margin_m = 0.005,
    .heading_margin_rad = 0.01, .max_position_radius_m = 0.075, .max_heading_radius_rad = 0.165,
    .max_reference_fit_residual_m = 0.02, .max_coordinate_m = 100.0,
    .max_input_heading_rad = 12.566370614359172
};

static fl_registration registration(uint64_t epoch)
{
    return (fl_registration){FL_VERSION, epoch, {epoch * 10 + 1, epoch * 10 + 2, epoch * 10 + 3},
                              epoch * 10 + 4, {{0, 0}, 0}};
}

static void samples(fl_observation out[3], uint64_t epoch, uint64_t seq, uint64_t now)
{
    for (fl_source i = 0; i < FL_SOURCE_COUNT; ++i) {
        out[i] = (fl_observation){.version = FL_VERSION, .source = i,
            .frame = i == FL_OPTICAL ? FL_CAMERA : FL_WORLD, .valid = 1,
            .epoch = epoch, .session = epoch * 10 + 1 + i, .sequence = seq,
            .capture_ns = now - MS(10), .receipt_ns = now,
            .pose = {{1.0, 2.0}, 0.1}, .position_sigma_m = 0.005, .heading_sigma_rad = 0.01};
    }
}

static bool initialize(fl_verifier *v, fl_observation out[3])
{
    const fl_registration r = registration(1);
    samples(out, 1, 1, MS(1000));
    return fl_verifier_init(v, &config, &r, MS(1));
}

static fl_motion command(uint64_t epoch, uint64_t id, uint64_t now)
{
    return (fl_motion){FL_VERSION, epoch, epoch * 10 + 4, id, now, now + MS(10),
                       MS(40), {{0.004, 0}, 0.01}};
}

static bool near(double actual, double expected)
{
    return fabs(actual - expected) < 1e-12;
}

static bool expect(fl_decision d, fl_state state, fl_reason reason)
{
    if (d.state == state && d.reason == reason && !d.allow) return true;
    fprintf(stderr, "Expected %s/%s HOLD, got %s/%s %s\n",
            fl_state_name(state), fl_reason_name(reason), fl_state_name(d.state),
            fl_reason_name(d.reason), d.allow ? "ALLOW" : "HOLD");
    return false;
}

#define SETUP fl_verifier v; fl_observation o[3]; CHECK(initialize(&v, o))
#define EVALUATE fl_evaluate(&v, o, 3, MS(1000))
#define CASE(name, ...) static bool name(void) { __VA_ARGS__; return true; }
#define REJECT(name, change, state, reason) \
    CASE(name, SETUP; change; CHECK(expect(EVALUATE, state, reason)))

CASE(identity_api,
    fl_point2 result;
    CHECK(fl_se2_apply(fl_se2_identity(), (fl_point2){2.0, -4.0}, &result));
    CHECK(near(result.x_m, 2.0) && near(result.y_m, -4.0)))

CASE(angle_distance,
    double result = -1;
    CHECK(fl_angle_distance(pi - 0.01, -pi + 0.01, &result) && near(result, 0.02));
    CHECK(fl_angle_distance(0.0, pi, &result) && near(result, pi));
    CHECK(!fl_angle_distance(INFINITY, 0.0, &result) && near(result, pi)))

CASE(camera_conversion,
    fl_verifier v;
    fl_observation o[3];
    fl_registration r = registration(1);
    r.world_from_camera = (fl_pose2){{3.0, 1.0}, pi / 2.0};
    CHECK(fl_verifier_init(&v, &config, &r, MS(1)));
    samples(o, 1, 1, MS(1000));
    // R90(1, 2) + (3, 1) = (1, 2). A -90 degree pose becomes 0 degrees.
    o[FL_OPTICAL].pose.heading_rad = -pi / 2.0;
    o[FL_ENCODER].pose.heading_rad = o[FL_REFERENCE].pose.heading_rad = 0.0;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_VERIFIED, FL_AGREEMENT));
    CHECK(near(d.pairs[0].distance_m, 0.0) && near(d.pairs[0].angle_rad, 0.0)))

CASE(agreement,
    SETUP;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_VERIFIED, FL_AGREEMENT));
    CHECK(d.valid_until_ns == MS(1020) && d.sources[0].age_ns == MS(10));
    CHECK(near(d.sources[0].radius_m, 0.017) && near(d.pairs[0].tolerance_m, 0.039));
    CHECK(near(d.pairs[0].tolerance_rad, 0.08) && d.pairs[2].agree))

CASE(noise_and_source_order,
    SETUP;
    o[1].pose.translation.x_m -= 0.006;
    o[2].pose.translation.y_m += 0.004;
    const fl_observation temp = o[0]; o[0] = o[2]; o[2] = temp;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_VERIFIED, FL_AGREEMENT));
    CHECK(near(d.pairs[1].distance_m, 0.004) && near(d.pairs[2].distance_m, sqrt(0.000052))))

CASE(heading_wrap_set,
    SETUP;
    o[0].pose.heading_rad = o[2].pose.heading_rad = pi - 0.01;
    o[1].pose.heading_rad = -pi + 0.01;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_VERIFIED, FL_AGREEMENT));
    CHECK(near(d.pairs[0].angle_rad, 0.02)))

CASE(heading_disagreement,
    SETUP;
    o[1].pose.heading_rad = 0.5;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_AMBIGUOUS, FL_AMBIGUOUS) && d.hypothesis == FL_NO_SOURCE);
    CHECK(near(d.pairs[0].distance_m, 0.0) && near(d.pairs[0].angle_rad, 0.4)))

CASE(registration_shift,
    fl_verifier v; fl_observation o[3];
    fl_registration r = registration(1);
    r.world_from_camera.translation.x_m = 0.2;
    CHECK(fl_verifier_init(&v, &config, &r, MS(1)));
    samples(o, 1, 1, MS(1000));
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_AMBIGUOUS, FL_AMBIGUOUS) && d.hypothesis == FL_NO_SOURCE);
    CHECK(!d.pairs[0].agree && d.pairs[1].agree && !d.pairs[2].agree);
    CHECK(near(d.pairs[0].distance_m, 0.2) && near(d.pairs[0].tolerance_m, 0.039)))

CASE(encoder_outlier,
    SETUP; o[0].pose.translation.y_m -= 0.2;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_AMBIGUOUS, FL_AMBIGUOUS) && d.hypothesis == FL_NO_SOURCE))

CASE(reference_outlier,
    SETUP; o[2].pose.translation.y_m += 0.2;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_AMBIGUOUS, FL_AMBIGUOUS) && d.hypothesis == FL_NO_SOURCE))

CASE(three_way,
    SETUP; o[1].pose.translation.x_m += 0.2; o[2].pose.translation.y_m += 0.2;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_AMBIGUOUS, FL_AMBIGUOUS) && d.hypothesis == FL_NO_SOURCE);
    CHECK(!d.pairs[0].agree && !d.pairs[1].agree && !d.pairs[2].agree))

CASE(two_agreeing_edges,
    SETUP; o[1].pose.translation.x_m += 0.03; o[2].pose.translation.x_m -= 0.03;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_AMBIGUOUS, FL_AMBIGUOUS) && d.hypothesis == FL_NO_SOURCE);
    CHECK(d.pairs[0].agree && d.pairs[1].agree && !d.pairs[2].agree))

CASE(two_correlated_errors,
    SETUP; o[1].pose.translation.x_m += 0.2; o[2].pose.translation.x_m += 0.2;
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_AMBIGUOUS, FL_AMBIGUOUS) && d.hypothesis == FL_NO_SOURCE);
    const fl_motion m = command(1, 1, MS(1000));
    CHECK(!fl_authorize(&v, &m, MS(1000)).allow))

CASE(common_mode_unobservable,
    SETUP; for (size_t i = 0; i < 3; ++i) o[i].pose.translation.x_m += 5.0;
    const fl_decision d = EVALUATE;
    const fl_motion m = command(1, 1, MS(1000));
    CHECK(expect(d, FL_VERIFIED, FL_AGREEMENT) && d.hypothesis == FL_NO_SOURCE);
    CHECK(near(d.pairs[0].distance_m, 0.0) && fl_authorize(&v, &m, MS(1000)).allow))

CASE(missing,
    SETUP;
    const fl_decision d = fl_evaluate(&v, o, 2, MS(1000));
    CHECK(expect(d, FL_HOLD_STALE, FL_MISSING) && d.sources[2].reason == FL_MISSING))

REJECT(occlusion, o[1].valid = 0, FL_HOLD_FAULT, FL_INVALID_FLAG)
REJECT(invalid_flag, o[2].has_reference_fit = 2, FL_HOLD_FAULT, FL_INVALID_FLAG)
REJECT(reference_fit, o[2].has_reference_fit = 1; o[2].reference_fit_residual_m = 0.04,
       FL_HOLD_FAULT, FL_REFERENCE_FIT)
REJECT(unexpected_fit, o[0].has_reference_fit = 1, FL_HOLD_FAULT, FL_REFERENCE_FIT)

CASE(frozen_source,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    fl_observation next[3]; samples(next, 1, 2, MS(1040)); next[2] = o[2];
    CHECK(expect(fl_evaluate(&v, next, 3, MS(1040)), FL_HOLD_FAULT, FL_SEQUENCE)))

CASE(stale_recent_delivery,
    SETUP; o[1].capture_ns = MS(850);
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_STALE, FL_STALE));
    CHECK(d.sources[1].age_known && d.sources[1].age_ns == MS(150) &&
          d.sources[1].receipt_ns == MS(1000)))

CASE(fresh_capture,
    SETUP; o[1].capture_ns = MS(1000);
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_VERIFIED, FL_AGREEMENT));
    CHECK(d.sources[1].age_known && d.sources[1].age_ns == 0 &&
          near(d.sources[1].radius_m, 0.015)))

CASE(future_capture,
    SETUP; o[1].capture_ns = MS(1001);
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_FAULT, FL_FUTURE) && !d.sources[1].age_known))

REJECT(receipt_order, o[1].receipt_ns = MS(989), FL_HOLD_FAULT, FL_RECEIPT)
REJECT(receipt_future, o[1].receipt_ns = MS(1001), FL_HOLD_FAULT, FL_RECEIPT)
REJECT(zero_capture, o[0].capture_ns = 0, FL_HOLD_FAULT, FL_CAPTURE_ORDER)
REJECT(window, o[1].capture_ns = MS(949), FL_HOLD_AMBIGUOUS, FL_WINDOW)

CASE(expiry_overflow,
    SETUP; samples(o, 1, 1, UINT64_MAX - 1);
    CHECK(expect(fl_evaluate(&v, o, 3, UINT64_MAX - 1), FL_HOLD_FAULT, FL_CLOCK)))

CASE(decision_overflow,
    SETUP; samples(o, 1, 1, UINT64_MAX - 1);
    for (size_t i = 0; i < 3; ++i) o[i].capture_ns = UINT64_MAX - MS(150);
    CHECK(expect(fl_evaluate(&v, o, 3, UINT64_MAX - 1), FL_HOLD_FAULT, FL_CLOCK)))

CASE(clock_reversal,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    const fl_motion m = command(1, 1, MS(1000));
    CHECK(expect(fl_authorize(&v, &m, MS(999)), FL_HOLD_FAULT, FL_CLOCK)))

REJECT(wrong_epoch, o[0].epoch = 2, FL_HOLD_FAULT, FL_EPOCH)
REJECT(source_restart, o[0].session = 50, FL_HOLD_FAULT, FL_SESSION)
REJECT(duplicate_source, o[1].source = FL_ENCODER, FL_HOLD_FAULT, FL_DUPLICATE_SOURCE)
REJECT(bad_source, o[1].source = UINT32_MAX, FL_HOLD_FAULT, FL_SOURCE)
REJECT(bad_frame, o[1].frame = FL_WORLD, FL_HOLD_FAULT, FL_FRAME)
REJECT(bad_schema, o[1].version = 2, FL_HOLD_FAULT, FL_SCHEMA)
REJECT(nan_pose, o[0].pose.translation.x_m = NAN, FL_HOLD_FAULT, FL_INVALID_POSE)
REJECT(infinite_pose, o[1].pose.heading_rad = -INFINITY, FL_HOLD_FAULT, FL_INVALID_POSE)
REJECT(huge_pose, o[0].pose.translation.y_m = DBL_MAX, FL_HOLD_FAULT, FL_INVALID_POSE)
REJECT(negative_sigma, o[0].heading_sigma_rad = -0.001, FL_HOLD_FAULT, FL_UNCERTAINTY)
REJECT(infinite_sigma, o[0].position_sigma_m = INFINITY, FL_HOLD_FAULT, FL_UNCERTAINTY)
REJECT(position_sigma_ceiling, o[1].position_sigma_m = 0.02, FL_HOLD_FAULT, FL_UNCERTAINTY)

CASE(uncertainty_growth_ceiling,
    SETUP;
    fl_config c = config;
    c.max_position_radius_m = 0.05;
    const fl_registration r = registration(1);
    CHECK(fl_verifier_init(&v, &c, &r, MS(1)));
    o[1].position_sigma_m = 0.015; o[1].capture_ns = MS(960);
    const fl_decision d = EVALUATE;
    CHECK(expect(d, FL_HOLD_FAULT, FL_UNCERTAINTY) && near(d.sources[1].radius_m, 0.053)))

CASE(config_invalid,
    SETUP;
    fl_config c = config;
    c.max_decision_age_ns = MS(151);
    CHECK(!fl_config_valid(&c));
    c = config; c.max_heading_radius_rad = 2.0;
    CHECK(!fl_config_valid(&c));
    c = config; c.capture_ttl_ns = 0;
    CHECK(!fl_config_valid(&c));
    c = config; c.sigma_multiplier = NAN;
    const fl_registration r = registration(1);
    CHECK(!fl_verifier_init(&v, &c, &r, MS(1)));
    CHECK(expect(EVALUATE, FL_HOLD_FAULT, FL_BAD_CONFIG)))

CASE(null_arguments,
    SETUP;
    CHECK(!fl_config_valid(NULL));
    CHECK(!fl_verifier_init(NULL, &config, NULL, 1));
    CHECK(expect(fl_evaluate(NULL, o, 3, 1), FL_HOLD_FAULT, FL_BAD_INPUT));
    CHECK(expect(fl_evaluate(&v, NULL, 3, MS(1000)), FL_HOLD_FAULT, FL_BAD_INPUT)))

CASE(invalid_registration,
    SETUP; fl_registration r = registration(1);
    r.world_from_camera.heading_rad = INFINITY;
    CHECK(!fl_verifier_init(&v, &config, &r, MS(1)));
    CHECK(expect(EVALUATE, FL_HOLD_FAULT, FL_BAD_CONFIG)))

CASE(duplicate_sequence,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    samples(o, 1, 1, MS(1040));
    CHECK(expect(fl_evaluate(&v, o, 3, MS(1040)), FL_HOLD_FAULT, FL_SEQUENCE)))

CASE(out_of_order_sequence,
    SETUP; o[2].sequence = 9;
    CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    samples(o, 1, 2, MS(1040));
    CHECK(expect(fl_evaluate(&v, o, 3, MS(1040)), FL_HOLD_FAULT, FL_SEQUENCE)))

CASE(repeated_capture,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    samples(o, 1, 2, MS(1020)); o[2].capture_ns = MS(990);
    CHECK(expect(fl_evaluate(&v, o, 3, MS(1020)), FL_HOLD_FAULT, FL_CAPTURE_ORDER)))

CASE(stream_gap,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    samples(o, 1, 2, MS(1140));
    CHECK(expect(fl_evaluate(&v, o, 3, MS(1140)), FL_HOLD_STALE, FL_STALE)))

static bool start_recovery(fl_verifier *v, fl_observation o[3])
{
    if (!initialize(v, o)) return false;
    o[1].valid = 0;
    if (!expect(fl_evaluate(v, o, 3, MS(1000)), FL_HOLD_FAULT, FL_INVALID_FLAG)) return false;
    const fl_registration r = registration(2);
    return expect(fl_begin_revalidation(v, &r, MS(1001)), FL_REVALIDATING, FL_RECOVERY_PENDING);
}

CASE(init_holds,
    SETUP; const fl_motion m = command(1, 1, MS(1000));
    CHECK(expect(fl_authorize(&v, &m, MS(1000)), FL_INIT, FL_STARTUP)))

CASE(fault_latches,
    SETUP; o[0].valid = 0;
    CHECK(expect(EVALUATE, FL_HOLD_FAULT, FL_INVALID_FLAG));
    samples(o, 1, 2, MS(1040));
    CHECK(expect(fl_evaluate(&v, o, 3, MS(1040)), FL_HOLD_FAULT, FL_RECOVERY_REQUIRED));
    const fl_motion m = command(1, 1, MS(1040));
    CHECK(expect(fl_authorize(&v, &m, MS(1040)), FL_HOLD_FAULT, FL_RECOVERY_REQUIRED)))

CASE(old_epoch_replay,
    SETUP; CHECK(start_recovery(&v, o));
    samples(o, 1, 3, MS(1040));
    CHECK(expect(fl_evaluate(&v, o, 3, MS(1040)), FL_HOLD_FAULT, FL_EPOCH)))

CASE(uncertified_new_epoch,
    SETUP; CHECK(expect(fl_evaluate(&v, o, 0, MS(1000)), FL_HOLD_STALE, FL_MISSING));
    fl_registration r = registration(2);
    r.source_session[1] = v.registration.source_session[1];
    CHECK(expect(fl_begin_revalidation(&v, &r, MS(1001)), FL_HOLD_FAULT, FL_SESSION)))

CASE(recovery_requires_multiple_and_explicit_finish,
    SETUP; CHECK(start_recovery(&v, o));
    samples(o, 2, 1, MS(1040));
    CHECK(fl_evaluate(&v, o, 3, MS(1040)).recovery_count == 1);
    CHECK(expect(fl_finish_revalidation(&v, MS(1040)), FL_REVALIDATING, FL_RECOVERY_PENDING));
    samples(o, 2, 2, MS(1080));
    const fl_decision d = fl_evaluate(&v, o, 3, MS(1080));
    CHECK(expect(d, FL_REVALIDATING, FL_RECOVERY_PENDING) && d.recovery_count == 2);
    const fl_motion m = command(2, 1, MS(1080));
    CHECK(!fl_authorize(&v, &m, MS(1080)).allow);
    CHECK(expect(fl_finish_revalidation(&v, MS(1080)), FL_VERIFIED, FL_RECOVERED));
    CHECK(fl_authorize(&v, &m, MS(1080)).allow))

CASE(recovery_rejects_duplicates,
    SETUP; CHECK(start_recovery(&v, o));
    samples(o, 2, 1, MS(1040));
    CHECK(fl_evaluate(&v, o, 3, MS(1040)).recovery_count == 1);
    CHECK(expect(fl_evaluate(&v, o, 3, MS(1040)), FL_HOLD_FAULT, FL_SEQUENCE)))

CASE(recovery_expired,
    SETUP; CHECK(start_recovery(&v, o));
    samples(o, 2, 1, MS(1040)); (void)fl_evaluate(&v, o, 3, MS(1040));
    samples(o, 2, 2, MS(1080)); (void)fl_evaluate(&v, o, 3, MS(1080));
    CHECK(expect(fl_finish_revalidation(&v, MS(1100)), FL_HOLD_STALE, FL_STALE)))

CASE(command_exact_once,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    const fl_motion m = command(1, 2, MS(1000));
    const fl_decision d = fl_authorize(&v, &m, MS(1000));
    CHECK(d.allow && d.reason == FL_GRANTED && d.epoch == 1 && d.command.id == 2 &&
          d.valid_until_ns == MS(1010));
    CHECK(fl_consume(&v, &m, MS(1001)).reason == FL_CONSUMED);
    CHECK(expect(fl_consume(&v, &m, MS(1001)), FL_VERIFIED, FL_COMMAND_ORDER));
    CHECK(expect(fl_authorize(&v, &m, MS(1001)), FL_VERIFIED, FL_COMMAND_ORDER)))

CASE(command_payload_mismatch,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    fl_motion m = command(1, 1, MS(1000));
    CHECK(fl_authorize(&v, &m, MS(1000)).allow);
    m.delta.translation.x_m += 0.001;
    CHECK(expect(fl_consume(&v, &m, MS(1001)), FL_VERIFIED, FL_COMMAND_ORDER)))

CASE(command_out_of_order,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    fl_motion m = command(1, 10, MS(1000));
    CHECK(fl_authorize(&v, &m, MS(1000)).allow);
    m.id = 9;
    CHECK(expect(fl_authorize(&v, &m, MS(1000)), FL_VERIFIED, FL_COMMAND_ORDER)))

CASE(command_expired,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    const fl_motion m = command(1, 1, MS(1000));
    CHECK(fl_authorize(&v, &m, MS(1000)).allow);
    CHECK(expect(fl_consume(&v, &m, MS(1010)), FL_VERIFIED, FL_EXPIRED)))

CASE(verification_expired,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    const fl_motion m = command(1, 1, MS(1020));
    CHECK(expect(fl_authorize(&v, &m, MS(1020)), FL_HOLD_STALE, FL_STALE)))

CASE(grant_capture_bound,
    SETUP;
    for (size_t i = 0; i < 3; ++i) o[i].capture_ns = MS(855);
    CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    const fl_motion m = command(1, 1, MS(1000));
    const fl_decision d = fl_authorize(&v, &m, MS(1000));
    CHECK(d.allow && d.valid_until_ns == MS(1005));
    CHECK(expect(fl_consume(&v, &m, MS(1005)), FL_HOLD_STALE, FL_STALE)))

CASE(command_old_epoch,
    SETUP; CHECK(start_recovery(&v, o));
    samples(o, 2, 1, MS(1040)); (void)fl_evaluate(&v, o, 3, MS(1040));
    samples(o, 2, 2, MS(1080)); (void)fl_evaluate(&v, o, 3, MS(1080));
    CHECK(expect(fl_finish_revalidation(&v, MS(1080)), FL_VERIFIED, FL_RECOVERED));
    const fl_motion old = command(1, 1, MS(1080));
    CHECK(expect(fl_authorize(&v, &old, MS(1080)), FL_VERIFIED, FL_EPOCH));
    fl_motion wrong_session = command(2, 1, MS(1080)); wrong_session.session = old.session;
    CHECK(expect(fl_authorize(&v, &wrong_session, MS(1080)), FL_VERIFIED, FL_SESSION)))

CASE(command_speed,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    fl_motion m = command(1, 1, MS(1000)); m.delta.translation.x_m = 0.009;
    CHECK(expect(fl_authorize(&v, &m, MS(1000)), FL_VERIFIED, FL_COMMAND)))

CASE(grant_invalidated_by_fault,
    SETUP; CHECK(expect(EVALUATE, FL_VERIFIED, FL_AGREEMENT));
    const fl_motion m = command(1, 1, MS(1000));
    CHECK(fl_authorize(&v, &m, MS(1000)).allow);
    CHECK(expect(fl_evaluate(&v, o, 0, MS(1001)), FL_HOLD_STALE, FL_MISSING));
    CHECK(expect(fl_consume(&v, &m, MS(1001)), FL_HOLD_STALE, FL_RECOVERY_REQUIRED)))

int main(void)
{
#define TEST(fn) {#fn, fn}
    const struct { const char *name; bool (*run)(void); } cases[] = {
        TEST(identity_api), TEST(angle_distance), TEST(camera_conversion), TEST(agreement),
        TEST(noise_and_source_order), TEST(heading_wrap_set), TEST(heading_disagreement),
        TEST(registration_shift), TEST(encoder_outlier), TEST(reference_outlier), TEST(three_way),
        TEST(two_agreeing_edges), TEST(two_correlated_errors), TEST(common_mode_unobservable),
        TEST(missing), TEST(occlusion), TEST(invalid_flag), TEST(reference_fit), TEST(unexpected_fit),
        TEST(frozen_source), TEST(stale_recent_delivery), TEST(fresh_capture), TEST(future_capture),
        TEST(receipt_order), TEST(receipt_future), TEST(zero_capture), TEST(window),
        TEST(expiry_overflow), TEST(decision_overflow), TEST(clock_reversal), TEST(wrong_epoch),
        TEST(source_restart), TEST(duplicate_source), TEST(bad_source), TEST(bad_frame), TEST(bad_schema),
        TEST(nan_pose), TEST(infinite_pose), TEST(huge_pose), TEST(negative_sigma), TEST(infinite_sigma),
        TEST(position_sigma_ceiling), TEST(uncertainty_growth_ceiling), TEST(config_invalid),
        TEST(null_arguments), TEST(invalid_registration), TEST(duplicate_sequence),
        TEST(out_of_order_sequence), TEST(repeated_capture), TEST(stream_gap), TEST(init_holds),
        TEST(fault_latches), TEST(old_epoch_replay), TEST(uncertified_new_epoch),
        TEST(recovery_requires_multiple_and_explicit_finish), TEST(recovery_rejects_duplicates),
        TEST(recovery_expired), TEST(command_exact_once), TEST(command_payload_mismatch),
        TEST(command_out_of_order), TEST(command_expired), TEST(verification_expired),
        TEST(grant_capture_bound), TEST(command_old_epoch), TEST(command_speed),
        TEST(grant_invalidated_by_fault)
    };
    const size_t total = sizeof cases / sizeof cases[0];
    size_t passed = 0;
    for (size_t i = 0; i < total; ++i) {
        const bool ok = cases[i].run();
        printf("%s %s\n", ok ? "PASS" : "FAIL", cases[i].name);
        if (ok) ++passed;
    }
    printf("%zu/%zu verifier cases passed\n", passed, total);
    return passed == total ? 0 : 1;
}
