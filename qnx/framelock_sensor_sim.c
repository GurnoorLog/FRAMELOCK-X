#include "ipc.h"

#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    uint32_t rng[FL_SOURCE_COUNT];
    uint64_t epoch, sequence, witness_sequence, recovery_epoch;
    uint32_t witness_rng;
    bool witness;
    double optical_bias;
} sensor_state;

static double noise(uint32_t *state, double amplitude)
{
    uint32_t bits = *state;
    bits ^= bits << 13;
    bits ^= bits >> 17;
    bits ^= bits << 5;
    *state = bits;
    return amplitude * (2.0 * (double)(bits & UINT32_C(0xffff)) / 65535.0 - 1.0);
}

/* Survey range transducer at the body origin. Input is simulator physical state,
 * before the primary frame transformation and primary sensor fault injection. */
static void capture_witness(sensor_state *sensor, fl_point2 physical, unsigned action, uint64_t *x)
{
    uint64_t capture = ipc_now();
    if (action == C_WITNESS_STALE) capture = capture > 151 * MS ? capture - 151 * MS : 0;
    x[X_VERSION] = FL_WITNESS_VERSION;
    x[X_SOURCE] = FL_WITNESS_RANGE_SOURCE;
    x[X_CAL] = action == C_WITNESS_CAL ? FL_WITNESS_CALIBRATION + 1 : FL_WITNESS_CALIBRATION;
    x[X_FRAME] = FL_WITNESS_SURVEY_FRAME;
    x[X_VALID] = 1;
    x[X_EPOCH] = sensor->epoch;
    x[X_SESSION] = fl_witness_session(sensor->epoch);
    x[X_SEQUENCE] = ++sensor->witness_sequence;
    x[X_CAPTURE] = capture;
    x[X_SIGMA] = ipc_encode(.004);
    if (action == C_WITNESS_CORRELATED) physical.x_m += .2;
    for (size_t i = 0; i < FL_WITNESS_LANDMARKS; ++i) {
        const fl_point2 a = fl_survey.landmarks[i];
        const double range = hypot(physical.x_m-a.x_m, physical.y_m-a.y_m);
        x[X_RANGES+i] = ipc_encode(range + noise(&sensor->witness_rng, .006) +
                                   (action == C_WITNESS_BAD ? .2 : 0));
    }
}

static bool witness_enabled(void)
{
    const char *mode = getenv("FRAMELOCK_WITNESS");
    return mode && (strcmp(mode, "1") == 0 || strcmp(mode, "degenerate") == 0);
}

static wire transport_error(int error)
{
    wire reply = ipc_reply();
    reply.word[R_ERROR] = (uint64_t)error;
    reply.word[R_STATE] = FL_HOLD_STALE;
    reply.word[R_REASON] = FL_STALE;
    return reply;
}

static void log_result(unsigned action, const wire *observed, const wire *reply)
{
    printf("{\"env\":\"qnx\",\"event\":\"sensor\",\"pid\":%d,\"action\":%u,"
           "\"safety_pid\":%" PRIu64 ",\"epoch\":%" PRIu64 ",\"state\":\"%s\","
           "\"reason\":\"%s\",\"observed_state\":\"%s\",\"observed_reason\":\"%s\","
           "\"allow\":%" PRIu64 ",\"observe_error\":%" PRIu64 ",\"error\":%" PRIu64 "}\n",
           getpid(), action, observed->word[R_ERROR] ? 0 : observed->word[R_PID],
           reply->word[R_EPOCH], fl_state_name((fl_state)reply->word[R_STATE]),
           fl_reason_name((fl_reason)reply->word[R_REASON]),
           fl_state_name((fl_state)observed->word[R_STATE]),
           fl_reason_name((fl_reason)observed->word[R_REASON]),
           reply->word[R_ALLOW], observed->word[R_ERROR], reply->word[R_ERROR]);
}

static wire observe(sensor_state *sensor, unsigned action, const wire *current)
{
    wire observed;
    fl_pose2 pose;
    if (current->word[R_EPOCH] == 0 || current->word[R_EPOCH] > UINT64_MAX / 4) {
        return transport_error(EPROTO);
    }
    if (!ipc_pose(current->word + R_X, &pose)) return transport_error(EPROTO);
    if (current->word[R_EPOCH] != sensor->epoch) {
        sensor->epoch = current->word[R_EPOCH];
        sensor->sequence = 0;
        sensor->witness_sequence = 0;
    }
    uint64_t capture = ipc_now();
#ifdef FL_RACE_TEST
    const bool invalidate = unlink("race.nan") == 0;
    if (unlink("race.stale") == 0) capture = capture > 151 * MS ? capture - 151 * MS : 0;
#endif
    if (capture == 0 || sensor->sequence == UINT64_MAX) return transport_error(EOVERFLOW);
    if (action == C_FAULT) sensor->optical_bias += .2;
    const unsigned count = action == C_MISSING ? 2 : 3;
    const bool witness = sensor->witness && action != C_WITNESS_LOST;
    wire batch = ipc_packet(witness ? W_OBSERVE_WITNESS : W_OBSERVE,
                           2 + O_WORDS * count + (witness ? X_WORDS : 0));
    batch.word[0] = sensor->epoch;
    batch.word[1] = count;
    ++sensor->sequence;
    for (unsigned i = 0; i < count; ++i) {
        uint64_t *o = batch.word + 2 + i * O_WORDS;
        fl_pose2 measurement = pose;
        measurement.translation.x_m += noise(&sensor->rng[i], .002);
        measurement.translation.y_m += noise(&sensor->rng[i], .002);
        measurement.heading_rad += noise(&sensor->rng[i], .004);
        if (i == FL_OPTICAL) measurement.translation.x_m += sensor->optical_bias;
        if (action == C_SHARED || (action == C_WITNESS_CORRELATED && i == FL_ENCODER)) {
            measurement.translation.x_m += .2;
        }
        if (action == C_AMBIGUOUS) {
            if (i == FL_OPTICAL) measurement.translation.x_m += .2;
            if (i == FL_REFERENCE) measurement.translation.y_m += .2;
        }
        o[O_SOURCE] = i;
        o[O_FRAME] = i == FL_OPTICAL ? FL_CAMERA : FL_WORLD;
        o[O_SEQUENCE] = sensor->sequence;
        o[O_CAPTURE] = capture;
        o[O_SESSION] = ipc_session(sensor->epoch, i);
        o[O_SIGMA] = ipc_encode(.005);
        o[O_ANGLE_SIGMA] = ipc_encode(.01);
        o[O_VALID] = 1;
        ipc_put_pose(o + O_X, measurement);
#ifdef FL_RACE_TEST
        if (invalidate && i == FL_OPTICAL) o[O_X] = UINT64_C(0x7ff8000000000000);
#endif
    }
    if (witness) capture_witness(sensor, pose.translation, action, batch.word + 2 + O_WORDS * count);
    if (ipc_call("safety", &batch, &observed, SAFETY_MS) < 0) return transport_error(errno);
    return observed;
}

static wire step(sensor_state *sensor, unsigned action, uint64_t expected_epoch)
{
    wire observed = ipc_packet(W_REPLY, R_WORDS);
    wire current;
    if (action != C_OLD && action != C_NODATA) {
        const wire status = ipc_packet(W_STATUS, 0);
        if (ipc_call("safety", &status, &current, SAFETY_MS) < 0) observed = transport_error(errno);
    }
    if (expected_epoch != 0) {
        if (observed.word[R_ERROR] != 0) return observed;
        if (current.word[R_EPOCH] != expected_epoch) {
            current.word[R_REASON] = FL_EPOCH;
            return current;
        }
    }
    if (action >= C_GUIDED_SAMPLE && action <= C_GUIDED_FINISH) {
        if (observed.word[R_ERROR] != 0) return observed;
        if (sensor->recovery_epoch == 0 || current.word[R_EPOCH] != sensor->recovery_epoch) {
            current.word[R_REASON] = FL_EPOCH;
            return current;
        }
        if (action != C_GUIDED_FINISH) {
            wire sample = current;
            const unsigned limit = action == C_GUIDED_SAMPLE ? 1 : RECOVERY_SETS;
            for (unsigned i = 0; i < limit && sample.word[R_STATE] == FL_REVALIDATING &&
                 sample.word[R_RECOVERY] < RECOVERY_SETS && sample.word[R_ERROR] == 0; ++i) {
                if (i > 0) {
                    const struct timespec interval = {.tv_nsec = 5 * MS};
                    if (nanosleep(&interval, NULL) != 0) return transport_error(errno);
                }
                sample = observe(sensor, C_HEALTHY, &current);
            }
            log_result(action, &sample, &sample);
            return sample;
        }
    }
    const bool begin = action == C_BEGIN || action == C_GUIDED_BEGIN;
    if (begin || action == C_FINISH || action == C_GUIDED_FINISH) {
        if (observed.word[R_ERROR] != 0) return observed;
        wire request = ipc_packet(begin ? W_BEGIN : W_FINISH, begin ? 4 : 1);
        request.word[0] = current.word[R_EPOCH];
        if (begin) {
            ipc_put_pose(request.word + 1, (fl_pose2){{-sensor->optical_bias, 0}, 0});
        } else if (current.word[R_STATE] == FL_REVALIDATING &&
                   current.word[R_RECOVERY] >= RECOVERY_SETS) {
            // Refresh after the operator's think time, inside the explicit finish call.
            observed = observe(sensor, C_HEALTHY, &current);
            if (observed.word[R_ERROR] != 0 || observed.word[R_STATE] != FL_REVALIDATING) return observed;
        }
        if (ipc_call("safety", &request, &observed, SAFETY_MS) < 0) observed = transport_error(errno);
        if (begin) {
            sensor->recovery_epoch = action == C_GUIDED_BEGIN &&
                observed.word[R_STATE] == FL_REVALIDATING ? observed.word[R_EPOCH] : 0;
        } else if (observed.word[R_REASON] == FL_RECOVERED) {
            sensor->recovery_epoch = 0;
        }
        log_result(action, &observed, &observed);
        return observed;
    }
    if (action != C_OLD && action != C_NODATA && observed.word[R_ERROR] == 0) {
        observed = observe(sensor, action, &current);
    }

    wire request = ipc_packet(W_STEP, 1), reply;
    request.word[0] = action == C_DUPLICATE ? STEP_DUPLICATE :
                      action == C_EXPIRED ? STEP_EXPIRED :
                      action == C_OLD ? STEP_OLD : STEP_NORMAL;
    // A failed acquisition cannot be followed by normal motion on earlier evidence.
    if (observed.word[R_ERROR] != 0 && action != C_NODATA) {
        // The no-safety probe still attempts the real transport with an ungrantable deadline.
        request.word[0] = STEP_EXPIRED;
    }
    if (ipc_call("motion", &request, &reply, MOTION_MS) < 0) {
        reply = transport_error(errno);
        reply.word[R_OUTCOME] = OUTCOME_UNKNOWN;
    }
    reply.word[R_PID] = ipc_reply().word[R_PID];
    log_result(action, &observed, &reply);
    return reply;
}

int main(int argc, char **argv)
{
    const int seed = argc == 3 ? ipc_pid(argv[1]) : 0;
    const int period = argc == 3 && argv[2][0] == '0' && argv[2][1] == '\0' ? 0 :
                       (argc == 3 ? ipc_pid(argv[2]) : 0);
    if (seed == 0 || argc != 3 || (period == 0 && (argv[2][0] != '0' || argv[2][1] != '\0')) ||
        (period != 0 && (period < 50 || period > 100))) {
        fputs("Usage: framelock_sensor_sim POSITIVE_SEED PERIOD_MS (0=manual, 50..100=periodic)\n", stderr);
        return 2;
    }
    const int chid = ipc_publish("sensor");
    if (chid < 0) { perror("sensor channel"); return 2; }
    ipc_start_log("sensor", chid);
    printf("{\"env\":\"qnx\",\"event\":\"seed\",\"pid\":%d,\"seed\":%d,\"period_ms\":%d}\n",
           getpid(), seed, period);
    sensor_state sensor = {.rng = {(uint32_t)seed, (uint32_t)seed ^ UINT32_C(0xa511e9b3),
                                   (uint32_t)seed ^ UINT32_C(0xd1b54a35)},
                           .witness = witness_enabled(), .witness_rng = (uint32_t)seed ^ UINT32_C(0x9e3779b9)};
    uint64_t next = ipc_now() + (uint64_t)period * MS;
    for (;;) {
        if (period != 0 && ipc_now() >= next) {
            (void)step(&sensor, C_HEALTHY, 0);
            next = ipc_now() + (uint64_t)period * MS;
        }
        wire request;
        struct _msg_info info;
        const int rcvid = ipc_receive(chid, &request, &info, period == 0 ? 100 : (unsigned)period);
        if (rcvid == 0 || rcvid == -2) continue;
        if (rcvid < 0) { perror("sensor receive"); return 2; }
        wire reply = ipc_reply();
        if (request.type == W_STATUS) {
            reply.word[R_EPOCH] = sensor.epoch;
        } else if (request.type == W_CONTROL && request.word[0] < C_LAST) {
            reply = step(&sensor, (unsigned)request.word[0], request.length == 24 ? request.word[1] : 0);
            reply.word[R_PID] = (uint64_t)getpid();
        } else {
            ipc_reject(rcvid, EPROTO);
            continue;
        }
        ipc_respond(rcvid, &reply);
    }
}
