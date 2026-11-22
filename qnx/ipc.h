#ifndef FRAMELOCK_IPC_H
#define FRAMELOCK_IPC_H

#if !defined(__QNXNTO__) || !defined(__x86_64__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "Native FRAMELOCK-X IPC requires little-endian QNX Neutrino x86-64"
#endif

#include "verifier.h"
#include <sys/neutrino.h>
#include <sys/iomsg.h>

enum { IPC_VERSION = 2, IPC_WORDS = 48, MS = 1000000,
       SAFETY_MS = 20, MOTION_MS = 120, CLI_MS = 250, RECOVERY_SETS = 2 };
enum {
    W_STATUS = 0x5200, W_POSE, W_OBSERVE, W_TRANSACTION, W_BEGIN, W_FINISH,
    W_STEP, W_CONTROL, W_REPLY, W_OBSERVE_WITNESS
};
enum { A_EPOCH, A_SESSION, A_ID, A_CREATED, A_EXPIRES, A_DURATION, A_X, A_Y, A_TH, A_WORDS };
enum { O_SOURCE, O_FRAME, O_SEQUENCE, O_CAPTURE, O_X, O_Y, O_TH, O_SIGMA, O_ANGLE_SIGMA,
       O_VALID, O_SESSION, O_WORDS };
enum { X_VERSION, X_SOURCE, X_CAL, X_FRAME, X_VALID, X_EPOCH, X_SESSION,
       X_SEQUENCE, X_CAPTURE, X_RANGES, X_SIGMA = X_RANGES + FL_WITNESS_LANDMARKS, X_WORDS };
enum {
    R_STATE, R_REASON, R_ALLOW, R_EPOCH, R_SESSION, R_INSTANCE, R_EXPIRY, R_RECOVERY,
    R_AGE, R_HYPOTHESIS, R_PID, R_X, R_Y, R_TH, R_ERROR, R_COMMAND,
    R_OUTCOME = R_COMMAND + A_WORDS, R_COMMIT_NS, R_LAST_EPOCH, R_LAST_SESSION, R_LAST_ID,
    R_WORDS
};
enum { OUTCOME_KNOWN, OUTCOME_UNAVAILABLE, OUTCOME_UNKNOWN };
enum { STEP_NORMAL, STEP_DUPLICATE, STEP_EXPIRED, STEP_OLD };
enum { C_HEALTHY, C_FAULT, C_AMBIGUOUS, C_MISSING, C_BEGIN, C_FINISH, C_DUPLICATE,
       C_EXPIRED, C_OLD, C_NODATA, C_SHARED, C_WITNESS_BAD, C_WITNESS_CORRELATED,
       C_WITNESS_STALE, C_WITNESS_LOST, C_WITNESS_CAL, C_GUIDED_BEGIN,
       C_GUIDED_SAMPLE, C_GUIDED_COLLECT, C_GUIDED_FINISH, C_LAST };

/* The first eight bytes and every payload word have asserted offsets. No core
 * struct crosses the channel. Floating point words are IEEE binary64 bit patterns. */
typedef struct {
    uint16_t type, version;
    uint32_t length;
    uint64_t word[IPC_WORDS];
} wire;

uint64_t ipc_now(void);
int ipc_pid(const char *arg);
uint64_t ipc_session(uint64_t epoch, unsigned role);
wire ipc_packet(uint16_t type, unsigned words);
wire ipc_reply(void);
uint64_t ipc_encode(double value);
double ipc_double(uint64_t bits);
bool ipc_pose(const uint64_t *words, fl_pose2 *pose);
void ipc_put_pose(uint64_t *words, fl_pose2 pose);
int ipc_publish(const char *role);
int ipc_connect(const char *role, int *peer);
int ipc_send(int coid, const wire *request, size_t length, wire *reply, unsigned timeout_ms);
int ipc_call(const char *role, const wire *request, wire *reply, unsigned timeout_ms);
int ipc_receive(int chid, wire *request, struct _msg_info *info, unsigned timeout_ms);
void ipc_respond(int rcvid, const wire *reply);
void ipc_reject(int rcvid, int error);
void ipc_start_log(const char *role, int chid);
#ifdef FL_RACE_TEST
bool ipc_race_barrier(const char *phase, uint64_t command, uint64_t epoch, uint64_t expiry);
#endif

#endif
