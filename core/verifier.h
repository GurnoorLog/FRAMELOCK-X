#ifndef FRAMELOCK_VERIFIER_H
#define FRAMELOCK_VERIFIER_H

#include "se2.h"
#include <stddef.h>
#include <stdint.h>

enum { FL_VERSION = 1, FL_SOURCE_COUNT = 3, FL_PAIR_COUNT = 3 };
typedef uint32_t fl_source;
enum { FL_ENCODER = 0, FL_OPTICAL, FL_REFERENCE, FL_NO_SOURCE };
typedef uint32_t fl_frame;
enum { FL_WORLD = 1, FL_CAMERA };
typedef uint32_t fl_state;
enum { FL_INIT, FL_VERIFIED, FL_HOLD_FAULT, FL_HOLD_STALE, FL_HOLD_AMBIGUOUS, FL_REVALIDATING };
typedef uint32_t fl_reason;
enum {
    FL_AGREEMENT, FL_STARTUP, FL_BAD_INPUT, FL_BAD_CONFIG, FL_CLOCK, FL_SCHEMA,
    FL_SOURCE, FL_FRAME, FL_EPOCH, FL_SESSION, FL_SEQUENCE, FL_CAPTURE_ORDER,
    FL_FUTURE, FL_RECEIPT, FL_STALE, FL_WINDOW, FL_INVALID_POSE, FL_INVALID_FLAG,
    FL_UNCERTAINTY, FL_REFERENCE_FIT, FL_MISSING, FL_DUPLICATE_SOURCE,
    FL_OUTLIER, FL_AMBIGUOUS, FL_RECOVERY_REQUIRED, FL_RECOVERY_PENDING,
    FL_RECOVERED, FL_COMMAND, FL_COMMAND_ORDER, FL_EXPIRED, FL_GRANTED, FL_CONSUMED,
    FL_WITNESS_MISSING, FL_WITNESS_METADATA, FL_WITNESS_STALE, FL_WITNESS_UNOBSERVABLE,
    FL_WITNESS_DISAGREEMENT
};

enum { FL_WITNESS_VERSION = 1, FL_WITNESS_RANGE_SOURCE = 4, FL_WITNESS_SURVEY_FRAME = 3,
       FL_WITNESS_CALIBRATION = 1, FL_WITNESS_LANDMARKS = 3 };

typedef struct {
    uint64_t id;
    fl_point2 landmarks[FL_WITNESS_LANDMARKS];
} fl_witness_calibration;

typedef struct {
    uint64_t version, source, calibration, frame, valid;
    uint64_t epoch, session, sequence, capture_ns, receipt_ns;
    double ranges_m[FL_WITNESS_LANDMARKS], sigma_m;
} fl_witness_observation;

typedef struct {
    bool required, compared, seen;
    fl_reason reason;
    uint64_t age_ns, calibration;
    double sigma_m;
    double expected_m[FL_WITNESS_LANDMARKS], measured_m[FL_WITNESS_LANDMARKS], limit_m;
} fl_witness_evidence;

/* These structures are in-process values. All times use one injected monotonic clock. */
typedef struct {
    uint32_t version;
    uint32_t recovery_sets;
    uint64_t capture_ttl_ns, capture_window_ns, max_decision_age_ns;
    double sigma_multiplier, max_position_sigma_m, max_heading_sigma_rad;
    double max_speed_m_s, max_turn_rad_s, position_margin_m, heading_margin_rad;
    double max_position_radius_m, max_heading_radius_rad, max_reference_fit_residual_m;
    double max_coordinate_m, max_input_heading_rad;
} fl_config;

typedef struct {
    uint32_t version;
    uint64_t epoch;
    uint64_t source_session[FL_SOURCE_COUNT];
    uint64_t motion_session;
    fl_pose2 world_from_camera;
} fl_registration;

typedef struct {
    uint32_t version;
    fl_source source;
    fl_frame frame;
    uint32_t valid, has_reference_fit;
    uint64_t epoch, session, sequence, capture_ns, receipt_ns;
    fl_pose2 pose;
    double position_sigma_m, heading_sigma_rad, reference_fit_residual_m;
} fl_observation;

typedef struct {
    uint32_t version;
    uint64_t epoch, session, id, created_ns, expires_ns, duration_ns;
    fl_pose2 delta;
} fl_motion;

typedef struct {
    bool seen, age_known;
    fl_reason reason;
    uint64_t epoch, session, sequence, age_ns, capture_ns, receipt_ns;
    double radius_m, radius_rad;
} fl_source_evidence;

typedef struct {
    fl_source first, second;
    bool compared, agree;
    double distance_m, angle_rad, tolerance_m, tolerance_rad;
} fl_pair_evidence;

typedef struct {
    uint32_t version;
    fl_state state;
    fl_reason reason;
    bool allow;
    fl_source hypothesis;
    uint32_t recovery_count;
    uint64_t now_ns, epoch, valid_until_ns;
    fl_motion command;
    fl_source_evidence sources[FL_SOURCE_COUNT];
    fl_pair_evidence pairs[FL_PAIR_COUNT];
    fl_witness_evidence witness;
} fl_decision;

/* Caller-owned storage. Initialize once per trusted safety instance, serialize calls,
 * and use the transition API for all changes. Do not persist or send the struct. */
typedef struct {
    fl_config config;
    fl_registration registration;
    fl_state state;
    bool ready, pending;
    uint32_t recovery_count;
    uint64_t last_now_ns, epoch_started_ns, verified_ns, capture_until_ns, decision_until_ns;
    uint64_t sequence[FL_SOURCE_COUNT], capture[FL_SOURCE_COUNT], last_command;
    fl_motion pending_command;
    uint64_t pending_until_ns;
    fl_witness_calibration witness_calibration;
    uint64_t witness_sequence, witness_capture;
} fl_verifier;

bool fl_config_valid(const fl_config *config);
bool fl_verifier_init(fl_verifier *verifier, const fl_config *config,
                      const fl_registration *registration, uint64_t now_ns);
fl_decision fl_evaluate(fl_verifier *verifier, const fl_observation *observations,
                        size_t count, uint64_t now_ns);
extern const fl_witness_calibration fl_survey;
uint64_t fl_witness_session(uint64_t epoch);
bool fl_require_witness(fl_verifier *verifier, fl_witness_calibration calibration);
fl_decision fl_evaluate_witness(fl_verifier *verifier, const fl_observation *observations,
                               size_t count, const fl_witness_observation *witness, uint64_t now_ns);
fl_decision fl_begin_revalidation(fl_verifier *verifier, const fl_registration *registration,
                                  uint64_t now_ns);
fl_decision fl_finish_revalidation(fl_verifier *verifier, uint64_t now_ns);
fl_decision fl_authorize(fl_verifier *verifier, const fl_motion *command, uint64_t now_ns);
/* Consume only in the same serialized authority. allow is true once for the exact proposal. */
fl_decision fl_consume(fl_verifier *verifier, const fl_motion *command, uint64_t now_ns);
const char *fl_reason_name(fl_reason reason);
const char *fl_state_name(fl_state state);

#endif
