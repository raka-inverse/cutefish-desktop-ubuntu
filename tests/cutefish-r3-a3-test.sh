#!/usr/bin/env bash
# A3 regression + interactive evidence. No privileged or destructive actions.
set -uo pipefail
umask 077
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
[[ -f "$repo/versions.lock" && -f "$repo/tests/cutefish-r3-test.sh" ]] || { echo "Run from the port checkout; original runner missing." >&2; exit 2; }
(( EUID != 0 )) || { echo "Run as your desktop user, not sudo." >&2; exit 2; }
[[ "${1:-}" == "" || "${1:-}" == --guided ]] || { echo "Usage: $0 [--guided]" >&2; exit 2; }
guided=0
[[ "${1:-}" == --guided ]] && guided=1
if (( guided )) && [[ ! -t 0 ]]; then echo "Guided mode requires a terminal."; exit 2; fi
mkdir -p "$repo/logs/desktop-tests/A3" || exit 2
log=$(mktemp --suffix=.txt "$repo/logs/desktop-tests/A3/refinement-$(date +%Y%m%d-%H%M%S)-XXXXXX") || exit 2
exec > >(tee "$log") 2>&1
printf 'A3 runtime evidence | %s\nSession: %s | Wayland: %s\n' "$(date -Is)" "${XDG_CURRENT_DESKTOP:-unknown}" "${WAYLAND_DISPLAY:-unset}"
git -C "$repo" log -1 --format='HEAD: %h %s'
dpkg-query -W -f='${Package} ${Version}\n' cutefish-compositor cutefish-settings 2>&1 || true
for app in cutefish-compositor cutefish-settings; do
    bin=$(command -v "$app" 2>/dev/null || true)
    [[ -n "$bin" ]] && sha256sum "$bin"
done
printf '\n=== Original A3 probes ===\n'
bash "$repo/tests/cutefish-r3-test.sh" --milestone A3 --label after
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
    printf '\n=== Guided A3 checks ===\nSave work first; no automatic display or network changes.\n'
    ask "Control Center glass" "Inspect Control Center in light/dark mode and over light/dark backgrounds. Text, tiles, and icons should be readable with consistent translucency and rounded corners; restore theme."
    ask "Brightness percentage" "If the Display slider is available, move it slightly and confirm the displayed percent tracks actual brightness. Restore original level."
    ask "Display Settings link" "Click the Display title or its chevron. Control Center should close and Settings should open Display. It must not change brightness."
    ask "Sound percentage" "Move the Sound slider slightly at a comfortable level; check the percentage and its detail panel. Restore original volume."
    ask "Mute synchronization" "Mute with a hardware key or Sound Settings. Both the main Sound tile and volume panel should show Muted and zero audible level. Unmute without moving the slider: the remembered level should return. If initially muted, restore that state."
    ask "Wi-Fi" "Inspect Wi-Fi state and network detail, including Settings link. Do not disconnect the active connection."
    ask "Bluetooth" "Inspect Bluetooth state, device list and Settings link if supported. Do not unpair devices."
    ask "Ethernet coexistence" "If Ethernet is available, inspect Control Center with Wi-Fi and Bluetooth both available. Ethernet must not hide; test its detail and settings. Skip if no cable/hardware; do not disrupt current network."
    ask "Battery and sound output" "Open Battery and Sound panels from the bar. Verify battery status/percent and current output match Settings. No power profile change or external audio rerouting required."
    ask "Media and privacy" "If possible, test play/pause on disposable media and inspect the camera/microphone privacy indicators. Avoid turning camera/microphone on for testing; skip if no suitable media or usage."
    ask "Animation and dismissal" "Open/close Control Center and its detail pages repeatedly, use Esc and click outside. Check no clipped sliders or stuck mouse/keyboard grab. Restore the main panel."
    ask "A1/A2 regression" "Verify menu bar layout, Firefox global menu, About Computer, Recent Items and Force Quit warning (Cancel only)."
    printf '\nUser-observed checks: PASS=%d FAIL=%d SKIP=%d\n' "$ok" "$fail" "$skip"
else
    printf '\n[SKIP] Guided mode not requested.\n'
fi
printf 'A3 refinement log: %s\n' "$log"
(( probe_rc == 0 && fail == 0 ))
