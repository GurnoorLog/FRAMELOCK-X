#include "ipc.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { EPOCH_BLOCK = 1024 };
enum { P_VERSION, P_EPOCH, P_SESSION, P_ID, P_X, P_Y, P_TH, P_WORDS };
static const fl_config config = {
    .version = FL_VERSION, .recovery_sets = RECOVERY_SETS, .capture_ttl_ns = 150 * MS,
    .capture_window_ns = 40 * MS, .max_decision_age_ns = 20 * MS,
    .sigma_multiplier = 3, .max_position_sigma_m = .015, .max_heading_sigma_rad = .03,
    .max_speed_m_s = .2, .max_turn_rad_s = .5, .position_margin_m = .005,
    .heading_margin_rad = .01, .max_position_radius_m = .075, .max_heading_radius_rad = .165,
    .max_reference_fit_residual_m = .02, .max_coordinate_m = 100,
    .max_input_heading_rad = 12.566370614359172
};

static bool stage_pose(const uint64_t *record)
{
    FILE *file = fopen("safety.pose.new", "wb");
    if (file == NULL) return false;
    const bool wrote = fwrite(record, sizeof *record, P_WORDS, file) == P_WORDS &&
                       fflush(file) == 0;
    return fclose(file) == 0 && wrote;
}

static bool load_pose(uint64_t *record, bool restart, uint64_t instance, fl_pose2 *pose)
{
    if (!restart) {
        record[P_VERSION] = IPC_VERSION;
        return access("safety.pose", F_OK) < 0 && errno == ENOENT &&
               stage_pose(record) && rename("safety.pose.new", "safety.pose") == 0;
    }
    FILE *file = fopen("safety.pose", "rb");
    if (file == NULL) return false;
    const bool read = fread(record, sizeof *record, P_WORDS, file) == P_WORDS &&
                      fgetc(file) == EOF && !ferror(file);
    const bool closed = fclose(file) == 0;
    return read && closed && record[P_VERSION] == IPC_VERSION &&
           record[P_EPOCH] < instance &&
           ((record[P_EPOCH] == 0 && record[P_SESSION] == 0 && record[P_ID] == 0 &&
             record[P_X] == 0 && record[P_Y] == 0 && record[P_TH] == 0) ||
            (record[P_EPOCH] >= EPOCH_BLOCK && record[P_ID] != 0 &&
             record[P_SESSION] == ipc_session(record[P_EPOCH], 3))) &&
           ipc_pose(record + P_X, pose) && fabs(pose->translation.x_m) <= 100 &&
           fabs(pose->translation.y_m) <= 100;
}

static fl_decision transact(fl_verifier *v, const fl_motion *command, uint64_t now,
                            fl_pose2 *pose, uint64_t *record, uint64_t *commit_ns)
{
    fl_decision d = fl_authorize(v, command, now);
    if (!d.allow) return d;
    fl_pose2 candidate;
    if (!fl_se2_compose(*pose, command->delta, &candidate) ||
        fabs(candidate.translation.x_m) > 100 || fabs(candidate.translation.y_m) > 100) {
        d.allow = false;
        d.reason = FL_COMMAND;
        return d;
    }
    uint64_t staged[P_WORDS] = {IPC_VERSION, command->epoch, command->session, command->id};
    ipc_put_pose(staged + P_X, candidate);
    if (!stage_pose(staged)) {
        d.allow = false;
        d.reason = FL_BAD_INPUT;
        return d;
    }
    d = fl_consume(v, command, ipc_now());
    if (!d.allow) return d;
    // Only the safety process can publish the record. Rename is the commit point.
    if (rename("safety.pose.new", "safety.pose") != 0) {
        d.allow = false;
        d.reason = FL_BAD_INPUT;
        return d;
    }
    *commit_ns = ipc_now();
    memcpy(record, staged, sizeof staged);
    *pose = candidate;
    return d;
}

static bool allocate_instance(uint64_t now, uint64_t *instance, bool *restart)
{
    uint64_t previous = 0;
    FILE *file = fopen("safety.epoch", "r");
    *restart = file != NULL;
    if (file != NULL) {
        char extra;
        const bool good = fscanf(file, "%" SCNu64 " %c", &previous, &extra) == 1 &&
                          previous >= EPOCH_BLOCK && previous % EPOCH_BLOCK == 0 &&
                          previous <= UINT64_MAX / 4 - 2 * EPOCH_BLOCK;
        fclose(file);
        if (!good) return false;
    } else if (errno != ENOENT) {
        return false;
    }
    uint64_t block = now / EPOCH_BLOCK * EPOCH_BLOCK;
    if (block <= previous) block = previous + EPOCH_BLOCK;
    if (now == 0 || block > UINT64_MAX / 4 - EPOCH_BLOCK) return false;
    file = fopen("safety.epoch.new", "w");
    if (file == NULL) return false;
    const bool wrote = fprintf(file, "%" PRIu64 "\n", block) > 0 &&
                       fflush(file) == 0 && fsync(fileno(file)) == 0;
    const int closed = fclose(file);
    if (!wrote || closed != 0 || rename("safety.epoch.new", "safety.epoch") != 0) return false;
    *instance = block;
    return true;
}

static fl_registration registration(uint64_t epoch, fl_pose2 transform)
{
    return (fl_registration){FL_VERSION, epoch,
        {ipc_session(epoch, 0), ipc_session(epoch, 1), ipc_session(epoch, 2)},
        ipc_session(epoch, 3), transform};
}

static bool decode_observation(const uint64_t *w, uint64_t epoch, uint64_t now, fl_observation *o)
{
    *o = (fl_observation){.version = FL_VERSION, .epoch = epoch, .capture_ns = w[O_CAPTURE],
        .receipt_ns = now, .sequence = w[O_SEQUENCE], .session = w[O_SESSION],
        .position_sigma_m = ipc_double(w[O_SIGMA]), .heading_sigma_rad = ipc_double(w[O_ANGLE_SIGMA])};
    if (w[O_SOURCE] >= FL_SOURCE_COUNT || (w[O_FRAME] != FL_WORLD && w[O_FRAME] != FL_CAMERA) ||
        w[O_VALID] > 1 || w[O_SEQUENCE] == 0 || w[O_SESSION] == 0 || epoch == 0 ||
        w[O_CAPTURE] == 0 || !ipc_pose(w + O_X, &o->pose) ||
        !isfinite(o->position_sigma_m) || !isfinite(o->heading_sigma_rad)) return false;
    o->source = (fl_source)w[O_SOURCE];
    o->frame = (fl_frame)w[O_FRAME];
    o->valid = (uint32_t)w[O_VALID];
    return true;
}

static bool decode_command(const uint64_t *w, fl_motion *command)
{
    *command = (fl_motion){.version = FL_VERSION, .epoch = w[A_EPOCH], .session = w[A_SESSION],
        .id = w[A_ID], .created_ns = w[A_CREATED], .expires_ns = w[A_EXPIRES],
        .duration_ns = w[A_DURATION]};
    return command->id != 0 && command->epoch != 0 && command->session != 0 &&
           ipc_pose(w + A_X, &command->delta);
}

static bool witness_policy(fl_verifier *v, bool restart)
{
    const char *mode = getenv("FRAMELOCK_WITNESS");
    int policy = 0;
    if (mode && strcmp(mode, "1") == 0) policy = 1;
    else if (mode && strcmp(mode, "degenerate") == 0) policy = 2;
    else if (mode && strcmp(mode, "0") != 0) return false;
    if (restart) {
        FILE *file = fopen("safety.witness", "r");
        if (!file) return false;
        char extra;
        int saved;
        const bool read = fscanf(file, "%d %c", &saved, &extra) == 1 && saved >= 0 && saved <= 2;
        const bool closed = fclose(file) == 0;
        if (!read || !closed || (mode && policy != saved)) return false;
        policy = saved;
    } else {
        FILE *file = fopen("safety.witness", "w");
        if (!file) return false;
        const bool wrote = fprintf(file, "%d\n", policy) > 0;
        if (fclose(file) != 0 || !wrote) return false;
    }
    if (!policy) return true;
    fl_witness_calibration survey = fl_survey;
    if (policy == 2) survey.landmarks[2] = survey.landmarks[0];
    return fl_require_witness(v, survey);
}

static fl_witness_observation decode_witness(const uint64_t *x, uint64_t now)
{
    fl_witness_observation w = {
        .version=x[X_VERSION], .source=x[X_SOURCE], .calibration=x[X_CAL], .frame=x[X_FRAME],
        .valid=x[X_VALID], .epoch=x[X_EPOCH], .session=x[X_SESSION], .sequence=x[X_SEQUENCE],
        .capture_ns=x[X_CAPTURE], .receipt_ns=now, .sigma_m=ipc_double(x[X_SIGMA]),
    };
    for (size_t i = 0; i < FL_WITNESS_LANDMARKS; ++i) w.ranges_m[i] = ipc_double(x[X_RANGES+i]);
    return w;
}

static uint64_t oldest_age(const fl_verifier *v, uint64_t now)
{
    uint64_t age = 0;
    for (size_t i = 0; i < FL_SOURCE_COUNT; ++i) {
        if (v->capture[i] != 0 && now >= v->capture[i] && now - v->capture[i] > age) {
            age = now - v->capture[i];
        }
    }
    return age;
}

static void log_result(const char *event, int peer, const wire *r, const fl_decision *d)
{
    printf("{\"env\":\"qnx\",\"event\":\"%s\",\"pid\":%" PRIu64 ",\"client_pid\":%d"
           ",\"instance\":%" PRIu64 ",\"epoch\":%" PRIu64 ",\"state\":\"%s\",\"reason\":\"%s\""
           ",\"allow\":%" PRIu64 ",\"command\":%" PRIu64 ",\"command_epoch\":%" PRIu64
           ",\"command_session\":%" PRIu64 ",\"now_ns\":%" PRIu64 ",\"expiry_ns\":%" PRIu64
           ",\"age_ns\":%" PRIu64 ",\"recovery\":%" PRIu64 ",\"hypothesis\":%" PRIu64,
           event, r->word[R_PID], peer, r->word[R_INSTANCE], r->word[R_EPOCH],
           fl_state_name((fl_state)r->word[R_STATE]), fl_reason_name((fl_reason)r->word[R_REASON]),
           r->word[R_ALLOW], r->word[R_COMMAND + A_ID], r->word[R_COMMAND + A_EPOCH],
           r->word[R_COMMAND + A_SESSION], d->now_ns, r->word[R_EXPIRY], r->word[R_AGE],
           r->word[R_RECOVERY], r->word[R_HYPOTHESIS]);
    if (d->pairs[0].compared) {
        printf(",\"ab_m\":%.9f,\"ac_m\":%.9f,\"bc_m\":%.9f,\"ab_limit_m\":%.9f",
               d->pairs[0].distance_m, d->pairs[1].distance_m, d->pairs[2].distance_m,
               d->pairs[0].tolerance_m);
    }
    if (d->witness.required) {
        const fl_witness_evidence *w = &d->witness;
        printf(",\"witness\":{\"reason\":\"%s\",\"seen\":%s,\"age_ns\":%" PRIu64
               ",\"calibration\":%" PRIu64, fl_reason_name(w->reason), w->seen ? "true" : "false",
               w->age_ns, w->calibration);
        if (w->compared) {
            printf(",\"sigma_m\":%.9f,\"limit_m\":%.9f,\"expected_m\":[%.9f,%.9f,%.9f],"
                   "\"measured_m\":[%.9f,%.9f,%.9f],"
                   "\"landmarks_m\":[[%.9f,%.9f],[%.9f,%.9f],[%.9f,%.9f]]",
                   w->sigma_m, w->limit_m, w->expected_m[0], w->expected_m[1], w->expected_m[2],
                   w->measured_m[0], w->measured_m[1], w->measured_m[2],
                   fl_survey.landmarks[0].x_m, fl_survey.landmarks[0].y_m,
                   fl_survey.landmarks[1].x_m, fl_survey.landmarks[1].y_m,
                   fl_survey.landmarks[2].x_m, fl_survey.landmarks[2].y_m);
        }
        putchar('}');
    }
    printf(",\"commit_ns\":%" PRIu64 ",\"x_m\":%.12f,\"y_m\":%.12f,\"heading_rad\":%.12f",
           r->word[R_COMMIT_NS], ipc_double(r->word[R_X]), ipc_double(r->word[R_Y]),
           ipc_double(r->word[R_TH]));
    puts("}");
}

int main(int argc, char **argv)
{
    const int sensor = argc == 3 ? ipc_pid(argv[1]) : 0;
    const int motion = argc == 3 ? ipc_pid(argv[2]) : 0;
    if (sensor == 0 || motion == 0 || sensor == motion) {
        fputs("Usage: framelock_safety SENSOR_PID MOTION_PID\n", stderr);
        return 2;
    }
    const int lock = open("safety.lock", O_CREAT | O_RDWR, 0600);
    struct flock exclusive = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
    if (lock < 0 || fcntl(lock, F_SETLK, &exclusive) < 0) {
        perror("safety singleton");
        return 2;
    }
    uint64_t instance;
    bool restart_locked;
    const uint64_t start = ipc_now();
    if (!allocate_instance(start, &instance, &restart_locked)) {
        fputs("Cannot allocate persistent safety epoch\n", stderr);
        return 2;
    }
    const fl_registration initial = registration(instance, fl_se2_identity());
    fl_pose2 pose = fl_se2_identity();
    uint64_t record[P_WORDS] = {0};
    if (!load_pose(record, restart_locked, instance, &pose)) {
        fputs("Authoritative pose unknown; start an explicitly new simulator run\n", stderr);
        return 2;
    }
    fl_verifier v;
    if (!fl_verifier_init(&v, &config, &initial, start) || !witness_policy(&v, restart_locked)) {
        fputs("Invalid or changed witness policy\n", stderr);
        return 2;
    }
    const int chid = ipc_publish("safety");
    if (chid < 0) { perror("safety channel"); return 2; }
    ipc_start_log("safety", chid);
    fl_reason last_reason = FL_STARTUP;
    fl_source hypothesis = FL_NO_SOURCE;

    for (;;) {
        wire request;
        struct _msg_info info;
        const int rcvid = ipc_receive(chid, &request, &info, 100);
        if (rcvid == 0) continue;
        if (rcvid == -2) {
            if (info.pid == sensor && !restart_locked) {
                const fl_decision bad = fl_evaluate(&v, NULL, FL_SOURCE_COUNT, ipc_now());
                last_reason = bad.reason;
                hypothesis = FL_NO_SOURCE;
            }
            continue;
        }
        if (rcvid < 0) { perror("safety receive"); return 2; }
#ifdef FL_RACE_TEST
        if (request.type == W_TRANSACTION && info.pid == motion) {
            if (unlink("race.crash-received") == 0) {
                printf("{\"event\":\"crash_received\",\"pid\":%d,\"command\":%" PRIu64
                       ",\"epoch\":%" PRIu64 ",\"event_ns\":%" PRIu64 "}\n",
                       getpid(), request.word[A_ID], request.word[A_EPOCH], ipc_now());
                raise(SIGKILL);
                return 2;
            }
            if (!ipc_race_barrier("received", request.word[A_ID], request.word[A_EPOCH], 0)) {
                ipc_reject(rcvid, ETIMEDOUT);
                continue;
            }
        }
#endif
        const uint64_t now = ipc_now();
        wire reply = ipc_reply();
        fl_decision d = {.state = v.state, .reason = last_reason, .now_ns = now,
                         .hypothesis = hypothesis, .recovery_count = v.recovery_count};
        const char *event = NULL;
        const uint64_t epoch = v.registration.epoch;

        if (request.type == W_STATUS) {
            if (v.state == FL_VERIFIED && (now == 0 || now >= v.decision_until_ns)) {
                d.state = FL_HOLD_STALE;
                d.reason = FL_STALE;
            }
        } else if (request.type == W_TRANSACTION && info.pid == motion) {
            memcpy(reply.word + R_COMMAND, request.word, A_WORDS * sizeof(uint64_t));
            fl_motion command;
            event = "authorization";
            if (!decode_command(request.word, &command)) {
                d.reason = FL_BAD_INPUT;
            } else if (command.epoch != epoch || command.session != v.registration.motion_session) {
                d.reason = command.epoch != epoch ? FL_EPOCH : FL_SESSION;
            } else {
                d = transact(&v, &command, now, &pose, record, &reply.word[R_COMMIT_NS]);
                if (d.state != FL_VERIFIED && d.reason == FL_STALE) last_reason = FL_STALE;
            }
        } else if ((request.type == W_OBSERVE || request.type == W_OBSERVE_WITNESS) && info.pid == sensor) {
            event = "observations";
            if (!restart_locked) {
                const size_t count = (size_t)request.word[1];
                fl_observation observations[FL_SOURCE_COUNT];
                bool valid = true;
                for (size_t i = 0; i < count; ++i) {
                    if (!decode_observation(request.word + 2 + O_WORDS * i,
                                            request.word[0], now, &observations[i])) valid = false;
                }
                const bool extended = request.type == W_OBSERVE_WITNESS;
                fl_witness_observation w;
                if (extended) w = decode_witness(request.word + 2 + O_WORDS * count, now);
                d = valid ? fl_evaluate_witness(&v, observations, count, extended ? &w : NULL, now) :
                            fl_evaluate(&v, NULL, FL_SOURCE_COUNT, now);
            }
        } else if (request.type == W_BEGIN && info.pid == sensor) {
            event = "begin";
            fl_pose2 transform;
            if (request.word[0] != epoch || epoch - instance >= EPOCH_BLOCK - 1) {
                d.reason = FL_EPOCH;
            } else if (!ipc_pose(request.word + 1, &transform)) {
                d.reason = FL_INVALID_POSE;
            } else {
                if (restart_locked) (void)fl_evaluate(&v, NULL, 0, now);
                const fl_registration next = registration(epoch + 1, transform);
                d = fl_begin_revalidation(&v, &next, now);
                if (d.state == FL_REVALIDATING) restart_locked = false;
            }
        } else if (request.type == W_FINISH && info.pid == sensor) {
            event = "finish";
            if (request.word[0] != epoch) d.reason = FL_EPOCH;
            else d = fl_finish_revalidation(&v, now);
        } else {
            printf("{\"env\":\"qnx\",\"event\":\"role_reject\",\"pid\":%d,"
                   "\"client_pid\":%d,\"type\":%u}\n", getpid(), info.pid, request.type);
            ipc_reject(rcvid, EPERM);
            continue;
        }

        if (event != NULL && request.type != W_TRANSACTION) {
            last_reason = d.reason;
            hypothesis = d.hypothesis;
        }
        reply.word[R_STATE] = d.state;
        reply.word[R_REASON] = d.reason;
        reply.word[R_ALLOW] = d.allow ? 1 : 0;
        reply.word[R_EPOCH] = v.registration.epoch;
        reply.word[R_SESSION] = v.registration.motion_session;
        reply.word[R_INSTANCE] = instance;
        reply.word[R_EXPIRY] = d.valid_until_ns;
        reply.word[R_RECOVERY] = d.recovery_count;
        reply.word[R_AGE] = oldest_age(&v, now);
        reply.word[R_HYPOTHESIS] = d.hypothesis;
        reply.word[R_LAST_EPOCH] = record[P_EPOCH];
        reply.word[R_LAST_SESSION] = record[P_SESSION];
        reply.word[R_LAST_ID] = record[P_ID];
        ipc_put_pose(reply.word + R_X, pose);
        if (event != NULL) log_result(event, info.pid, &reply, &d);
#ifdef FL_RACE_TEST
        if (d.allow && unlink("race.crash-committed") == 0) {
            raise(SIGKILL);
            return 2;
        }
        const bool crash_after_reply = d.allow && unlink("race.crash-granted") == 0;
#endif
        ipc_respond(rcvid, &reply);
#ifdef FL_RACE_TEST
        if (crash_after_reply) {
            raise(SIGKILL);
            return 2;
        }
#endif
    }
}
