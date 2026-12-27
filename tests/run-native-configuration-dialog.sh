#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

dbus-run-session -- bash <<'INNER'
set -euo pipefail

work="build/patch-test/006e3d2h4d2"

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

echo "Validation server owner: $owner"
echo "Wayland display: ${WAYLAND_DISPLAY:-unset}"
echo "Starting reusable configuration dialog"

timeout --kill-after=3s 300s \
    "$work/gui" "$owner"

busctl --user call \
    "$service" "$path" "$service" Quit

wait "$pid"

trap - EXIT

echo "REUSABLE DIALOG SESSION FINISHED"
INNER
