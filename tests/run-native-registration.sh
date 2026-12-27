#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

dbus-run-session -- bash <<'INNER'
set -euo pipefail

export ASAN_OPTIONS=detect_leaks=1
export UBSAN_OPTIONS=halt_on_error=1

work="build/patch-test/006e3c5c"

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

echo "Compositor owner: $owner"

check_bindings() {
    local expected="$1"
    local actual

    actual=$(busctl --user call \
        "$service" "$path" "$service" BindingCount)

    echo "Binding count: $actual"

    test "$actual" = "u $expected"
}

run_client() {
    timeout 10s "$work/client" "$owner" "$1"
}

echo "=== Initial state ==="

check_bindings 0

echo "=== Normal registration ==="

run_client register
check_bindings 1

echo "=== Duplicate registration ==="

run_client duplicate
check_bindings 1

echo "=== Shortcut conflict ==="

run_client conflict
check_bindings 1

echo "=== Normal rollback ==="

run_client cleanup
check_bindings 0

echo "=== Repeated cleanup ==="

run_client cleanup
check_bindings 0

echo "=== Shortcut reuse ==="

run_client register
check_bindings 1

run_client cleanup
check_bindings 0

echo "=== Registration timeout ==="

run_client timeout
check_bindings 1

echo "PASS: registration exists despite timeout"

echo "=== Timeout rollback ==="

run_client cleanup
check_bindings 0

echo "PASS: timeout registration removed"

echo "=== Reuse after timeout rollback ==="

run_client register
check_bindings 1

run_client cleanup
check_bindings 0

busctl --user call \
    "$service" "$path" "$service" Quit

wait "$pid"

trap - EXIT

echo "ALL NATIVE REGISTRATION TESTS PASSED"
INNER
