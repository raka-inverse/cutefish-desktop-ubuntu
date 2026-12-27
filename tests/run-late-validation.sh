#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

dbus-run-session -- bash <<'INNER'
set -euo pipefail

export ASAN_OPTIONS=detect_leaks=1
export UBSAN_OPTIONS=halt_on_error=1

work="build/patch-test/006e3d2i5"

service="org.cutefish.Shortcuts1"
path="/org/cutefish/Shortcuts1"

log="$work/server.log"

"$work/server" > "$log" 2>&1 &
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

echo "Simulated compositor: $owner"

for scenario in normal cancel destroy; do
    echo
    echo "=== Testing $scenario ==="

    timeout 10s "$work/client" \
        "$owner" "$scenario"
done

busctl --user call \
    "$service" "$path" "$service" Quit

wait "$pid"

trap - EXIT

echo
echo "=== Server log ==="

cat "$log"

test "$(grep -c 'SERVER: validation pending' \
    "$log")" -eq 3

test "$(grep -c 'SERVER: delayed response completed' \
    "$log")" -eq 3

echo
echo "PASS: all three delayed replies generated"
echo "ALL LATE VALIDATION TESTS PASSED"
INNER
