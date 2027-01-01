#!/usr/bin/env bash
set -eu
umask 077
cd "$(dirname "$0")/.."
guided=0
only=all
while (($#)); do
 case "$1" in
 --guided) guided=1;;
 --milestone) shift; only=${1:-}; [[ $only =~ ^(C8|[D-L])$ ]] || exit 2;;
 *) exit 2;;
 esac
 shift
done
[[ $guided == 0 || -t 0 ]] || exit 2
result=0
for m in C8 D E F G H I J K L; do
 [[ $only == all || $only == "$m" ]] || continue
 dir=logs/desktop-tests/$m
 mkdir -p "$dir"
 log=$(mktemp --suffix=.txt "$dir/run-$(date +%Y%m%d-%H%M%S)-XXXXXX")
 echo "$log"
 {
 date -Is
 git rev-parse --short HEAD || true
 dpkg-query -W cutefish-filemanager cutefish-settings cutefish-compositor || echo 'WARN check packages'
 echo "Session ${XDG_SESSION_TYPE:-unknown}"
 case "$m" in
 C8) questions=('Open four nested local folders by single click. Resize columns and drag bottom scrollbar.' 'Resize Gallery vertically. Reopen Files and check ratio.' 'Hover and drag Date Modified separator. Check resize cursor and saved width.' 'Check Ctrl+Shift+N in a writable test folder, Back, Path and Status bars.');;
 D) questions=('Search Settings for graphics, tray and style. Check About hardware grouping.' 'Check Appearance, Dock, Menu Bar, narrow window and navigation.');;
 E) questions=('Search Launchpad with two words from app name and description. Check ordering and launch.');;
 F) questions=('Launch Firefox Snap. Check dock grouping and existing global menu commands.');;
 G) questions=('Check active and inactive server-decorated windows in both themes.');;
 H) questions=('Check a multiline notification and open Notification Center.');;
 I) questions=('Check text contrast and alignment across Files, Settings and shell.');;
 J) questions=('Check horizontal workspace and vertical overview swipes, including slow diagonal starts.');;
 K) questions=('Switch views repeatedly and check responsiveness.'); for i in 1 2 3; do ps -eo comm,rss,pcpu | grep -E '^cutefish' || true; sleep 1; done;;
 L) questions=('Check Wi-Fi, Bluetooth, audio, HDMI and battery.' 'After saving work, check lid sleep and resume manually if convenient.' 'Legacy HP 430 only. Skip on Modern.'); uname -rm; systemctl --user --failed --no-pager || true;;
 esac
 for q in "${questions[@]}"; do
  answer=s
  if ((guided)); then
   printf '%s [y/n/s] ' "$q"
   while read -r answer; do [[ $answer =~ ^[yns]$ ]] && break; printf 'y/n/s '; done
  fi
  case "$answer" in y) status=PASS;; n) status=FAIL; result=1;; *) status=SKIP;; esac
  echo "[$status] $q"
 done
 } > >(tee "$log") 2>&1
done
wait
exit "$result"
