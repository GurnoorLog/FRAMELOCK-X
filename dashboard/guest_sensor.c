#include "../qnx/ipc.h"
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static bool record_capture = true;

#ifdef FL_RACE_TEST
static void recovery_fixture(wire *batch)
{
    static wire previous;
    if (unlink("recovery.duplicate") == 0 && previous.length != 0) {
        *batch = previous;
        return;
    }
    previous = *batch;
    if (batch->type != W_OBSERVE_WITNESS) return;
    uint64_t *witness = batch->word + 2 + batch->word[1] * O_WORDS;
    if (unlink("recovery.delay") == 0) {
        const struct timespec interval = {.tv_nsec = 45 * MS};
        (void)nanosleep(&interval, NULL);
    }
    if (unlink("recovery.missing") == 0) {
        batch->type = W_OBSERVE;
        batch->length -= 8 * X_WORDS;
    } else if (unlink("recovery.stale") == 0) {
        witness[X_CAPTURE] = witness[X_CAPTURE] > 151 * MS ? witness[X_CAPTURE] - 151 * MS : 0;
    } else if (unlink("recovery.calibration") == 0) {
        witness[X_CAL] += 1;
    } else if (unlink("recovery.epoch") == 0) {
        witness[X_EPOCH] += 1;
    } else if (unlink("recovery.disagreement") == 0) {
        witness[X_RANGES] = ipc_encode(ipc_double(witness[X_RANGES]) + .2);
    }
}
#endif

static int observed_call(const char *role, const wire *request, wire *reply, unsigned timeout_ms)
{
    if (request->type != W_OBSERVE && request->type != W_OBSERVE_WITNESS) {
        int result = ipc_call(role, request, reply, timeout_ms);
        if (request->type == W_BEGIN && result == 0 && reply->word[R_STATE] == FL_REVALIDATING) {
            printf("{\"event\":\"registration\",\"epoch\":%" PRIu64 ",\"x\":%.17g,\"y\":%.17g,\"heading\":%.17g}\n",
                   reply->word[R_EPOCH],
                   ipc_double(request->word[1]), ipc_double(request->word[2]), ipc_double(request->word[3]));
        }
        return result;
    }

    wire batch = *request;
    const bool encoder = record_capture && unlink("workbench.encoder") == 0;
    const bool reference = record_capture && unlink("workbench.reference") == 0;
    const bool stale = record_capture && unlink("workbench.stale") == 0;
    for (unsigned i = 0; i < batch.word[1]; ++i) {
        uint64_t *source = batch.word + 2 + i * O_WORDS;
        if (stale) source[O_CAPTURE] = source[O_CAPTURE] > 151 * MS ? source[O_CAPTURE] - 151 * MS : 0;
        if ((encoder && source[O_SOURCE] == FL_ENCODER) ||
            (reference && source[O_SOURCE] == FL_REFERENCE)) {
            source[O_X] = ipc_encode(ipc_double(source[O_X]) + .2);
        }
    }
#ifdef FL_RACE_TEST
    if (record_capture) recovery_fixture(&batch);
#endif
    int result = ipc_call(role, &batch, reply, timeout_ms);
    if (!record_capture) return result;
    printf("{\"event\":\"capture\",\"received_ns\":%" PRIu64 ",\"observations\":[", ipc_now());
    for (unsigned i = 0; i < batch.word[1]; ++i) {
        const uint64_t *source = batch.word + 2 + i * O_WORDS;
        printf("%s{\"source\":%" PRIu64 ",\"capture_ns\":%" PRIu64 ",\"sequence\":%" PRIu64
               ",\"valid\":%" PRIu64 ",\"sigma_m\":%.17g,\"sigma_rad\":%.17g,\"pose\":[",
               i ? "," : "", source[O_SOURCE], source[O_CAPTURE], source[O_SEQUENCE], source[O_VALID],
               ipc_double(source[O_SIGMA]), ipc_double(source[O_ANGLE_SIGMA]));
        for (unsigned axis = O_X; axis <= O_TH; ++axis) {
            double value = ipc_double(source[axis]);
            if (axis != O_X) putchar(',');
            if (isfinite(value)) printf("%.17g", value);
            else fputs("null", stdout);
        }
        fputs("]}", stdout);
    }
    putchar(']');
    if (batch.type == W_OBSERVE_WITNESS) {
        const uint64_t *w = batch.word + 2 + batch.word[1] * O_WORDS;
        printf(",\"witness_capture_ns\":%" PRIu64 ",\"witness_sequence\":%" PRIu64
               ",\"witness_epoch\":%" PRIu64 ",\"witness_calibration\":%" PRIu64,
               w[X_CAPTURE], w[X_SEQUENCE], w[X_EPOCH], w[X_CAL]);
    }
    puts("}");
    return result;
}

#define ipc_call observed_call
#define main native_sensor_entry
#include "../qnx/framelock_sensor_sim.c"
#undef main
#undef ipc_call

int main(int argc, char **argv)
{
    const int seed = argc == 3 ? ipc_pid(argv[1]) : 0;
    if (!seed || strcmp(argv[2], "0") != 0) return 2;
    const int chid = ipc_publish("sensor");
    if (chid < 0) return 2;
    ipc_start_log("sensor", chid);
    sensor_state sensor = {.rng = {(uint32_t)seed, (uint32_t)seed ^ UINT32_C(0xa511e9b3),
                                  (uint32_t)seed ^ UINT32_C(0xd1b54a35)},
                           .witness = witness_enabled(), .witness_rng = (uint32_t)seed ^ UINT32_C(0x9e3779b9)};
    bool refresh = false;
    uint64_t next = 0;
    for (;;) {
        if (refresh && ipc_now() >= next) {
            const wire status = ipc_packet(W_STATUS, 0);
            wire current;
            record_capture = false;
            if (ipc_call("safety", &status, &current, SAFETY_MS) < 0 ||
                (current.word[R_EPOCH] != sensor.epoch && current.word[R_STATE] != FL_REVALIDATING)) {
                refresh = false;
            } else {
                const wire sample = observe(&sensor, C_HEALTHY, &current);
                refresh = (sample.word[R_STATE] == FL_VERIFIED || sample.word[R_STATE] == FL_REVALIDATING) &&
                          !sample.word[R_ERROR];
            }
            record_capture = true;
            next = ipc_now() + 55 * MS;
        }
        wire request, reply = ipc_reply();
        struct _msg_info info;
        const int rcvid = ipc_receive(chid, &request, &info, refresh ? 10 : 100);
        if (rcvid == 0 || rcvid == -2) continue;
        if (rcvid < 0) return 2;
        if (request.type == W_STATUS) {
            reply.word[R_EPOCH] = sensor.epoch;
        } else if (request.type == W_CONTROL && request.word[0] < C_LAST) {
            reply = step(&sensor, (unsigned)request.word[0], request.length == 24 ? request.word[1] : 0);
            reply.word[R_PID] = ipc_reply().word[R_PID];
            refresh = (reply.word[R_STATE] == FL_VERIFIED || reply.word[R_STATE] == FL_REVALIDATING) &&
                      !reply.word[R_ERROR];
            if (sensor.recovery_epoch != 0 && reply.word[R_RECOVERY] < RECOVERY_SETS) refresh = false;
            next = ipc_now() + 55 * MS;
        } else {
            ipc_reject(rcvid, EPROTO);
            continue;
        }
        ipc_respond(rcvid, &reply);
    }
}
