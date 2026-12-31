#!/usr/bin/env bash
# Combined C2-C7, individual logs. No sudo, system changes, deletion or forced termination.
set -uo pipefail
umask 077
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
(( EUID != 0 )) || { echo "Run as desktop user, not sudo."; exit 2; }
[[ -f "$repo/versions.lock" && -f "$repo/tests/cutefish-r3-test.sh" ]] || { echo "Run in the port checkout."; exit 2; }
guided=0
milestones=(C2 C3 C4 C5 C6 C7)
while (($#)); do
    case "$1" in
        --guided) guided=1; shift;;
        --milestone)
            [[ "${2:-}" =~ ^C[2-7]$ ]] || { echo "Expected C2, C3, C4, C5, C6 or C7"; exit 2; }
            milestones=("$2"); shift 2;;
        *) echo "Usage: $0 [--guided] [--milestone C2..C7]"; exit 2;;
    esac
done
if ((guided)) && [[ ! -t 0 ]]; then echo "Guided mode requires a terminal."; exit 2; fi
fixture=
if ((guided)); then
    fixture=$(mktemp -d "$HOME/cutefish-c27-test-XXXXXX") || exit 2
    mkdir -p "$fixture/Alpha/Nested" "$fixture/Beta" "$fixture/Gallery" "$fixture/Shortcuts" || exit 2
    printf 'disposable text file\n' > "$fixture/Alpha/sample.txt"
    printf 'second file\n' > "$fixture/Alpha/second.txt"
    printf 'hidden\n' > "$fixture/Alpha/.hidden"
    # Small self-contained synthetic PNG fixtures; shell-only at runtime.
    printf '%s' 'iVBORw0KGgoAAAANSUhEUgAAAGAAAABACAIAAABqVuVZAAAAeklEQVR4nO3QMQ0AIADAMEwgEa/IwgEPBzuaTMDSMdfWpfH9IB4gQIAAAQoHCBAgQIDCAQIECBCgcIAAAQIEKBwgQIAAAQoHCBAgQIDCAQIECBCgcIAAAQIEKBwgQIAAAQoHCBAgQIDCAQIECBCgcIAAAQIEKBwgQG8daNsxwyHfkEYAAAAASUVORK5CYII=' | base64 -d > "$fixture/Gallery/sample-blue.png" || exit 2
    printf '%s' 'iVBORw0KGgoAAAANSUhEUgAAAGAAAABACAIAAABqVuVZAAAAeklEQVR4nO3QMQ0AIADAMLygFMVYwAEPBzuaTMDSsdfUpfH9IB4gQIAAAQoHCBAgQIDCAQIECBCgcIAAAQIEKBwgQIAAAQoHCBAgQIDCAQIECBCgcIAAAQIEKBwgQIAAAQoHCBAgQIDCAQIECBCgcIAAAQIEKBwgQG8dZsTKLE9DUYUAAAAASUVORK5CYII=' | base64 -d > "$fixture/Gallery/sample-orange.png" || exit 2
    printf 'text preview\n' > "$fixture/Gallery/sample.txt"
    printf 'Temporary test directory: %s\nUse ONLY this directory for rename, folder creation, copy and other test operations. Restore settings you change.\n' "$fixture"
fi
# Existing runner recognizes C2 but not the revised C4-C7 names; run its probes once.
bash "$repo/tests/cutefish-r3-test.sh" --milestone C2 --label after-c27
probe_rc=$?
printf 'Original runner exit status: %d\n' "$probe_rc"
ask() {
    local title=$1 instructions=$2 answer
    printf '\n%s\n%s\n' "$title" "$instructions"
    while true; do
        printf 'Result [y=pass / n=fail / s=skip]: '
        if ! read -r answer; then answer=s; fi
        case "${answer,,}" in
            y|yes) printf '[PASS] %s\n' "$title"; ((ok+=1)); return;;
            n|no) printf '[FAIL] %s\n' "$title"; ((fail+=1)); return;;
            s|skip) printf '[SKIP] %s\n' "$title"; ((skip+=1)); return;;
            *) echo "Enter y, n or s.";;
        esac
    done
}
run_milestone() (
    local milestone=$1 log
    mkdir -p "$repo/logs/desktop-tests/$milestone" || exit 2
    log=$(mktemp --suffix=.txt "$repo/logs/desktop-tests/$milestone/refinement-$(date +%Y%m%d-%H%M%S)-XXXXXX") || exit 2
    exec > >(tee "$log") 2>&1
    printf '%s runtime evidence | %s\nSession: %s | Wayland: %s\n' "$milestone" "$(date -Is)" "${XDG_CURRENT_DESKTOP:-unknown}" "${WAYLAND_DISPLAY:-unset}"
    git -C "$repo" log -1 --format='HEAD: %h %s'
    dpkg-query -W -f='${Package} ${Version}\n' cutefish-filemanager cutefish-compositor 2>&1 || true
    bin=$(command -v cutefish-filemanager || true)
    [[ -z "$bin" ]] || sha256sum "$bin"
    printf 'Original C2 probe runner exit: %s (see separate after-c27 log)\n' "$probe_rc"
    ok=0; fail=0; skip=0
    if ((guided)); then
        case "$milestone" in
            C2)
                ask "Settings UI" "Open Files > Settings or Ctrl/Cmd+,; switch General, Sidebar, Advanced. Check controls and text visible and usable."
                ask "New windows and alternate open" "Set New windows to Home; Ctrl/Cmd+N should open Home. In $fixture/Alpha, enable alternate tab preference; Ctrl/Cmd double-click Nested opens a tab. Disable and retest: new window. Restore original preferences."
                ask "Sidebar visibility" "Toggle Internal Drives, external devices, Network, Trash and whole sidebar independently. Existing Favorites remain usable and are not deleted. Restore options."
                ask "Advanced options" "In $fixture/Alpha test Show hidden files, folders first, search starts in Current folder or Home. Test common extension visibility on sample.txt (actual file name must not change); restore settings."
                ask "Rename safety" "Enable warning, rename a disposable copy of sample.txt to sample.md; cancel warning and ensure original name remains. Restore preference. Do not empty Trash."
                ;;
            C3)
                ask "View Options" "Open $fixture/Alpha; Ctrl/Cmd+J opens options. Pin folder options, change to Icons and icon size 96. Close dialog and navigate to Beta; Alpha should retain its pinned view on return."
                ask "Configurable list columns" "For Alpha set List view. Hide Date or Size while leaving Kind enabled; enlarge window if needed. Verify Name stays and configured columns persist, restore options."
                ask "Sort and defaults" "Pin Alpha sorting (e.g. size descending); set Beta to name ascending. Verify settings independently, Use current options as defaults if desired, then unpin Alpha/Beta and restore original defaults."
                ;;
            C4)
                ask "Column mode" "Open $fixture/Alpha; press Ctrl/Cmd+3. A parent/sibling pane and the current folder should appear when the window is wide enough. Double-click Nested or select it and press Right; Left returns to parent."
                ask "Column navigation" "Double-click a folder in the parent pane, use Back/Forward, switch tabs and click breadcrumbs. Current folder and file list remain consistent."
                ask "Column fallback" "Resize narrow then wide, open Trash or start a search. List fallback where applicable should stay usable; Ctrl/Cmd+1/2 restore icon/list."
                ;;
            C5)
                ask "Gallery mode" "Open $fixture/Gallery, maximize window, Ctrl/Cmd+4. Select the blue and orange PNG in the lower list or use the strip and Left/Right arrows. Large preview and filenames should track selection."
                ask "Preview pane" "Use Ctrl/Cmd+2 then Ctrl/Cmd+Shift+P in a wide window; select each image and text file. Images display, unsupported formats show fallback and metadata; toggle off. Quick Look Space should still work."
                ask "Gallery lifecycle" "Switch between disposable tabs/folders rapidly, resize and switch light/dark if desired. No stale preview or crash. Restore view and preview preferences."
                ;;
            C6)
                ask "Customize Toolbar" "View > Customize Toolbar. Enable New Folder, Get Info, Open in Terminal, Preview, Connect. In a wide window buttons appear; narrow window uses action menu. In $fixture/Shortcuts invoke New Folder only; Get Info and Preview operate on disposable files. Terminal should still be native."
                ask "Persistence and reset" "Reopen File Manager, verify toolbar choices persist. Restore default toolbar from Customize Toolbar, or restore original choices. Navigation and search still work."
                ;;
            C7)
                ask "Capacity status" "Open $fixture/Alpha, enable Status Bar and Show free space in Files Settings. Wait for capacity to appear. Select items and confirm count remains correct, Path Bar still independent. Compare approximate available capacity with df -h on test directory."
                ask "C1 shortcut regression" "Open $fixture/Shortcuts; Ctrl/Cmd+Shift+N creates a new folder. Check Ctrl/Cmd+Shift+G, Cmd/Ctrl+1/2, rename and existing context menu. Do not test permanent deletion."
                ask "Layout and theme regression" "Resize/maximize, hide/show sidebar, switch tabs, check no overlap of controls and footer. Test light/dark only if desired; restore theme."
                ask "Responsiveness" "Browse a normal local folder, switch modes repeatedly and return to Icon/List. No visible freeze, crash, stuck preview or severe lag. Avoid scanning network mounts or enormous directories."
                ;;
        esac
    else
        printf '[SKIP] Guided UI checks not requested.\n'
    fi
    printf '\nFile Manager process snapshot (RSS KiB, lifetime CPU%%):\n'
    ps -C cutefish-filemanager -o pid=,rss=,pcpu= 2>/dev/null || true
    printf '\nUser-observed: PASS=%d FAIL=%d SKIP=%d\nLog: %s\n' "$ok" "$fail" "$skip" "$log"
    (( fail == 0 ))
)
result=0
((probe_rc==0)) || result=1
for milestone in "${milestones[@]}"; do
    run_milestone "$milestone" || result=1
done
if [[ -n "$fixture" ]]; then
    printf '\nFixture retained (remove manually only after review): %s\n' "$fixture"
fi
printf '\nUpload TXT logs for C2-C7 in logs/desktop-tests/.\n'
exit "$result"
