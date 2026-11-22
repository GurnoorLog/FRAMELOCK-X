#!/bin/sh
# Launch inside the disposable deployment directory.
set -eu
umask 077
base=$(pwd)
case $(uname -s) in QNX) ;; *) exit 2 ;; esac
uname -a
printf '$ openssl dgst -sha256 <deployed files>\n'
for app in framelock_safety framelock_sensor_sim framelock_motion_sim framelock_ctl verifier_tests framelock_hello qnx-e2e.sh; do
    openssl dgst -sha256 "$app"
done
printf '$ ./framelock_hello\n'
./framelock_hello
printf 'hello_exit=0\n$ ./verifier_tests\n'
./verifier_tests
printf 'verifier_exit=0\n'

run() (
    cd "$base"
    mkdir "$1"
    cd "$1"
    sensor= motion= safety=
    cleanup() {
        if [ -n "$safety" ]; then kill -CONT "$safety" 2>/dev/null || :; fi
        for pid in "$safety" "$motion" "$sensor"; do
            if [ -n "$pid" ]; then
                kill "$pid" 2>/dev/null || :
                wait "$pid" 2>/dev/null || :
            fi
        done
        for name in safety sensor motion restart; do
            if [ -f "$name.jsonl" ]; then
                printf 'BEGIN_LOG %s\n' "$name"
                cat "$name.jsonl"
                printf 'END_LOG %s\n' "$name"
            fi
            if [ -s "$name.stderr" ]; then
                printf 'BEGIN_STDERR %s\n' "$name"
                cat "$name.stderr"
                printf 'END_STDERR %s\n' "$name"
            fi
        done
        printf 'END_RUN %s\n' "$1"
    }
    trap 'cleanup "$1"' EXIT
    trap 'exit 2' HUP INT TERM
    ctl() {
        printf '$ ../framelock_ctl %s\n' "$*"
        ../framelock_ctl "$@"
    }
    mark() { printf '{"env":"qnx","event":"mark","test":"%s"}\n' "$1"; }
    ready() {
        tries=0
        while ! ../framelock_ctl "$1" >/dev/null 2>&1; do
            tries=$((tries + 1))
            [ "$tries" -lt 8 ] || return 2
            sleep 1
        done
    }
    recover() {
        ctl begin
        ctl healthy
        ctl healthy
        ctl finish
    }
    printf 'BEGIN_RUN %s\n' "$1"
    printf '$ ../framelock_sensor_sim 731 0\n'
    ../framelock_sensor_sim 731 0 >sensor.jsonl 2>sensor.stderr &
    sensor=$!
    printf '$ ../framelock_motion_sim %s\n' "$sensor"
    ../framelock_motion_sim "$sensor" >motion.jsonl 2>motion.stderr &
    motion=$!
    printf '$ ../framelock_safety %s %s\n' "$sensor" "$motion"
    ../framelock_safety "$sensor" "$motion" >safety.jsonl 2>safety.stderr &
    safety=$!
    ready sensor
    ready pose
    ready safety
    printf 'PIDS sensor=%s motion=%s safety=%s\n' "$sensor" "$motion" "$safety"
    for pid in "$sensor" "$motion" "$safety"; do
        printf '$ pidin -p %s -F "%%a %%28n %%J"\n' "$pid"
        pidin -p "$pid" -F '%a %28n %J'
    done
    ctl sensor
    ctl pose
    ctl safety

    mark T6
    ctl probe short
    ctl probe version
    ctl probe length
    ctl probe bypass
    ctl safety
    ctl pose

    mark T1
    ctl healthy
    ctl healthy
    ctl pose

    mark T2
    ctl fault
    ctl healthy
    ctl healthy
    ctl pose

    mark T3
    ctl begin
    ctl healthy
    ctl finish
    ctl healthy
    ctl finish
    ctl old
    ctl healthy
    ctl pose

    mark T4
    ctl ambiguous
    ctl healthy
    ctl pose
    recover
    ctl missing
    ctl missing
    ctl pose
    recover

    mark T7
    ctl duplicate
    ctl expired
    sleep 1
    ctl nodata
    ctl pose
    recover
    ctl healthy

    mark T5
    printf '$ kill -STOP %s\n' "$safety"
    kill -STOP "$safety"
    ctl healthy
    ctl pose
    printf '$ kill -CONT %s\n' "$safety"
    kill -CONT "$safety"
    printf '$ kill -KILL %s\n' "$safety"
    kill -KILL "$safety"
    wait "$safety" 2>/dev/null || :
    safety=
    ctl healthy
    ctl healthy
    ctl pose

    mark T8
    printf '$ ../framelock_safety %s %s # restart in same epoch directory\n' "$sensor" "$motion"
    ../framelock_safety "$sensor" "$motion" >restart.jsonl 2>restart.stderr &
    safety=$!
    ready safety
    printf 'RESTART_PID safety=%s\n' "$safety"
    printf '$ pidin -p %s -F "%%a %%28n %%J"\n' "$safety"
    pidin -p "$safety" -F '%a %28n %J'
    ctl safety
    ctl old
    ctl healthy
    ctl pose
    recover
    ctl healthy
    ctl pose
)

run repeat-a
run repeat-b
printf 'guest_harness_exit=0\n'
