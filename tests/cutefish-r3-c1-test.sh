#!/usr/bin/env bash
# C1 regression + interactive evidence. No privileged or destructive actions.
set -uo pipefail
umask 077
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
[[ -f "$repo/versions.lock" && -f "$repo/tests/cutefish-r3-test.sh" ]] || { echo "Run from the port checkout; original runner missing." >&2; exit 2; }
(( EUID != 0 )) || { echo "Run as your desktop user, not sudo." >&2; exit 2; }
[[ "${1:-}" == "" || "${1:-}" == --guided ]] || { echo "Usage: $0 [--guided]" >&2; exit 2; }
guided=0
[[ "${1:-}" == --guided ]] && guided=1
if (( guided )) && [[ ! -t 0 ]]; then echo "Guided mode requires a terminal."; exit 2; fi
mkdir -p "$repo/logs/desktop-tests/C1" || exit 2
log=$(mktemp --suffix=.txt "$repo/logs/desktop-tests/C1/refinement-$(date +%Y%m%d-%H%M%S)-XXXXXX") || exit 2
exec > >(tee "$log") 2>&1
printf 'C1 runtime evidence | %s\nSession: %s | Wayland: %s\n' "$(date -Is)" "${XDG_CURRENT_DESKTOP:-unknown}" "${WAYLAND_DISPLAY:-unset}"
git -C "$repo" log -1 --format='HEAD: %h %s'
dpkg-query -W -f='${Package} ${Version}\n' cutefish-filemanager cutefish-compositor 2>&1 || true
for app in cutefish-filemanager cutefish-compositor; do
    bin=$(command -v "$app" 2>/dev/null || true)
    [[ -n "$bin" ]] && sha256sum "$bin"
done
printf '\n=== Original C1 probes ===\n'
bash "$repo/tests/cutefish-r3-test.sh" --milestone C1 --label after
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
    fixture=$(mktemp -d "${TMPDIR:-/tmp}/cutefish-c1-XXXXXX") || exit 2
    mkdir -p -- "$fixture/status/Nested" "$fixture/shortcut" || exit 2
    printf 'test\n' > "$fixture/status/alpha.txt" || exit 2
    printf 'test\n' > "$fixture/status/beta.txt" || exit 2
    printf 'hidden\n' > "$fixture/status/.hidden" || exit 2
    printf '\n=== Guided C1 checks ===\nThe script never closes applications or changes settings. Use the temporary fixture only and restore original View preferences after testing.\nFixture: %s\n' "$fixture"
    before=$ok
    ask "New Folder shortcut" "Navigate to $fixture/shortcut (Ctrl/Cmd+Shift+G, or Ctrl+L). Click empty space in the file view. Press Ctrl/Cmd+Shift+N. Verify one folder appears and the rename editor opens; press Esc or Return to finish, without deleting the folder. Hold the shortcut briefly only if the editor is not open and verify no repeated creation."
    folder_count=$(find "$fixture/shortcut" -mindepth 1 -maxdepth 1 -type d -printf '.' | wc -c)
    printf 'Fixture folder count: %s\n' "$folder_count"
    if (( ok > before && folder_count != 1 )); then
        printf '[FAIL] Expected exactly one folder created by shortcut.\n'
        ((fail+=1))
    fi
    ask "New Folder menu" "In the same fixture folder, open File menu; confirm New Folder lists Ctrl/Cmd+Shift+N, then choose it. Finish the rename and verify a second folder appears."
    ask "Status Bar and live selection" "Go to $fixture/status. Turn hidden files off. View > Show Status Bar: expect 3 items. Select one item, then two items: expect 1 of 3 selected and 2 of 3 selected. Clear selection: 3 items. Toggle View > Hide Status Bar."
    ask "Path Bar" "In View, select Show Path Bar. Click an ancestor to navigate, then return to $fixture/status. Right-click a crumb and inspect available Open in New Tab or Window actions. Hide the Path Bar; Status Bar should be independent."
    ask "Footer layout and shortcuts" "Toggle Status Bar using Ctrl/Cmd+/ and Path Bar using Ctrl/Cmd+Alt/Option+P. Show both, switch between maximized and normal window, resize, and check file items remain visible with no footer overlap."
    ask "Tabs and live count" "Keep both bars shown. Open Nested in a new tab. Status should show 0 items; switch back to status, expect 3 items or the correct selected count. Path must follow active tab."
    ask "Search" "Search for alpha inside $fixture/status. Verify status changes to result count/selection and the existing search-result path strip remains usable. Clear search and verify the normal bottom path bar returns."
    ask "Location and new window" "Ctrl/Cmd+Shift+G opens the location editor; enter $fixture/status. Ctrl/Cmd+N opens another File Manager window. Close only the disposable window; Ctrl+L should still open the path editor."
    ask "Icon/list and open" "Ctrl/Cmd+1 shows icon view; Ctrl/Cmd+2 shows list view. Select Nested, use Ctrl/Cmd+O to open it. Go back and check existing back/forward controls."
    ask "Rename and preview" "Use the disposable alpha.txt only. In Command shortcut mode Return should enter rename; in PC shortcut mode Return still opens and F2 renames. F2 should remain available. Cancel the rename. Space should preview the file if available; close preview."
    ask "Trash and regression" "Open Trash and check New Folder is unavailable; do not delete any files or empty Trash. Return to the fixture, verify context menu, sorting, sidebar and tabs work; restore original View preferences."
    ask "Preferences survive reopen" "Enable only one of the two bars, close disposable File Manager windows and reopen. Confirm the last state persists. Restore original preferences. Do not terminate the desktop session."
    printf 'Temporary fixture retained for inspection (remove manually if no longer needed): %s\n' "$fixture"
    printf '\nUser-observed checks: PASS=%d FAIL=%d SKIP=%d\n' "$ok" "$fail" "$skip"
else
    printf '\n[SKIP] Guided mode not requested.\n'
fi
printf 'C1 refinement log: %s\n' "$log"
(( probe_rc == 0 && fail == 0 ))
