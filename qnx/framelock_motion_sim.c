#include "ipc.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    fl_pose2 display_pose;
    bool uncertain;
    uint64_t next_id, tick, epoch, session, instance;
    wire last_transaction;
} motion_state;

static wire attempt(motion_state *state, unsigned mode, int controller)
{
    int peer = 0;
    int error = 0;
    wire reply = ipc_reply();
    reply.word[R_STATE] = FL_INIT;
    reply.word[R_REASON] = FL_STARTUP;
    wire request = ipc_packet(W_TRANSACTION, A_WORDS);
    if (mode == STEP_OLD || mode == STEP_DUPLICATE) request = state->last_transaction;
    const wire query = ipc_packet(W_STATUS, 0);
    wire status;
    const int coid = ipc_connect("safety", &peer);
    if (coid < 0) {
        error = errno;
    } else if (ipc_send(coid, &query, query.length, &status, SAFETY_MS) < 0) {
        error = errno;
    } else if (status.word[R_PID] != (uint64_t)peer || status.word[R_INSTANCE] == 0 ||
               status.word[R_EPOCH] < status.word[R_INSTANCE] ||
               status.word[R_EPOCH] > UINT64_MAX / 4 ||
               status.word[R_SESSION] != ipc_session(status.word[R_EPOCH], 3) ||
               !ipc_pose(status.word + R_X, &state->display_pose)) {
        error = EPROTO;
    } else {
        // The live serial authority snapshot reconciles any interrupted reply.
        state->uncertain = false;
        memcpy(reply.word + R_LAST_EPOCH, status.word + R_LAST_EPOCH, 3 * sizeof(uint64_t));
        state->epoch = status.word[R_EPOCH];
        state->session = status.word[R_SESSION];
        state->instance = status.word[R_INSTANCE];
        reply.word[R_STATE] = status.word[R_STATE];
        reply.word[R_REASON] = status.word[R_REASON];
    }
    if (mode == STEP_NORMAL || mode == STEP_EXPIRED) {
        const uint64_t created = ipc_now();
        request.word[A_EPOCH] = state->epoch;
        request.word[A_SESSION] = state->session;
        request.word[A_CREATED] = created;
        request.word[A_DURATION] = 50 * MS;
        ipc_put_pose(request.word + A_X, (fl_pose2){{.004, .001}, .002});
        if (state->next_id == UINT64_MAX || created == 0 || created > UINT64_MAX - 20 * MS) {
            error = EOVERFLOW;
        } else {
            request.word[A_ID] = ++state->next_id;
            request.word[A_EXPIRES] = created + (mode == STEP_EXPIRED ? 1 : 20 * MS);
        }
    }

    uint64_t expiry = 0;
    uint64_t commit_time = 0;
    bool applied = false;
    if (error == 0 && request.type != W_TRANSACTION) error = ENOENT;
    if (error == 0) {
        wire completed;
        if (ipc_send(coid, &request, request.length, &completed, SAFETY_MS) < 0) {
            error = errno;
            state->uncertain = true;
            state->last_transaction = request;
        } else if (completed.word[R_PID] != (uint64_t)peer ||
                   completed.word[R_ERROR] != 0 ||
                   completed.word[R_INSTANCE] != state->instance ||
                   completed.word[R_EPOCH] != state->epoch ||
                   completed.word[R_SESSION] != state->session ||
                   memcmp(completed.word + R_COMMAND, request.word,
                          A_WORDS * sizeof(uint64_t)) != 0 ||
                   (completed.word[R_ALLOW] &&
                    (completed.word[R_REASON] != FL_CONSUMED || !completed.word[R_COMMIT_NS] ||
                     completed.word[R_LAST_EPOCH] != request.word[A_EPOCH] ||
                     completed.word[R_LAST_SESSION] != request.word[A_SESSION] ||
                     completed.word[R_LAST_ID] != request.word[A_ID])) ||
                   !ipc_pose(completed.word + R_X, &state->display_pose)) {
            error = EPROTO;
            state->uncertain = true;
            state->last_transaction = request;
        } else {
            memcpy(reply.word + R_LAST_EPOCH, completed.word + R_LAST_EPOCH, 3 * sizeof(uint64_t));
            reply.word[R_STATE] = completed.word[R_STATE];
            reply.word[R_REASON] = completed.word[R_REASON];
            expiry = completed.word[R_EXPIRY];
            applied = completed.word[R_ALLOW] == 1;
            if (applied) {
                state->last_transaction = request;
                commit_time = completed.word[R_COMMIT_NS];
            }
        }
    }
    if (coid >= 0) (void)ConnectDetach(coid);
    if (error != 0) {
        reply.word[R_STATE] = FL_HOLD_STALE;
        reply.word[R_REASON] = FL_STALE;
    }
    reply.word[R_ALLOW] = applied ? 1 : 0;
    reply.word[R_ERROR] = (uint64_t)error;
    reply.word[R_OUTCOME] = state->uncertain ? OUTCOME_UNKNOWN :
                            error ? OUTCOME_UNAVAILABLE : OUTCOME_KNOWN;
    reply.word[R_EPOCH] = state->epoch;
    reply.word[R_INSTANCE] = state->instance;
    reply.word[R_SESSION] = state->session;
    reply.word[R_EXPIRY] = expiry;
    memcpy(reply.word + R_COMMAND, request.word, A_WORDS * sizeof(uint64_t));
    ipc_put_pose(reply.word + R_X, state->display_pose);
    printf("{\"env\":\"qnx\",\"event\":\"motion\",\"pid\":%" PRIu64 ",\"client_pid\":%d,"
           "\"safety_pid\":%d,\"tick\":%" PRIu64 ",\"mode\":%u,\"epoch\":%" PRIu64
           ",\"instance\":%" PRIu64 ",\"command\":%" PRIu64 ",\"command_epoch\":%" PRIu64
           ",\"command_session\":%" PRIu64
           ",\"state\":\"%s\",\"reason\":\"%s\",\"error\":%d,\"applied\":%d,"
           "\"check_ns\":%" PRIu64 ",\"expiry_ns\":%" PRIu64
           ",\"dx_m\":%.6f,\"dy_m\":%.6f,\"dtheta_rad\":%.6f,"
           "\"x_m\":%.12f,\"y_m\":%.12f,\"heading_rad\":%.12f}\n",
           reply.word[R_PID], controller, peer, ++state->tick, mode, state->epoch,
           state->instance, request.word[A_ID], request.word[A_EPOCH], request.word[A_SESSION],
           fl_state_name((fl_state)reply.word[R_STATE]), fl_reason_name((fl_reason)reply.word[R_REASON]),
           error, applied ? 1 : 0, commit_time, expiry, ipc_double(request.word[A_X]),
           ipc_double(request.word[A_Y]), ipc_double(request.word[A_TH]), state->display_pose.translation.x_m,
           state->display_pose.translation.y_m, state->display_pose.heading_rad);
    return reply;
}

int main(int argc, char **argv)
{
    const int sensor = argc == 2 ? ipc_pid(argv[1]) : 0;
    if (sensor == 0) { fputs("Usage: framelock_motion_sim SENSOR_PID\n", stderr); return 2; }
    const int chid = ipc_publish("motion");
    if (chid < 0) { perror("motion channel"); return 2; }
    ipc_start_log("motion", chid);
    motion_state state = {0};
    for (;;) {
        wire request;
        struct _msg_info info;
        const int rcvid = ipc_receive(chid, &request, &info, 100);
        if (rcvid == 0 || rcvid == -2) continue;
        if (rcvid < 0) { perror("motion receive"); return 2; }
        wire reply = ipc_reply();
        if (request.type == W_POSE) {
            const wire query = ipc_packet(W_STATUS, 0);
            wire snapshot;
            if (ipc_call("safety", &query, &snapshot, SAFETY_MS) == 0 &&
                ipc_pose(snapshot.word + R_X, &state.display_pose)) {
                memcpy(reply.word + R_LAST_EPOCH, snapshot.word + R_LAST_EPOCH, 3 * sizeof(uint64_t));
                reply.word[R_STATE] = snapshot.word[R_STATE];
                reply.word[R_REASON] = snapshot.word[R_REASON];
                reply.word[R_EPOCH] = snapshot.word[R_EPOCH];
            } else {
                reply.word[R_STATE] = FL_HOLD_STALE;
                reply.word[R_REASON] = FL_STALE;
                reply.word[R_OUTCOME] = state.uncertain ? OUTCOME_UNKNOWN : OUTCOME_UNAVAILABLE;
                reply.word[R_EPOCH] = state.epoch;
            }
            ipc_put_pose(reply.word + R_X, state.display_pose);
        } else if (request.type == W_STEP && info.pid == sensor && request.word[0] <= STEP_OLD) {
            const unsigned mode = (unsigned)request.word[0];
            if (mode == STEP_DUPLICATE) {
                const wire first = attempt(&state, STEP_NORMAL, info.pid);
                reply = first.word[R_ALLOW] ? attempt(&state, STEP_DUPLICATE, info.pid) : first;
            } else {
                reply = attempt(&state, mode, info.pid);
            }
        } else {
            ipc_reject(rcvid, EPERM);
            continue;
        }
        ipc_respond(rcvid, &reply);
    }
}
