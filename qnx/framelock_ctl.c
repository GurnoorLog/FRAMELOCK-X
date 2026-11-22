#include "ipc.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static int probe(const char *kind)
{
    const bool bypass = strcmp(kind, "bypass") == 0;
    const char *role = bypass ? "motion" : "safety";
    wire request = ipc_packet(bypass ? W_STEP : W_STATUS, bypass ? 1 : 0);
    size_t length = request.length;
    int expected = EPROTO;
    if (bypass) expected = EPERM;
    else if (strcmp(kind, "short") == 0) length = 4;
    else if (strcmp(kind, "version") == 0) request.version++;
    else if (strcmp(kind, "length") == 0) request.length += 8;
    else return 2;
    const int coid = ipc_connect(role, NULL);
    if (coid < 0) { perror("probe connect"); return 2; }
    wire reply;
    const int rc = ipc_send(coid, &request, length, &reply, CLI_MS);
    const int error = rc < 0 ? errno : 0;
    (void)ConnectDetach(coid);
    printf("{\"env\":\"qnx\",\"event\":\"probe\",\"kind\":\"%s\",\"errno\":%d,"
           "\"expected\":%d,\"passed\":%s}\n", kind, error, expected,
           error == expected ? "true" : "false");
    return error == expected ? 0 : 2;
}

static int invoke(const char *action, uint64_t expected_epoch)
{
    const char *role = NULL;
    wire request = ipc_packet(W_STATUS, 0);
    if (strcmp(action, "safety") == 0) role = "safety";
    else if (strcmp(action, "sensor") == 0) role = "sensor";
    else if (strcmp(action, "pose") == 0) {
        role = "motion";
        request = ipc_packet(W_POSE, 0);
    } else {
        static const char *const verbs[] = {"healthy", "fault", "ambiguous", "missing",
            "begin", "finish", "duplicate", "expired", "old", "nodata", "shared",
            "witness-bad", "witness-correlated", "witness-stale", "witness-lost", "witness-cal",
            "recovery-begin", "recovery-sample", "recovery-collect", "recovery-finish"};
        _Static_assert(sizeof verbs / sizeof *verbs == C_LAST, "control names");
        for (size_t i = 0; i < sizeof verbs / sizeof verbs[0]; ++i) {
            if (strcmp(action, verbs[i]) == 0) {
                role = "sensor";
                request = ipc_packet(W_CONTROL, expected_epoch ? 2 : 1);
                request.word[0] = i;
                request.word[1] = expected_epoch;
                break;
            }
        }
    }
    if (role == NULL) {
        fprintf(stderr, "Unknown action: %s\n", action);
        return 2;
    }
    if (expected_epoch && (request.type != W_CONTROL ||
        (request.word[0] != C_GUIDED_BEGIN && request.word[0] != C_GUIDED_COLLECT && request.word[0] != C_GUIDED_FINISH &&
         request.word[0] != C_HEALTHY))) return 2;
    wire reply;
    if (ipc_call(role, &request, &reply, CLI_MS) < 0) { perror(role); return 2; }
    fl_pose2 pose;
    if (!ipc_pose(reply.word + R_X, &pose)) return 2;
    printf("{\"env\":\"qnx\",\"event\":\"cli\",\"action\":\"%s\",\"pid\":%" PRIu64
           ",\"state\":\"%s\",\"reason\":\"%s\",\"allow\":%" PRIu64
           ",\"epoch\":%" PRIu64 ",\"instance\":%" PRIu64 ",\"session\":%" PRIu64
           ",\"command\":%" PRIu64 ",\"command_epoch\":%" PRIu64 ",\"expiry_ns\":%" PRIu64
           ",\"age_ns\":%" PRIu64 ",\"recovery\":%" PRIu64 ",\"error\":%" PRIu64
           ",\"outcome\":%" PRIu64 ",\"last_epoch\":%" PRIu64 ",\"last_session\":%" PRIu64
           ",\"last_command\":%" PRIu64 ",\"x_m\":%.12f,\"y_m\":%.12f,\"heading_rad\":%.12f}\n",
           action, reply.word[R_PID], fl_state_name((fl_state)reply.word[R_STATE]),
           fl_reason_name((fl_reason)reply.word[R_REASON]), reply.word[R_ALLOW], reply.word[R_EPOCH],
           reply.word[R_INSTANCE], reply.word[R_SESSION], reply.word[R_COMMAND + A_ID],
           reply.word[R_COMMAND + A_EPOCH], reply.word[R_EXPIRY], reply.word[R_AGE],
           reply.word[R_RECOVERY], reply.word[R_ERROR], reply.word[R_OUTCOME],
           reply.word[R_LAST_EPOCH], reply.word[R_LAST_SESSION], reply.word[R_LAST_ID], pose.translation.x_m, pose.translation.y_m,
           pose.heading_rad);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "probe") == 0) return probe(argv[2]);
    if (argc == 4 && strcmp(argv[1], "--epoch") == 0) {
        if (strspn(argv[2], "0123456789") != strlen(argv[2])) return 2;
        errno = 0;
        const uintmax_t epoch = strtoumax(argv[2], NULL, 10);
        return errno || epoch == 0 || epoch > UINT64_MAX ? 2 : invoke(argv[3], (uint64_t)epoch);
    }
    if (argc < 2) {
        fputs("Usage: framelock_ctl ACTION [ACTION ...] | probe TYPE\n", stderr);
        return 2;
    }
    for (int i = 1; i < argc; ++i) {
        const int result = invoke(argv[i], 0);
        if (result != 0) return result;
    }
    return 0;
}
