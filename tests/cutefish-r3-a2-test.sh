#!/usr/bin/env bash
# A2 regression + interactive evidence. No privileged or destructive actions.
set -uo pipefail
umask 077
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
[[ -f "$repo/versions.lock" && -f "$repo/tests/cutefish-r3-test.sh" ]] || { echo "Run from the port checkout; original runner missing." >&2; exit 2; }
(( EUID != 0 )) || { echo "Run as your desktop user, not sudo." >&2; exit 2; }
[[ "${1:-}" == "" || "${1:-}" == --guided ]] || { echo "Usage: $0 [--guided]" >&2; exit 2; }
guided=0
[[ "${1:-}" == --guided ]] && guided=1
if (( guided )) && [[ ! -t 0 ]]; then echo "Guided mode requires a terminal."; exit 2; fi
mkdir -p "$repo/logs/desktop-tests/A2" || exit 2
log=$(mktemp --suffix=.txt "$repo/logs/desktop-tests/A2/refinement-$(date +%Y%m%d-%H%M%S)-XXXXXX") || exit 2
exec > >(tee "$log") 2>&1
printf 'A2 runtime evidence | %s\nSession: %s | Wayland: %s\n' "$(date -Is)" "${XDG_CURRENT_DESKTOP:-unknown}" "${WAYLAND_DISPLAY:-unset}"
git -C "$repo" log -1 --format='HEAD: %h %s'
dpkg-query -W -f='${Package} ${Version}\n' cutefish-compositor cutefish-settings 2>&1 || true
for app in cutefish-compositor cutefish-settings; do
    bin=$(command -v "$app" 2>/dev/null || true)
    [[ -n "$bin" ]] && sha256sum "$bin"
done
printf '\n=== Original A2 probes ===\n'
bash "$repo/tests/cutefish-r3-test.sh" --milestone A2 --label after
probe_rc=$?
printf 'Original runner exit status: %d\n' "$probe_rc"
ok=0; fail=0; skip=0
ask() {
    local title=$1 instructions=$2 answer
    printf '\n%s\n%s\n' "$title" "$instructions"
    while true; do
        printf 'Result [y=pass / n=fail / s=skip]: '
        if ! read -r answer; then answer=s; fi
        case "${answer,,}" in
            y|yes) printf '[PASS] %s\n' "$title"; ((ok+=1)); return ;;
            n|no) printf '[FAIL] %s\n' "$title"; ((fail+=1)); return ;;
            s|skip) printf '[SKIP] %s\n' "$title"; ((skip+=1)); return ;;
            *) echo "Enter y, n or s." ;;
        esac
    done
}
if (( guided )); then
    printf '\n=== Guided A2 checks ===\nSave work first; no automatic display or network changes.\n'
    ask "Menu bar geometry" "At normal resolution: 32px panel, app title readable, right icons aligned, no overlap or clipping."
    ask "Global menu focus" "Focus Files, Settings, Terminal and Firefox in turn. Confirm names and exported menus follow the active app. Check quick app switches."
    ask "Firefox menus" "Use Firefox global File menu to open a disposable new tab; use a safe shortcut shown in the menu. Switch app and return to Firefox. No duplicate/stale menus."
    ask "Overflow More" "If a lower display resolution or a menu-heavy app is available, narrow the available menu space until More appears. Test opening an actual hidden menu and using a safe action. Restore original display settings. If unable to reproduce, skip."
    ask "Overflow focus and keyboard" "With More visible, use arrow keys/Enter/Escape, switch focus and widen the display again. Confirm no stale menu/grab and all titles return. Skip if More cannot be reproduced."
    ask "Status icon layout and panels" "Click Wi-Fi, Bluetooth, volume, battery, Control Center and clock as available. Check stable alignment, correct panel and anchor; do not disconnect Wi-Fi or change devices."
    ask "Menu appearance" "Inspect system, exported application and status right-click menus in light and dark mode. Check consistent corners, readable text and glass; restore theme."
    ask "Status visibility" "Use Menu Bar Settings to hide/show one optional icon and restore it. Confirm correct layout and no clipped global menus."
    ask "Fullscreen" "Press F11 in Firefox and exit fullscreen; verify bar/work area and menus return normally."
    ask "Output change" "If a second monitor or safe resolution change is available, change output/resolution while a popup is open. Verify it closes or reanchors without stale input grab. Restore original arrangement; otherwise skip."
    ask "A1.2 regression" "Confirm GPU model, Recent Items and Force Quit confirmation still appear; cancel Force Quit. No real process termination required."
    printf '\nUser-observed checks: PASS=%d FAIL=%d SKIP=%d\n' "$ok" "$fail" "$skip"
else
    printf '\n[SKIP] Guided mode not requested.\n'
fi
printf 'A2 refinement log: %s\n' "$log"
(( probe_rc == 0 && fail == 0 ))
