#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")/.."
guided=0
case ${1:-} in --guided) guided=1;; '') ;; *) echo 'Use --guided or no arguments';exit 2;; esac
fail=0
section(){
 mkdir -p "logs/desktop-tests/RC3/$1"
 log=$(mktemp --suffix=.txt "logs/desktop-tests/RC3/$1/run-$(date +%Y%m%d-%H%M%S)-XXXXXX")
 echo "$log"
 printf '%s %s %s\n' "$1" "$(date -Is)" "$(git rev-parse --short HEAD 2>/dev/null || echo unknown)" > "$log"
}
record(){ echo "[$1] $2"|tee -a "$log"; if [[ $1 == FAIL ]];then fail=1;fi; }
ask(){
 local result=s
 if ((guided));then
  read -r -p "$* [y=pass/n=fail/s=skip] " result || result=s
 fi
 case $result in y|Y) record PASS "$*";; n|N) record FAIL "$*";; *) record SKIP "$*";; esac
}
section runtime
for name in widgets weather compositor settings filemanager clock calendar; do
 f=/usr/bin/cutefish-$name
 if [[ -x $f ]];then sha256sum "$f" >> "$log"; record PASS "$name installed";else record FAIL "$name missing";fi
done
if [[ -n ${WAYLAND_DISPLAY:-} ]];then record PASS Wayland;else record FAIL Wayland;fi
if [[ -e /usr/bin/cutefish-search || -e /usr/bin/cutefish-hub ]];then record FAIL "Standalone RC2 remains";else record PASS "No RC2 standalone binary";fi
if command -v gdbus >/dev/null && gdbus introspect --session --dest org.cutefish.Launchpad --object-path /Launchpad | grep toggleSearch >/dev/null; then record PASS "Shell search registered";else record SKIP "Check shell method manually";fi
section E6
ask 'Search Firefox. Correct icon and name? Click another window, wallpaper, Dock, menu bar separately. Panel closes and first click works?'
ask 'Esc returns focus and Search absent from Dock and switcher?'

ask 'Super+Space opens Search and toggles closed. Open Apps remains independent.'
ask 'Keyboard Shortcuts > General > Show Cutefish Search accepts a free combination. Test and restore.'
ask 'Search 17*3, app, file, Display, weather Metro. Select and open using arrows and Enter.'
ask 'Hide Search via Menu Bar. Shortcut still works. Verify Widgets and Weather have no menu bar icons or toggles.'
ask 'Open Edit Widgets and Edit Weather. Both titles should align vertically with the window buttons.'
section W
ask "Drag Weather Medium from gallery, check clock analog, calendar, resize and monochrome."
ask 'Desktop > Edit Widgets. Add two widgets, drag, click Clock and Calendar, verify empty desktop clicks.'
ask 'Remove one from gallery, Undo. Verify positions after next login.'
section WX
ask "Choose Metro Lampung then disconnect before Save city. Reopen, reconnect and refresh. Verify favorite persists."
ask 'Set two Weather tiles to different cities. Edit one with right click. Check both separately.'
ask 'Open Weather via tile. Check dates and times. Disconnect network, search and verify saved city remains.'
section C
ask "Icons, List, Columns, Gallery: Enter and keypad Enter open file or folder. F2 renames. Enter confirms editing. Alt+Enter properties."
ask "Space previews and Ctrl/Cmd+Shift+N creates a folder. File > Rename shows F2."
ask 'List separators show resize cursor before clicking. Drag Date Modified.'
ask 'Deep Columns scrolls sideways with two fingers and Shift+wheel. Vertical scrolling still works.'
ask 'Drag Gallery height. Open a new large JPEG then Space, change rapidly, check stale frames and repeat.'
section D
ask 'Displays diagram selects correct screen. Rotate if safe. Check About and More Info.'
section A
ask 'Check native context menus and Control Center contrast on light and dark backgrounds.'
section performance
ps -u "$(id -u)" -o comm=,rss=,pcpu= | awk '$1 ~ /^cutefish/ {print $1,"RSS_KiB",$2,"CPU_pct",$3}' >> "$log"
ask "Cmd+Tab groups apps, same-app switching works, Overview and swipe still work. After resume check audio, network, display and input."
echo "Logs: $PWD/logs/desktop-tests/RC3"
exit "$fail"
