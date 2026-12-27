#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

dbus-run-session -- bash <<'INNER'
set -euo pipefail

export ASAN_OPTIONS=detect_leaks=1
export UBSAN_OPTIONS=halt_on_error=1

work="build/patch-test/006e3d2h4e2"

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

owner=$(busctl --user call \
    org.freedesktop.DBus \
    /org/freedesktop/DBus \
    org.freedesktop.DBus \
    GetNameOwner s "$service" |
    awk -F'"' '{print $2}')

test -n "$owner"

echo "Simulated compositor owner: $owner"

for scenario in \
    mixed \
    complete \
    denied \
    malformed \
    partial-zero
do
    echo
    echo "=== Testing $scenario ==="

    timeout 15s "$work/client" \
        "$owner" "$scenario"
done

busctl --user call \
    "$service" "$path" "$service" Quit

wait "$pid"

trap - EXIT

echo
echo "ALL NATIVE PREFERRED RESOLVER TESTS PASSED"
INNER
