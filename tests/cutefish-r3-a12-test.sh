#!/usr/bin/env bash
# A1.2 runtime evidence; does not automatically launch or kill anything.
set -uo pipefail
umask 077
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
[[ -f "$repo/versions.lock" ]] || { echo "Run this from the port checkout's tests directory." >&2; exit 2; }
(( EUID != 0 )) || { echo "Run as your desktop user, not sudo." >&2; exit 2; }
[[ "${1:-}" == "" || "${1:-}" == "--guided" ]] || { echo "Usage: $0 [--guided]" >&2; exit 2; }
guided=0
[[ "${1:-}" == --guided ]] && guided=1
if (( guided )) && [[ ! -t 0 ]]; then
    echo "Guided testing requires an interactive terminal." >&2
    exit 2
fi
mkdir -p "$repo/logs/desktop-tests/A1.2" || exit 2
log=$(mktemp --suffix=.txt "$repo/logs/desktop-tests/A1.2/run-$(date +%Y%m%d-%H%M%S)-XXXXXX") || exit 2
exec > >(tee "$log") 2>&1
printf 'A1.2 runtime evidence | %s\nSession: %s | Wayland: %s\n' "$(date -Is)" "${XDG_CURRENT_DESKTOP:-unknown}" "${WAYLAND_DISPLAY:-unset}"
git -C "$repo" log -1 --format='HEAD: %h %s'
printf '\n=== Installed packages ===\n'
dpkg-query -W -f='${Package} ${Version}\n' cutefish-compositor cutefish-settings 2>&1 || true
for app in cutefish-compositor cutefish-settings; do
    bin=$(command -v "$app" 2>/dev/null || true)
    [[ -n "$bin" ]] && sha256sum "$bin"
done
printf '\n=== Graphics device(s) ===\n'
if command -v lspci >/dev/null; then
    lspci -nnk | awk '/VGA compatible controller|3D controller|Display controller/ {p=1; print; next} p && /^[[:space:]]/ {if (/Kernel driver in use:|Kernel modules:/) print; next} {p=0}'
else
    echo "[SKIP] lspci unavailable."
fi
for card in /sys/class/drm/card[0-9]*; do
    [[ ${card##*/} =~ ^card[0-9]+$ ]] || continue
    printf '%s: ' "${card##*/}"
    for key in vendor device; do
        [[ -r "$card/device/$key" ]] && printf '%s=%s ' "$key" "$(cat "$card/device/$key")"
    done
    if [[ -L "$card/device/driver" ]]; then
        printf 'driver=%s' "$(basename "$(readlink "$card/device/driver")")"
    fi
    printf '\n'
done
printf '\n=== Failed user units ===\n'
systemctl --user --failed --no-pager 2>&1 || true
ok=0
fail=0
skip=0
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
    printf '\n=== Guided UI checks ===\nSave work first. The script never terminates any process.\n'
    ask "GPU summary" "Open About Computer. Graphics should match the displayed PCI model, not i915/amdgpu/nvidia alone."
    ask "GPU details" "Click System Details. Graphics and Graphics driver should appear on separate rows."
    ask "System menu glass" "Open the system menu against light and dark backgrounds. Check corners, contrast, separators and submenu positioning."
    ask "Recent apps" "Focus two different apps (e.g. Calculator and Settings). Recent Items should list both in most-recent order, without duplicates."
    ask "Recent activate" "Click a recent app and verify its existing window is brought forward; close a disposable app and reopen it through Recent Items."
    ask "Clear recents" "Use Clear Recent Applications, reopen the submenu and verify it is empty before focusing another application."
    ask "Force Quit selection" "Open one disposable native Wayland app such as Calculator. Force Quit should list it, but not desktop/compositor or protected File Manager."
    ask "Force Quit cancel" "Select only the disposable app in Force Quit. Cancel the warning; it must remain running."
    ask "Force Quit confirm" "Save everything. Only if safe, select the same disposable app and confirm. It should close while desktop/other applications remain functional. Skip if unsuitable."
    ask "A1 regression" "Check System Details, Software Update and System Monitor still open; no crash or session restart."
    printf '\nUser-observed checks: PASS=%d FAIL=%d SKIP=%d\n' "$ok" "$fail" "$skip"
else
    printf '\n[SKIP] Guided UI checks not requested. Use --guided to record them.\n'
fi
printf 'Log: %s\n' "$log"
(( fail == 0 ))
