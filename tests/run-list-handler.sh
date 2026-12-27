#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

dbus-run-session -- bash <<'INNER'
set -euo pipefail

export ASAN_OPTIONS=detect_leaks=1
export UBSAN_OPTIONS=halt_on_error=1

binary="build/patch-test/006e3d1/test-handler"

service="org.cutefish.TestPortal"
path="/org/freedesktop/portal/desktop"
interface="org.freedesktop.impl.portal.GlobalShortcuts"

control="/org/cutefish/TestControl"
control_interface="org.cutefish.TestControl"

"$binary" &
pid=$!

trap 'kill "$pid" 2>/dev/null || true' EXIT

ready=0

for i in $(seq 1 50); do
    if busctl --user --no-pager introspect \
        "$service" "$control" >/dev/null 2>&1; then
        ready=1
        break
    fi

    sleep 0.1
done

test "$ready" -eq 1

echo "PASS: list portal ready"

version=$(busctl --user get-property \
    "$service" "$path" "$interface" version)

test "$version" = "u 2"

echo "PASS: interface version"

if result=$(gdbus call --session \
    --dest "$service" \
    --object-path "$path" \
    --method "$interface.CreateSession" \
    /org/freedesktop/portal/desktop/request/1_42/test \
    /org/freedesktop/portal/desktop/session/1_42/test \
    com.discordapp.Discord \
    '{}' 2>&1); then
    echo "FAIL: unauthorized CreateSession"
    exit 1
fi

grep -q 'org.freedesktop.DBus.Error.AccessDenied' \
    <<< "$result"

grep -q 'Unauthorized desktop portal frontend' \
    <<< "$result"

echo "PASS: CreateSession authorization"

if result=$(gdbus call --session \
    --dest "$service" \
    --object-path "$path" \
    --method "$interface.BindShortcuts" \
    /org/freedesktop/portal/desktop/request/1_42/bind \
    /org/freedesktop/portal/desktop/session/1_42/test \
    "[('mute', {'description': <'Toggle Mute'>, 'preferred_trigger': <'CTRL+SHIFT+m'>})]" \
    "" '{}' 2>&1); then
    echo "FAIL: unauthorized BindShortcuts"
    exit 1
fi

grep -q 'org.freedesktop.DBus.Error.AccessDenied' \
    <<< "$result"

grep -q 'Unauthorized desktop portal frontend' \
    <<< "$result"

echo "PASS: BindShortcuts authorization"

echo "=== ListShortcuts authorization ==="

if result=$(gdbus call --session \
    --dest "$service" \
    --object-path "$path" \
    --method "$interface.ListShortcuts" \
    /org/freedesktop/portal/desktop/request/1_42/list \
    /org/freedesktop/portal/desktop/session/1_42/test \
    2>&1); then

    echo "FAIL: unauthorized ListShortcuts accepted"
    exit 1
fi

echo "$result"

grep -Fq 'org.freedesktop.DBus.Error.AccessDenied' \
    <<< "$result"

grep -Fq 'Unauthorized desktop portal frontend' \
    <<< "$result"

echo "PASS: ListShortcuts authorization"

echo "=== Repeated unauthorized requests ==="

for i in $(seq 1 10); do
    if result=$(gdbus call --session \
        --dest "$service" \
        --object-path "$path" \
        --method "$interface.ListShortcuts" \
        "/org/freedesktop/portal/desktop/request/1_42/list$i" \
        /org/freedesktop/portal/desktop/session/1_42/test \
        2>&1); then

        echo "FAIL: repeated unauthorized request accepted"
        exit 1
    fi

    grep -Fq 'org.freedesktop.DBus.Error.AccessDenied' \
        <<< "$result"
done

echo "PASS: repeated unauthorized requests rejected"


pending=$(busctl --user call \
    "$service" "$control" "$control_interface" Pending)

test "$pending" = "u 0"

echo "PASS: no pending requests"

busctl --user call \
    "$service" "$control" "$control_interface" Quit

wait "$pid"

trap - EXIT

echo "ALL LIST HANDLER TESTS PASSED"
INNER
