#!/bin/sh
set -eu
umask 077
case $(uname -a) in QNX*" x86_64") ;; *) exit 2 ;; esac
uname -a
openssl dgst -sha256 framelock_safety framelock_motion_sim framelock_sensor_sim framelock_ctl qnx-e2e.sh

trial() (
    scenario=$1
    mkdir "$scenario"
    cd "$scenario"
    s= m= v= client=
    printf 'BEGIN_RACE %s\n' "$scenario"
    cleanup() {
        for pid in "$client" "$v" "$m" "$s"; do
            if [ -n "$pid" ]; then kill "$pid" 2>/dev/null || :; wait "$pid" 2>/dev/null || :; fi
        done
        for name in safety motion sensor tick; do
            if [ -f "$name.log" ]; then printf 'LOG %s\n' "$name"; cat "$name.log"; fi
        done
        printf 'END_RACE %s\n' "$scenario"
    }
    trap cleanup EXIT
    trap 'exit 2' HUP INT TERM
    ready() {
        n=0
        while ! ../framelock_ctl "$1" >/dev/null 2>&1; do
            n=$((n+1))
            [ "$n" -lt 7 ] || exit 2
            sleep 1
        done
    }
    start_safety() {
        printf '$ ../framelock_safety %s %s\n' "$s" "$m"
        ../framelock_safety "$s" "$m" >>safety.log 2>&1 & v=$!
        ready safety
    }
    kill_safety() {
        printf '$ kill -KILL %s; wait %s\n' "$v" "$v"
        kill -KILL "$v"
        collect_safety
    }
    collect_safety() {
        signal_exit=0
        wait "$v" 2>/dev/null || signal_exit=$?
        printf 'old_safety_exit=%s\n' "$signal_exit"
        v=
    }
    barrier() {
        n=0
        while [ ! -f "race.$1.ready" ]; do
            n=$((n+1))
            [ "$n" -lt 300000 ] || exit 2
        done
        printf 'READY %s\n' "$1"
    }
    printf '$ ../framelock_sensor_sim 731 0\n'
    ../framelock_sensor_sim 731 0 >sensor.log 2>&1 & s=$!
    printf '$ ../framelock_motion_sim %s\n' "$s"
    ../framelock_motion_sim "$s" >motion.log 2>&1 & m=$!
    ready sensor
    ready pose
    start_safety
    printf 'PIDS sensor=%s motion=%s safety=%s\n' "$s" "$m" "$v"
    for pid in "$s" "$m" "$v"; do pidin -p "$pid" -F '%a %28n %J'; done
    ../framelock_ctl healthy
    printf 'POSE before\n'
    ../framelock_ctl pose
    case "$scenario" in
        pre-request) kill_safety ;;
        crash-reply) : >race.crash-received ;;
        stall-reply) : >race.received.arm ;;
        post-grant) : >race.crash-granted ;;
        commit-no-reply) : >race.crash-committed ;;
        stale-acquisition) : >race.stale ;;
        malformed-float) : >race.nan ;;
    esac
    printf '$ ../framelock_ctl healthy # challenged tick\n'
    ../framelock_ctl healthy >tick.log 2>&1 & client=$!
    case "$scenario" in
        crash-reply|post-grant|commit-no-reply)
            wait "$client"
            client=
            collect_safety
            [ "$signal_exit" -eq 137 ]
            ;;
        stall-reply)
            barrier received
            wait "$client"
            client=
            : >race.received.release
            ready safety
            ;;
    esac
    if [ -n "$client" ]; then wait "$client"; client=; fi
    printf 'POSE after\n'
    ../framelock_ctl pose
    case "$scenario" in
        pre-request|crash-reply|post-grant|commit-no-reply)
        start_safety
        ../framelock_ctl safety
        ../framelock_ctl old
        ../framelock_ctl healthy
        printf 'POSE restart\n'
        ../framelock_ctl pose
        ../framelock_ctl begin
        ../framelock_ctl healthy
        ../framelock_ctl healthy
        ../framelock_ctl finish
        ../framelock_ctl healthy
        printf 'POSE recovered\n'
        ../framelock_ctl pose
        ;;
    esac
)

for case in pre-request crash-reply stall-reply post-grant commit-no-reply stale-acquisition malformed-float; do
    trial "$case"
done
printf 'guest_race_exit=0\n'
