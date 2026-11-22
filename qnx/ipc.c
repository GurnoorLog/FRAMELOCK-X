#include "ipc.h"

#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

_Static_assert((int)W_STATUS > (int)_IO_MAX, "QNX message reservation");
_Static_assert(offsetof(wire, type) == 0 && offsetof(wire, version) == 2 &&
               offsetof(wire, length) == 4 && offsetof(wire, word) == 8 &&
               sizeof(wire) == 8 + IPC_WORDS * 8, "wire ABI");
_Static_assert(sizeof(wire) >= sizeof(struct _pulse), "pulse receive buffer");
_Static_assert(sizeof(double) == 8 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024, "binary64 ABI");
_Static_assert(2 + 3 * O_WORDS + X_WORDS <= IPC_WORDS && (int)R_WORDS <= (int)IPC_WORDS, "wire capacity");

uint64_t ipc_now(void)
{
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time) != 0 || time.tv_sec < 0 ||
        (uint64_t)time.tv_sec > (UINT64_MAX - (uint64_t)time.tv_nsec) / UINT64_C(1000000000)) {
        return 0;
    }
    return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

int ipc_pid(const char *arg)
{
    char *end;
    errno = 0;
    const long pid = strtol(arg, &end, 10);
    return errno == 0 && end != arg && *end == '\0' && pid > 0 && pid <= INT_MAX ? (int)pid : 0;
}

uint64_t ipc_session(uint64_t epoch, unsigned role)
{
    return epoch * 4 + role;
}

wire ipc_packet(uint16_t type, unsigned words)
{
    return (wire){.type = type, .version = IPC_VERSION, .length = 8 + 8 * words};
}

wire ipc_reply(void)
{
    wire reply = ipc_packet(W_REPLY, R_WORDS);
    reply.word[R_HYPOTHESIS] = FL_NO_SOURCE;
    reply.word[R_PID] = (uint64_t)getpid();
    return reply;
}

uint64_t ipc_encode(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

double ipc_double(uint64_t bits)
{
    double value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

bool ipc_pose(const uint64_t *words, fl_pose2 *pose)
{
    *pose = (fl_pose2){{ipc_double(words[0]), ipc_double(words[1])}, ipc_double(words[2])};
    return fl_pose2_is_finite(*pose);
}

void ipc_put_pose(uint64_t *words, fl_pose2 pose)
{
    words[0] = ipc_encode(pose.translation.x_m);
    words[1] = ipc_encode(pose.translation.y_m);
    words[2] = ipc_encode(pose.heading_rad);
}

static bool shape(const wire *w)
{
    unsigned count;
    switch (w->type) {
    case W_STATUS: case W_POSE: count = 0; break;
    case W_FINISH: case W_STEP: count = 1; break;
    case W_CONTROL:
        count = 1;
        if (w->length == 24 && w->word[1] != 0 &&
            (w->word[0] == C_GUIDED_BEGIN || w->word[0] == C_GUIDED_COLLECT || w->word[0] == C_GUIDED_FINISH ||
             w->word[0] == C_HEALTHY)) count = 2;
        break;
    case W_BEGIN: count = 4; break;
    case W_TRANSACTION: count = A_WORDS; break;
    case W_REPLY: count = R_WORDS; break;
    case W_OBSERVE: case W_OBSERVE_WITNESS:
        if (w->length < 24 || w->word[1] > FL_SOURCE_COUNT) return false;
        count = 2 + (unsigned)w->word[1] * O_WORDS;
        if (w->type == W_OBSERVE_WITNESS) count += X_WORDS;
        break;
    default: return false;
    }
    return w->version == IPC_VERSION && w->length == 8 + 8 * count;
}

int ipc_publish(const char *role)
{
    char path[48], temporary[64];
    const int chid = ChannelCreate(_NTO_CHF_DISCONNECT);
    if (chid < 0) return -1;
    snprintf(path, sizeof path, "%s.endpoint", role);
    snprintf(temporary, sizeof temporary, "%s.%d.new", path, getpid());
    FILE *file = fopen(temporary, "w");
    if (file != NULL) {
        const bool wrote = fprintf(file, "%d %d\n", getpid(), chid) > 0;
        const int closed = fclose(file);
        if (wrote && closed == 0 && rename(temporary, path) == 0) return chid;
    }
    const int error = errno;
    (void)unlink(temporary);
    (void)ChannelDestroy(chid);
    errno = error;
    return -1;
}

int ipc_connect(const char *role, int *peer)
{
    char path[48], line[64], extra;
    int pid, chid;
    snprintf(path, sizeof path, "%s.endpoint", role);
    FILE *file = fopen(path, "r");
    if (file == NULL) return -1;
    const bool ok = fgets(line, sizeof line, file) != NULL &&
                    sscanf(line, "%d%d %c", &pid, &chid, &extra) == 2 && pid > 0 && chid >= 0;
    fclose(file);
    if (!ok) {
        errno = EPROTO;
        return -1;
    }
    const int coid = ConnectAttach(0, pid, chid, _NTO_SIDE_CHANNEL,
                                   _NTO_COF_CLOEXEC | _NTO_COF_NOEVENT);
    if (coid >= 0 && peer != NULL) *peer = pid;
    return coid;
}

static int arm(unsigned flags, unsigned timeout_ms)
{
    struct sigevent event;
    SIGEV_UNBLOCK_INIT(&event);
    const uint64_t timeout = (uint64_t)timeout_ms * MS;
    return TimerTimeout(CLOCK_MONOTONIC, flags, &event, &timeout, NULL);
}

int ipc_send(int coid, const wire *request, size_t length, wire *reply, unsigned timeout_ms)
{
    *reply = (wire){0};
    if (arm(_NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, timeout_ms) < 0) return -1;
    const long value = MsgSend(coid, request, length, reply, sizeof *reply);
    if (value < 0) return -1;
    if (reply->type != W_REPLY || !shape(reply) || value != (long)reply->length ||
        reply->word[R_STATE] > FL_REVALIDATING || reply->word[R_REASON] > FL_WITNESS_DISAGREEMENT ||
        reply->word[R_HYPOTHESIS] > FL_NO_SOURCE || reply->word[R_ALLOW] > 1 ||
        reply->word[R_PID] == 0 || reply->word[R_PID] > INT_MAX ||
        reply->word[R_ERROR] > INT_MAX || reply->word[R_OUTCOME] > OUTCOME_UNKNOWN) {
        errno = EPROTO;
        return -1;
    }
    return 0;
}

int ipc_call(const char *role, const wire *request, wire *reply, unsigned timeout_ms)
{
    int peer;
    const int coid = ipc_connect(role, &peer);
    if (coid < 0) return -1;
    int status = ipc_send(coid, request, request->length, reply, timeout_ms);
    if (status == 0 && reply->word[R_PID] != (uint64_t)peer) {
        errno = EPROTO;
        status = -1;
    }
    const int error = errno;
    (void)ConnectDetach(coid);
    errno = error;
    return status;
}

void ipc_reject(int rcvid, int error)
{
    if (MsgError(rcvid, error) < 0 && errno != ESRCH) perror("MsgError");
}

int ipc_receive(int chid, wire *request, struct _msg_info *info, unsigned timeout_ms)
{
    union { wire message; struct _pulse pulse; } buffer = {0};
    if (arm(_NTO_TIMEOUT_RECEIVE, timeout_ms) < 0) return -1;
    const rcvid_t rcvid = MsgReceive(chid, &buffer, sizeof buffer, info);
    if (rcvid < 0) return errno == ETIMEDOUT || errno == EINTR ? 0 : -1;
    if (rcvid == 0) {
        if (buffer.pulse.code == _PULSE_CODE_DISCONNECT) {
            (void)ConnectDetach(buffer.pulse.scoid);
        } else {
            fprintf(stderr, "pulse code=%d ignored (no unblock-delegation channel flag)\n",
                    buffer.pulse.code);
        }
        return 0;
    }
    const wire *message = &buffer.message;
    if (info->msglen < 8 || info->msglen != info->srcmsglen ||
        info->msglen != message->length || !shape(message) || message->type == W_REPLY ||
        info->dstmsglen < 8 + 8 * R_WORDS) {
        printf("{\"env\":\"qnx\",\"event\":\"protocol_reject\",\"pid\":%d,"
               "\"client_pid\":%d,\"bytes\":%" PRId64 ",\"type\":%u,\"version\":%u,"
               "\"reason\":\"BAD_WIRE\"}\n",
               getpid(), info->pid, (int64_t)info->srcmsglen, (unsigned)message->type,
               (unsigned)message->version);
        ipc_reject(rcvid, EPROTO);
        return -2;
    }
    *request = *message;
    return rcvid;
}

void ipc_respond(int rcvid, const wire *reply)
{
    if (MsgReply(rcvid, (long)reply->length, reply, reply->length) < 0) {
        if (errno != ESRCH) {
            perror("MsgReply");
            ipc_reject(rcvid, EIO);
        }
#ifdef FL_RACE_TEST
        else {
            printf("{\"event\":\"late_reply\",\"errno\":%d,\"pid\":%d}\n", ESRCH, getpid());
        }
#endif
    }
}

void ipc_start_log(const char *role, int chid)
{
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    printf("{\"env\":\"qnx\",\"event\":\"start\",\"role\":\"%s\",\"pid\":%d,\"chid\":%d}\n",
           role, getpid(), chid);
}

#ifdef FL_RACE_TEST
bool ipc_race_barrier(const char *phase, uint64_t command, uint64_t epoch, uint64_t expiry)
{
    char armed[64], ready[64], release[64];
    snprintf(armed, sizeof armed, "race.%s.arm", phase);
    snprintf(ready, sizeof ready, "race.%s.ready", phase);
    snprintf(release, sizeof release, "race.%s.release", phase);
    if (unlink(armed) < 0) return errno == ENOENT;
    const uint64_t start = ipc_now();
    if (start == 0 || start > UINT64_MAX - UINT64_C(2000000000)) return false;
    printf("{\"event\":\"barrier\",\"phase\":\"%s\",\"pid\":%d,\"command\":%" PRIu64
           ",\"epoch\":%" PRIu64 ",\"event_ns\":%" PRIu64 ",\"expiry_ns\":%" PRIu64 "}\n",
           phase, getpid(), command, epoch, start, expiry);
    FILE *marker = fopen(ready, "w");
    if (marker == NULL || fclose(marker) != 0) return false;
    const struct timespec poll = {.tv_nsec = 100000};
    for (;;) {
        if (unlink(release) == 0) {
            const uint64_t now = ipc_now();
            printf("{\"event\":\"barrier_release\",\"phase\":\"%s\",\"pid\":%d,"
                   "\"command\":%" PRIu64 ",\"event_ns\":%" PRIu64 ",\"expiry_ns\":%" PRIu64
                   ",\"deadline_open\":%d}\n", phase, getpid(), command, now, expiry,
                   now != 0 && now < expiry);
            return true;
        }
        const uint64_t now = ipc_now();
        if (now < start || now - start >= UINT64_C(2000000000)) return false;
        (void)nanosleep(&poll, NULL);
    }
}
#endif
