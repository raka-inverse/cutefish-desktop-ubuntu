#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

dbus-run-session -- bash <<'INNER'
set -euo pipefail

export ASAN_OPTIONS=detect_leaks=1
export UBSAN_OPTIONS=halt_on_error=1

server="build/patch-test/006e3c5c/server"
client="build/patch-test/006e3c5c/client"
transaction="build/patch-test/006e3c5d/test-transaction"

service="org.cutefish.Shortcuts1"
path="/org/cutefish/Shortcuts1"

"$server" &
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

check_bindings() {
    local expected="$1"
    local actual

    actual=$(busctl --user call \
        "$service" "$path" "$service" BindingCount)

    echo "Binding count: $actual"

    test "$actual" = "u $expected"
}

echo "=== Initial state ==="

check_bindings 0

echo "=== Successful transaction ==="

timeout 15s "$transaction" "$owner" success

check_bindings 2

echo "=== Explicit cleanup after commit ==="

timeout 10s "$client" "$owner" cleanup

check_bindings 0

echo "=== Automatic timeout rollback ==="

timeout 15s "$transaction" "$owner" timeout

check_bindings 0

echo "=== Simulated ownership revocation ==="

timeout 15s "$transaction" "$owner" revoke

check_bindings 0

echo "=== Cancellation during registration ==="

timeout 15s "$transaction" "$owner" cancel

check_bindings 0

echo "=== Reuse after automatic rollback ==="

timeout 15s "$transaction" "$owner" success

check_bindings 2

timeout 10s "$client" "$owner" cleanup

check_bindings 0

busctl --user call \
    "$service" "$path" "$service" Quit

wait "$pid"

trap - EXIT

echo "ALL AUTOMATIC TRANSACTION TESTS PASSED"
INNER
