#!/usr/bin/env bash
# A4 regression + interactive evidence. No privileged or destructive actions.
set -uo pipefail
umask 077
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
[[ -f "$repo/versions.lock" && -f "$repo/tests/cutefish-r3-test.sh" ]] || { echo "Run from the port checkout; original runner missing." >&2; exit 2; }
(( EUID != 0 )) || { echo "Run as your desktop user, not sudo." >&2; exit 2; }
[[ "${1:-}" == "" || "${1:-}" == --guided ]] || { echo "Usage: $0 [--guided]" >&2; exit 2; }
guided=0
[[ "${1:-}" == --guided ]] && guided=1
if (( guided )) && [[ ! -t 0 ]]; then echo "Guided mode requires a terminal."; exit 2; fi
mkdir -p "$repo/logs/desktop-tests/A4" || exit 2
log=$(mktemp --suffix=.txt "$repo/logs/desktop-tests/A4/refinement-$(date +%Y%m%d-%H%M%S)-XXXXXX") || exit 2
exec > >(tee "$log") 2>&1
printf 'A4 runtime evidence | %s\nSession: %s | Wayland: %s\n' "$(date -Is)" "${XDG_CURRENT_DESKTOP:-unknown}" "${WAYLAND_DISPLAY:-unset}"
git -C "$repo" log -1 --format='HEAD: %h %s'
dpkg-query -W -f='${Package} ${Version}\n' cutefish-compositor cutefish-settings 2>&1 || true
for app in cutefish-compositor cutefish-settings; do
    bin=$(command -v "$app" 2>/dev/null || true)
    [[ -n "$bin" ]] && sha256sum "$bin"
done
printf '\n=== Original A4 probes ===\n'
bash "$repo/tests/cutefish-r3-test.sh" --milestone A4 --label after
probe_rc=$?
printf 'Original runner exit status: %d\n' "$probe_rc"
printf '\n=== Dock service introspection (read-only) ===\n'
dock_rc=0
if command -v busctl >/dev/null && command -v timeout >/dev/null; then
    if dock_api=$(timeout 8s busctl --user --no-pager introspect org.cutefish.Dock /Dock org.cutefish.Dock 2>&1); then
        printf '%s\n' "$dock_api"
        for method in setDirection setIconSize setVisibility setStyle setGlassTint setMinimizedArea setMinimizeEffect setMagnifiedIconSize; do
            if awk -v method=".$method" '$1 == method && $2 == "method" {found=1} END {exit !found}' <<< "$dock_api"; then
                printf '[OK] Dock %s method\n' "$method"
            else
                printf '[FAIL] Dock %s method missing\n' "$method"
                dock_rc=1
            fi
        done
    else
        printf '[FAIL] Dock service introspection failed: %s\n' "$dock_api"
        dock_rc=1
    fi
else
    printf '[SKIP] busctl or timeout not available.\n'
fi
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
    printf '\n=== Guided A4 checks ===\nSave work first; the script never changes settings or closes applications. Restore any preferences changed during manual testing.\n'
    ask "Dock glass and running indicators" "Inspect Dock on light and dark wallpaper/theme. Running dots remain visible, icon and separator layout correct. Change Glass Tint only if desired; restore original setting."
    ask "Last-focused window" "Open three disposable native Terminal windows (A/B/C), focus B, then another app. Click Terminal Dock icon once: B should come forward. Click again while Terminal is active: another Terminal window should activate instead of launching a fourth."
    ask "Remembered window after close" "Minimize Terminal A, focus C, switch to another app. Right-click A thumbnail and Close without activating another Terminal window. Click Dock Terminal: C should return if C was last focused. Skip if A has unsaved work or focus changes."
    ask "Window menu states" "Minimize a disposable Terminal or File Manager window. Right-click its application icon: window entries should identify Minimized; current window retains check mark. Select the minimized entry and verify it restores the correct window."
    ask "Launch Again" "Right-click a running, desktop-entry-backed disposable app such as Terminal. Select Launch Again. It should invoke the existing app launcher (Terminal should open a new window; single-instance apps may simply activate). No arbitrary command execution."
    ask "Context-menu switching" "Right-click two different running application icons in quick succession, then click a third icon. Menu content must correspond to the requested icon, not a stale application. Check Escape and click outside, no stuck magnification or popup."
    ask "Long tooltip" "Minimize a browser window with a long tab title, hover its Dock thumbnail. Tooltip should stay within the work area, elide long text, and remain legible. Check a short app-name tooltip too."
    ask "Magnification and hover" "With magnification enabled in Dock settings, move cursor slowly across all icons and then away. No flicker, stuck enlargement, clipping or cursor dead zones. Restore original setting."
    ask "Minimized thumbnails and restore" "Minimize two disposable windows, confirm both thumbnails appear if Minimized Area is enabled, restore them separately; no blank or mismatched thumbnail. Restore original setting."
    ask "Pin/unpin and grouping" "Use a disposable app to test Keep in Dock / Remove from Dock, drag reorder if desired, open two windows and confirm only one application icon. Restore original pins/order."
    ask "Dock visibility modes" "Test Always Show, auto-hide and intelligent hide in settings. Maximize/unmaximize a window and reveal Dock from the edge. Restore original visibility settings."
    ask "Fullscreen and Firefox" "Enter/exit Firefox fullscreen (F11), check Dock hides/reveals according to mode, Firefox grouping and global menu on exit. Test a normal native app fullscreen if supported; skip unavailable cases."
    ask "Dock positioning and size" "If safe, briefly use left/right position and adjust icon size; check tooltip and context menu remain on-screen and layout is usable. Restore position and size."
    ask "A1–A3 regression" "Verify About Computer, menu bar global menu, Control Center sliders/mute, Display Settings link and Recent Items still work. Force Quit warning: cancel only. No reboot/shutdown or network disconnect."
    printf '\nUser-observed checks: PASS=%d FAIL=%d SKIP=%d\n' "$ok" "$fail" "$skip"
else
    printf '\n[SKIP] Guided mode not requested.\n'
fi
printf 'A4 refinement log: %s\n' "$log"
(( probe_rc == 0 && dock_rc == 0 && fail == 0 ))
