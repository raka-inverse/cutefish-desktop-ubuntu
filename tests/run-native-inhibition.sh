#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

dbus-run-session -- bash <<'INNER'
set -euo pipefail

export ASAN_OPTIONS=detect_leaks=1
export UBSAN_OPTIONS=halt_on_error=1

work="build/patch-test/006e3d2f2"
service="org.cutefish.Shortcuts1"
path="/org/cutefish/Shortcuts1"

"$work/server" &
pid=$!

trap 'kill "$pid" 2>/dev/null || true' EXIT

ready=0

for i in $(seq 1 50); do
    if busctl --user --no-pager introspect \
        "$service" "$path" >/dev/null 2>&1; then

        ready=1
        break
    fi

    sleep 0.1
done

test "$ready" -eq 1

check_inactive() {
    local state

    for i in $(seq 1 30); do
        state=$(busctl --user call \
            "$service" "$path" "$service" Active)

        if [[ "$state" == "b false" ]]; then
            echo "PASS: inhibition inactive"
            return 0
        fi

        sleep 0.05
    done

    echo "FAIL: inhibition remains active"
    return 1
}

echo "=== Initial state ==="
check_inactive

echo "=== Ownership and release ==="
timeout 10s "$work/client" normal
check_inactive

echo "=== Lost acquisition reply ==="

busctl --user call \
    "$service" "$path" "$service" TimeoutNext

timeout 10s "$work/client" timeout
check_inactive

echo "=== Recorder disconnect ==="
timeout 10s "$work/client" disconnect
check_inactive

echo "=== Destructor cleanup ==="
timeout 10s "$work/client" destructor
check_inactive

echo "=== Final reuse ==="
timeout 10s "$work/client" normal
check_inactive

busctl --user call \
    "$service" "$path" "$service" Quit

wait "$pid"

trap - EXIT

echo "ALL NATIVE INHIBITION TESTS PASSED"
INNER
