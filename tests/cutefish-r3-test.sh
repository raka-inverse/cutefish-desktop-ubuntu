#!/usr/bin/env bash
# Cutefish Ubuntu R3/refinement diagnostic and guided regression test.
# Usage: bash tests/cutefish-r3-test.sh [--milestone A1] [--guided] [--label before]
# No sudo, installs, updates, restarts, profile edits, or network requests.
# Guided mode creates a small synthetic file-manager test folder in HOME.
set -u
set -o pipefail
export LC_ALL=C
umask 077

VERSION=2.0
BASE_COMMIT=f8fbab4eba018d052c6df214b97caeaf0871bef9
guided=0
repo=""
milestone=baseline
milestone_explicit=0
label=run
outdir=""
scriptdir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P) || exit 2

list_stages() {
  cat <<'STAGES'
baseline  Baseline R3 (all common probes / core UI)
A1        System Menu / About Computer
A2        Global Menu / active app / status icons / Control Center
A3        Menu Bar customization / overflow / fullscreen / multiple displays
A4        Firefox Wayland / Snap / Global Menu / portals
B         Universal Search MVP
C1        File Manager - View menu / Status Bar / Path Bar
C2        File Manager - Column / Gallery / Preview Panel
C3        File Manager - organization / search / customization
D         Quick Look / Preview
E         System Settings / preferences / deep links
F         Shell polish / grouping / gestures / performance
G         Release regression across milestones
STAGES
}
usage() {
  cat <<'HELP'
Cutefish R3 / refinement test runner v2
  bash tests/cutefish-r3-test.sh
  bash tests/cutefish-r3-test.sh --milestone A1 --guided --label before
  bash tests/cutefish-r3-test.sh --milestone A1 --guided --label after
  bash tests/cutefish-r3-test.sh --list
Options:
  --milestone ID    baseline, A1, A2, A3, A4, B, C1, C2, C3, D, E, F, G
  --guided          Relevant interactive UI questions and synthetic fixtures
  --auto            Automated read-only collection only (default)
  --repo PATH       Local port repository (no fetch/build/write to sources)
  --label LABEL     Run tag, e.g. before, after, retest01 (default: run)
  --output-dir DIR  Log ROOT, created if missing; milestone subfolder added
                    Default: <repo>/logs/desktop-tests (or script dir/logs/desktop-tests)
  --list            List milestones
  --help            Show help
Run as your normal user INSIDE the Cutefish desktop session, not over SSH.
No sudo, no changes to system settings, no automatic install or restart.
HELP
}
die() { printf 'ERROR: %s\n' "$*" >&2; exit 2; }
valid_stage() {
  case "$1" in baseline|A1|A2|A3|A4|B|C1|C2|C3|D|E|F|G) return 0;; *) return 1;; esac
}
normalize_stage() {
  if [[ "${1,,}" == baseline ]]; then printf baseline; else printf '%s' "${1^^}"; fi
}
while (($#)); do
  case "$1" in
    --guided) guided=1; shift ;;
    --auto) guided=0; shift ;;
    --list) list_stages; exit 0 ;;
    --repo|--milestone|--label|--output-dir)
      (($# >= 2)) || die "Missing argument for $1"
      case "$1" in
        --repo) repo=$2 ;;
        --milestone) milestone=$(normalize_stage "$2"); milestone_explicit=1 ;;
        --label) label=$2 ;;
        --output-dir) outdir=$2 ;;
      esac
      shift 2 ;;
    --help|-h) usage; exit 0 ;;
    *) die "Unknown option: $1 (use --list or --help)" ;;
  esac
done
# Backward compatibility: v1 examples used --label A1 as the stage selector.
if (( ! milestone_explicit )) && valid_stage "$(normalize_stage "$label")"; then
  milestone=$(normalize_stage "$label"); label=run
fi
valid_stage "$milestone" || die "Unknown milestone '$milestone'; use --list."
[[ "$label" =~ ^[A-Za-z0-9_-]{1,40}$ ]] || die "Invalid label (letters, digits, _ or - only)."
(( EUID != 0 )) || die "Do not use sudo or root; run as your desktop user."
command -v timeout >/dev/null || die "GNU timeout is required (normally installed with Ubuntu coreutils)."
if ((guided)) && [[ ! -t 0 ]]; then die "--guided requires an interactive terminal."; fi
if [[ -n "$repo" ]]; then
  [[ -d "$repo" ]] || die "Repository directory does not exist."
else
  for candidate in "$scriptdir/.." "$scriptdir" "$PWD" "$HOME/Documents/cutefish-desktop-ubuntu" "$HOME/cutefish-desktop-ubuntu"; do
    if [[ -f "$candidate/versions.lock" && -d "$candidate/patches" ]]; then repo=$candidate; break; fi
  done
fi
if [[ -n "$repo" ]]; then repo=$(cd -- "$repo" && pwd -P) || die "Cannot resolve repository"; fi
[[ -n "$outdir" ]] || outdir="${repo:-$scriptdir}/logs/desktop-tests"
logdir="$outdir/$milestone"
mkdir -p -- "$logdir" || die "Cannot create milestone log directory."
logdir=$(cd -- "$logdir" && pwd -P) || die "Cannot resolve milestone log directory."
stamp=$(date +%Y%m%d-%H%M%S)
logfile=$(mktemp --suffix=.txt "$logdir/cutefish-r3-${milestone}-${label}-${stamp}-XXXXXX") || die "Cannot create log."
exec 3>>"$logfile" || die "Cannot open log."
finished=0
ok=0; warn=0; fail=0; skip=0
p_count=0; f_count=0; n_count=0; s_count=0
log() { printf '%s\n' "$*" >&3; }
section() { printf '[%s] %s\n' "$(date +%H:%M:%S)" "$*" >&2; log ""; log "=== $* ==="; }
report() {
  case "$1" in
    OK) ((ok+=1)) ;;
    WARN) ((warn+=1)) ;;
    FAIL) ((fail+=1)) ;;
    SKIP) ((skip+=1)) ;;
  esac
  log "[$1] $2"
}
has() { command -v "$1" >/dev/null 2>&1; }
# Every external service probe is time bounded. Do not record raw stderr,
# which can include user paths, device names or URLs.
limited() { timeout -k 2s 8s "$@" 2>/dev/null; }
grab() {
  local title=$1 result rc; shift
  if ! has "$1"; then report SKIP "$title: command unavailable ($1)"; return; fi
  result=$(limited "$@"); rc=$?
  if ((rc == 0)); then
    log "$title:"; log "${result:-<empty>}"
  else report SKIP "$title: exit=$rc (unavailable, denied, or timed out)"; fi
}
finish() {
  local rc=$?
  if (( ! finished )); then
    log ""; log "INCOMPLETE: script interrupted or exited early (exit=$rc)."
    printf '\nPartial log: %s\n' "$logfile" >&2
  fi
}
trap finish EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
log "Cutefish diagnostic v$VERSION | milestone=$milestone | run=$label"
log "Milestone scope: $(list_stages | awk -v m="$milestone" '$1==m{$1="";sub(/^ +/,"");print}')"
log "Mode: $([[ $guided == 1 ]] && printf guided || printf auto-only)"
printf 'Milestone %s (%s) | Log: %s\n' "$milestone" "$label" "$logfile" >&2
# A stage-independent snapshot is retained in every log for comparisons.
# G includes all targeted regression tests; baseline has its own broad core cases.
stage_has() { [[ " $* " == *" $milestone "* || "$milestone" == G ]]; }
log "Local time: $(date -Is)"
log "Reference R3 commit: $BASE_COMMIT"
log "Diagnostics only; WARN/SKIP may reflect missing optional features or session context."
log "Privacy: no full env/command-line dump, browser history/bookmarks, SSIDs, IPs, hardware serials, or raw journal messages intentionally collected. Review before sharing, especially manual notes."

section "OS / hardware / session"
if [[ -r /etc/os-release ]]; then
  awk -F= '$1=="ID" || $1=="VERSION_ID" || $1=="PRETTY_NAME" {print}' /etc/os-release >&3
fi
grab "Kernel / architecture" uname -srmo
awk -F: '/^model name[[:space:]]*:/{sub(/^[[:space:]]+/,"",$2);print "CPU: "$2;exit}' /proc/cpuinfo >&3
log "Logical CPUs: $(getconf _NPROCESSORS_ONLN 2>/dev/null || printf unknown)"
for f in sys_vendor product_name; do
  [[ ! -r /sys/class/dmi/id/$f ]] || log "DMI $f: $(head -c 160 "/sys/class/dmi/id/$f")"
done
if has lspci; then
  gpu=$(limited lspci -nnk | awk '/VGA compatible controller|3D controller|Display controller/{print;show=1;next} /^[^[:space:]]/{show=0} show && /Kernel driver in use|Kernel modules/{print}')
  log "GPU: ${gpu:-not detected}"
else report SKIP "GPU PCI probe: lspci unavailable"; fi
# No DISPLAY or bus address dumps. Accept only expected simple values.
for key in XDG_CURRENT_DESKTOP XDG_SESSION_DESKTOP XDG_SESSION_TYPE WAYLAND_DISPLAY; do
  val=${!key-}
  if [[ "$val" =~ ^[a-zA-Z0-9_.:-]{1,100}$ ]]; then log "$key=$val"
  else log "$key=<unset or nonstandard value>"; fi
done
if [[ ${XDG_CURRENT_DESKTOP:-} == *Cutefish* || ${XDG_CURRENT_DESKTOP:-} == *cutefish* ]]; then
  report OK "Cutefish desktop session"
else report WARN "Not identified as Cutefish; run from its own terminal for reliable results"; fi
if [[ ${XDG_SESSION_TYPE:-} == wayland ]]; then report OK "Wayland session"
else report WARN "Session not reported as Wayland"; fi
if [[ ${WAYLAND_DISPLAY:-} == wayland-0 && -n ${XDG_RUNTIME_DIR:-} && -S "${XDG_RUNTIME_DIR}/wayland-0" ]]; then
  report OK "R3 standard wayland-0 socket exists"
elif [[ -n ${WAYLAND_DISPLAY:-} && -n ${XDG_RUNTIME_DIR:-} && -S "${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}" ]]; then
  report WARN "Wayland socket exists but is not the standard wayland-0; check Snap compatibility"
else report WARN "No Wayland socket confirmed"; fi
if [[ -r /usr/bin/cutefish-wayland-session ]]; then
  if grep -Eq '^[[:space:]]*(export[[:space:]]+)?WAYLAND_DISPLAY=["'\'' ]*wayland-0(["'\''[:space:]]|$)' /usr/bin/cutefish-wayland-session; then
    report OK "R3 standard socket setting in session launcher"
  else report WARN "Session launcher: literal wayland-0 assignment not found (may use a different mechanism)"; fi
else report SKIP "Session launcher unavailable"; fi
if has wayland-info && [[ -n ${WAYLAND_DISPLAY:-} ]]; then
  wi=$(limited wayland-info); rc=$?
  if ((rc == 0)); then
    log "Wayland advertised interfaces (names/versions only):"
    printf '%s\n' "$wi" | awk '/^interface: /{gsub(/, name: .*/,"");print}' >&3
    log "Output modes (no monitor names/serials):"
    printf '%s\n' "$wi" | awk '/^[[:space:]]+(width:|height:|refresh:|scale:)/{print}' | head -n 40 >&3
  else report SKIP "wayland-info failed: exit=$rc"; fi
else report SKIP "wayland-info unavailable or no Wayland session"; fi

section "Installed R3 packages / local repository"
required=(cutefish-desktop-ubuntu cutefish-toolkit cutefish-framework cutefish-core cutefish-compositor cutefish-dm cutefish-plymouth-theme cutefish-icon-theme cutefish-wallpapers cutefish-filemanager cutefish-settings cutefish-terminal cutefish-qt-plugins cutefish-calculator cutefish-calendar cutefish-clock cutefish-disk-utility cutefish-preview cutefish-system-monitor cutefish-text-editor cutefish-video-player xdg-desktop-portal-cutefish)
if has dpkg-query; then
  for pkg in "${required[@]}"; do
    row=$(dpkg-query -W -f='${db:Status-Abbrev}\t${Version}\t${Architecture}' "$pkg" 2>/dev/null)
    if [[ "$row" == ii* ]]; then report OK "$pkg $row"
    else report WARN "$pkg: not fully installed (${row:-missing})"; fi
  done
  for pkg in xdg-desktop-portal xdg-desktop-portal-gtk pipewire pipewire-pulse wireplumber network-manager bluez upower snapd firefox; do
    row=$(dpkg-query -W -f='${db:Status-Abbrev}\t${Version}\t${Architecture}' "$pkg" 2>/dev/null)
    log "Dependency/optional $pkg: ${row:-not installed}"
  done
else report SKIP "dpkg-query missing"; fi
if [[ -n "$repo" && -d "$repo" ]] && has git; then
  gitro() { GIT_OPTIONAL_LOCKS=0 limited git -C "$repo" -c core.fsmonitor=false -c core.untrackedCache=false "$@"; }
  commit=$(gitro rev-parse HEAD); rc=$?
  if ((rc == 0)); then
    log "Local Git commit: $commit"
    branch=$(gitro symbolic-ref --short -q HEAD) || branch="detached"
    log "Local Git branch: $branch"
    if [[ "$commit" == "$BASE_COMMIT" ]]; then report OK "Repository matches audited R3 commit"
    else log "Repository differs from R3 baseline (expected for newer stages)"; fi
    changes=$(gitro status --porcelain=v1 --untracked-files=normal); rc=$?
    if ((rc == 0)); then
      log "Working tree change records: $(printf '%s' "$changes" | awk 'NF{n++} END{print n+0}') (paths omitted)"
    else report SKIP "Git working tree status unavailable"; fi
    if [[ -f "$repo/versions.lock" ]]; then
      log "versions.lock SHA256: $(sha256sum < "$repo/versions.lock" | awk '{print $1}')"
    fi
  else report SKIP "Local repo is not a readable Git checkout"; fi
else report SKIP "No local Git repository found (use --repo PATH if needed)"; fi

section "Idle resource baseline (5-second sample)"
# RSS includes shared pages; process CPU is lifetime average, not interval.
awk '/^(MemTotal|MemAvailable|SwapTotal|SwapFree):/{print}' /proc/meminfo >&3
grab "Root disk capacity (no device name)" df -h --output=size,used,avail,pcent /
cpu_ticks() { awk '/^cpu /{total=0;for(i=2;i<=9;i++)total+=$i;print total,$5+$6;exit}' /proc/stat; }
read -r t0 i0 < <(cpu_ticks)
sleep 5
read -r t1 i1 < <(cpu_ticks)
if [[ $t0 =~ ^[0-9]+$ && $t1 =~ ^[0-9]+$ && $i0 =~ ^[0-9]+$ && $i1 =~ ^[0-9]+$ ]] && ((t1>t0)); then
  awk -v t0="$t0" -v t1="$t1" -v i0="$i0" -v i1="$i1" 'BEGIN{printf "System CPU busy over 5s: %.1f%%\n",100*(1-(i1-i0)/(t1-t0))}' >&3
else report SKIP "CPU interval sample unavailable"; fi
process_snapshot() {
  log "App process snapshot: count | RSS sum MiB (shared memory double counted) | sum lifetime CPU %"
  # comm is limited to 15 bytes on Linux; only allowlisted prefixes are retained.
  ps -u "$UID" -o comm=,rss=,pcpu= 2>/dev/null | awk '
    {name=$0;sub(/[[:space:]]+[0-9]+[[:space:]]+[0-9.]+[[:space:]]*$/,"",name);sub(/^[[:space:]]+/,"",name);g=""}
    name ~ /^cutefish-[a-zA-Z0-9_-]+$/ {g=name}
    name ~ /^(firefox|Web Content|Isolated Web Co|RDD Process|Socket Process|Utility Process|Privileged Cont)/ {g="firefox-related"}
    name ~ /^xdg-desktop-por/ {g="xdg-desktop-portal*"}
    name ~ /^(pipewire|pipewire-pulse|wireplumber|Xwayland)$/ {g=name}
    g!=""{n[g]++;r[g]+=$(NF-1);c[g]+=$NF}
    END{for(g in n) printf "%-24s %4d %9.1f %8.1f\n",g,n[g],r[g]/1024,c[g]}' | sort >&3
}
process_snapshot
if has systemd-analyze; then grab "Boot timing" systemd-analyze time; fi
if [[ -r /sys/power/mem_sleep ]]; then log "Suspend modes: $(cat /sys/power/mem_sleep)"; fi

section "Display manager / session services / hardware backends"
unit_state() {
  local scope=$1 unit=$2 value rc
  local opts=()
  [[ "$scope" != user ]] || opts+=(--user)
  value=$(limited systemctl "${opts[@]}" show "$unit" --property=LoadState,ActiveState,SubState,UnitFileState); rc=$?
  if ((rc == 0)); then log "$scope $unit: $(printf '%s' "$value" | tr '\n' ' ')"
  else report SKIP "$scope $unit: unavailable"; fi
}
if has systemctl; then
  dm=$(limited systemctl show display-manager.service -p Id --value)
  log "Display manager unit: ${dm:-unknown}"
  if [[ "$dm" == cutefish-dm.service ]]; then report OK "Cutefish DM selected"
  else report WARN "Display manager not confirmed as Cutefish DM"; fi
  for unit in cutefish-dm.service NetworkManager.service bluetooth.service upower.service systemd-logind.service; do unit_state system "$unit"; done
  for unit in xdg-desktop-portal.service xdg-desktop-portal-cutefish.service xdg-desktop-portal-gtk.service pipewire.service pipewire-pulse.service wireplumber.service; do unit_state user "$unit"; done
  for scope in system user; do
    opts=()
    [[ "$scope" != user ]] || opts+=(--user)
    failed_units=$(limited systemctl "${opts[@]}" --failed --plain --no-legend --no-pager); rc=$?
    if ((rc==0)); then
      log "$scope failed unit count: $(printf '%s' "$failed_units" | awk 'NF{n++} END{print n+0}')"
      printf '%s\n' "$failed_units" | awk '$1~/^(cutefish-|xdg-desktop-portal|pipewire|wireplumber|NetworkManager|bluetooth|upower)/{print "Relevant failed unit: "$1}' >&3
    else report SKIP "$scope failed-unit query unavailable"; fi
  done
else report SKIP "systemctl missing"; fi
if has nmcli; then
  grab "NetworkManager general state" nmcli -t -f STATE,CONNECTIVITY general
  grab "Wi-Fi radio state" nmcli radio wifi
else report SKIP "nmcli missing"; fi
if has rfkill; then grab "Radio block state (no device names)" rfkill --noheadings --output TYPE,SOFT,HARD; fi
if has wpctl; then
  grab "Default sink volume/mute" wpctl get-volume @DEFAULT_AUDIO_SINK@
  grab "Default source volume/mute" wpctl get-volume @DEFAULT_AUDIO_SOURCE@
else report SKIP "wpctl missing"; fi
for battery in /sys/class/power_supply/BAT*; do
  [[ -d "$battery" ]] || continue
  for field in status capacity; do
    [[ ! -r "$battery/$field" ]] || log "Battery $field: $(cat "$battery/$field")"
  done
done

section "Global Menu, shell and portal D-Bus ownership"
# list --acquired does not activate apps; no methods that alter state are called.
bus_names=""
bus_ok=0
if has busctl; then
  bus_names=$(limited busctl --user --no-pager --no-legend --acquired list | awk '{print $1}'); rc=$?
  if ((rc == 0)); then bus_ok=1; report OK "Session D-Bus reachable"
  else report WARN "Session bus unreachable (exit=$rc)"; fi
else report SKIP "busctl missing"; fi
owned() { grep -Fxq "$1" <<<"$bus_names"; }
if ((bus_ok)); then
  log "D-Bus ownership is a snapshot, not evidence that menu actions or shortcuts work."
  for name in org.cutefish.MenuBar com.canonical.AppMenu.Registrar org.cutefish.Dock org.cutefish.Launchpad org.cutefish.DisplayConfig org.cutefish.Shortcuts1 org.cutefish.AppRuntime org.cutefish.Services org.cutefish.FileManager org.cutefish.FilePreview org.cutefish.SettingsUI org.freedesktop.portal.Desktop org.freedesktop.impl.portal.desktop.cutefish org.freedesktop.impl.portal.desktop.gtk org.kde.StatusNotifierWatcher; do
    if owned "$name"; then log "OWNED      $name"
    else log "NOT OWNED  $name (may be lazy/on demand)"; fi
  done
  for name in org.cutefish.MenuBar com.canonical.AppMenu.Registrar; do
    if owned "$name"; then report OK "$name registered"
    else report WARN "$name not registered"; fi
  done
  if owned org.freedesktop.portal.Desktop; then
    for iface in FileChooser AppChooser Settings GlobalShortcuts ScreenCast Inhibit; do
      ver=$(limited busctl --user --auto-start=no get-property org.freedesktop.portal.Desktop /org/freedesktop/portal/desktop "org.freedesktop.portal.$iface" version)
      log "Public portal $iface version: ${ver:-not exposed or unavailable}"
    done
  else report WARN "Public XDG portal not active (may be started on demand)"; fi
fi

section "Allowlisted configuration / native terminal"
cfgdir="${XDG_CONFIG_HOME:-$HOME/.config}"
# Never dump whole config files. Only known keys and booleans/numeric values.
read_config() {
  local name=$1 path=$2 keys=$3
  if [[ -r "$path" ]]; then
    log "$name (allowlisted keys only):"
    awk -F= -v keys="$keys" '
      /^[[:space:]]*\[/ {grp=$0;gsub(/[][[:space:]]/,"",grp);next}
      NF>1 {k=$1;v=$2;gsub(/^[[:space:]]+|[[:space:]]+$/,"",k);gsub(/^[[:space:]]+|[[:space:]]+$/,"",v);
      if(k~keys && v~/^(true|false|[0-9]+([.][0-9]+)?)$/) print (grp=="MenuBar"?"MenuBar/":"")k"="v
      }' "$path" >&3
  else report SKIP "$name not present/readable (defaults may apply)"; fi
}
read_config "Shell config" "$cfgdir/cutefish/shell.conf" '^(ShowWiFi|ShowBattery|ShowSound|ShowBluetooth|ShowBackground|ShowSearch|AutoHide|StatusBar|PathBar)$'
read_config "File manager config" "$cfgdir/cutefish/filemanager.conf" '^(viewMethod|sortMode|sortDesc|showHiddenFiles|gridIconSize|sidebarWidth|showStatusBar|showPathBar|showPreviewPanel)$'
for path in "$cfgdir/xdg-desktop-portal/cutefish-portals.conf" "$cfgdir/xdg-desktop-portal/portals.conf" /etc/xdg/xdg-desktop-portal/cutefish-portals.conf /usr/share/xdg-desktop-portal/cutefish-portals.conf; do
  [[ -r "$path" ]] || continue
  case "$path" in "$cfgdir"/*) src="user/${path##*/}";; *) src="$path";; esac
  log "Portal config $src (not proof of active selection):"
  awk -F= '$1~/^(default|org\.freedesktop\.impl\.portal\.(Settings|FileChooser|AppChooser|Inhibit|ScreenCast|GlobalShortcuts))$/ && $2~/^[a-zA-Z0-9_;.*-]+$/{print}' "$path" >&3
done
for cmd in cutefish-terminal cutefish-filemanager cutefish-settings cutefish-preview; do
  if has "$cmd"; then report OK "$cmd executable found"
  else report WARN "$cmd executable not found"; fi
done
if has update-alternatives; then
  alt=$(limited update-alternatives --query x-terminal-emulator | awk -F': ' '$1=="Value"{n=split($2,a,"/");print a[n]}')
  log "System x-terminal-emulator alternative: ${alt:-not configured} (File Manager may use another launcher)"
fi
if has xdg-mime; then
  for mime in inode/directory x-scheme-handler/http x-scheme-handler/https; do
    app=$(limited xdg-mime query default "$mime")
    if [[ "$app" =~ ^[a-zA-Z0-9_.-]+\.desktop$ ]]; then log "Default $mime: $app"; else log "Default $mime: unknown"; fi
  done
fi

section "Firefox / Snap integration"
if has snap; then
  snapinfo=$(limited snap list firefox); rc=$?
  if ((rc == 0)); then
    printf '%s\n' "$snapinfo" | awk 'NR==1{print "Snap fields: name version revision tracking";next}$1=="firefox"{print $1,$2,$3,$4}' >&3
    connections=$(limited snap connections firefox); rc=$?
    if ((rc == 0)); then
      printf '%s\n' "$connections" | awk 'NR>1 && $1~/^(wayland|x11|desktop|desktop-legacy|opengl|audio-playback|audio-record|network|browser-support|home)$/ {print $1,($3=="-"?"DISCONNECTED":"CONNECTED")}' >&3
      if printf '%s\n' "$connections" | awk '$1=="wayland" && $3!="-" {ok=1} END{exit !ok}'; then
        report OK "Firefox Snap Wayland plug connected"
      else report WARN "Firefox Snap Wayland connection not confirmed"; fi
    else report SKIP "Firefox Snap connections unavailable"; fi
  else report SKIP "Firefox Snap not confirmed (absent, snapd unavailable, or timeout)"; fi
else report SKIP "snap command missing"; fi
if has flatpak; then
  v=$(limited flatpak info --show-version org.mozilla.firefox)
  if [[ "$v" =~ ^[a-zA-Z0-9._+-]+$ ]]; then log "Firefox Flatpak version: $v"; fi
fi
# No browser execution or reading entire profile content into the log.
# Only count explicit boolean entries for the two R3 documented preferences.
# An absent persisted value is NOT proof that the compiled pref is missing.
for root in "$HOME/snap/firefox/common/.mozilla/firefox" "$HOME/.mozilla/firefox" "$HOME/.var/app/org.mozilla.firefox/.mozilla/firefox"; do
  [[ -d "$root" ]] || continue
  case "$root" in */snap/firefox/*) kind=Snap;; */.var/app/*) kind=Flatpak;; *) kind=Native;; esac
  n=0
  for profile in "$root"/*; do
    [[ -d "$profile" && ! -L "$profile" && -r "$profile/prefs.js" && ! -L "$profile/prefs.js" ]] || continue
    ((n+=1))
    log "$kind profile #$n (anonymous; persisted state only):"
    for pref_file in prefs.js user.js; do
      [[ -r "$profile/$pref_file" && ! -L "$profile/$pref_file" ]] || continue
      awk '
        /^[[:space:]]*user_pref\("widget\.gtk\.global-menu\.(enabled|wayland\.enabled)",[[:space:]]*(true|false)\);[[:space:]]*$/{
          split($0,a,"\"");v=($0~/,[[:space:]]*true\)/?"true":"false");seen[a[2]]=v
        }
        END{for(k in seen)print k"="seen[k];if(!length(seen))print "<no explicit values>"}' "$profile/$pref_file" | sort | sed "s/^/$pref_file: /" >&3
    done
  done
  log "$kind readable local profiles: $n (custom profile locations may not be covered)"
done
log "Verify actual pref availability and Window Protocol in Firefox about:config/about:support; no prefs modified."

section "Milestone-specific automatic checks: $milestone"
# Fingerprints detect when installed binaries differ between test builds even
# if package versions are unchanged. Only known executable names are checked.
fingerprint() {
  local app=$1 bin digest
  bin=$(command -v "$app" 2>/dev/null) || { report SKIP "$app fingerprint: unavailable"; return; }
  [[ -f "$bin" && -r "$bin" ]] || { report SKIP "$app fingerprint: not a readable executable"; return; }
  digest=$(limited sha256sum "$bin" | awk '{print $1}')
  if [[ "$digest" =~ ^[0-9a-f]{64}$ ]]; then log "$app sha256=$digest"
  else report SKIP "$app fingerprint: failed or timed out"; fi
}
inspect_iface() {
  local name=$1 path=$2 iface=$3 result rc
  if (( ! bus_ok )) || ! owned "$name"; then
    report SKIP "$iface introspection: not currently owned (may be lazy)"
    return
  fi
  # Introspection is read-only and activation is disabled. Only names of
  # methods/signals are retained, never D-Bus property values or arguments.
  result=$(limited busctl --user --auto-start=no --no-pager introspect "$name" "$path" "$iface" | awk '$2=="method" || $2=="signal"{print $1,$2}'); rc=$?
  if ((rc==0)) && [[ -n "$result" ]]; then
    report OK "$iface introspection"
    log "$result"
  else report SKIP "$iface introspection: unavailable"; fi
}
if stage_has baseline A1 A2 A3 A4 F; then
  fingerprint cutefish-compositor
  inspect_iface org.cutefish.MenuBar /MenuBar org.cutefish.MenuBar
  inspect_iface com.canonical.AppMenu.Registrar /com/canonical/AppMenu/Registrar com.canonical.AppMenu.Registrar
fi
if stage_has baseline B; then
  inspect_iface org.cutefish.Launchpad /Launchpad org.cutefish.Launchpad
  log "Search-like names currently owned (discovery only, no fixed implementation assumed):"
  printf '%s\n' "$bus_names" | awk '$0~/^org\.cutefish\.[A-Za-z0-9_.]*[Ss]earch[A-Za-z0-9_.]*$/ {print;found=1} END{if(!found)print "<none observed>"}' >&3
fi
if stage_has baseline C1 C2 C3 D; then
  fingerprint cutefish-filemanager
  inspect_iface org.cutefish.FileManager /FileManager org.cutefish.FileManager
  inspect_iface org.cutefish.FilePreview /org/cutefish/FilePreview org.cutefish.FilePreview
fi
if stage_has baseline D; then fingerprint cutefish-preview; fi
if stage_has baseline A1 A2 A3 E; then
  fingerprint cutefish-settings
  inspect_iface org.cutefish.SettingsUI /SettingsUI org.cutefish.SettingsUI
fi
if stage_has baseline C1 F; then fingerprint cutefish-terminal; fi
if [[ "$milestone" == G ]]; then
  log "Release build/VM/upgrade/rollback evidence must be collected separately; this runner does not install or validate DEB artifacts."
  if [[ -n "$repo" && -d "$repo/packages" ]]; then
    shopt -s nullglob
    debs=("$repo/packages/"*.deb)
    log "Local package artifact count: ${#debs[@]}"
    shopt -u nullglob
  fi
fi

section "Recent diagnostic journal signatures (counts only)"
# Look at bounded recent warning/error messages; do not include raw text.
journal_counts() {
  local title=$1 raw rc; shift
  raw=$(timeout -k 2s 10s journalctl "$@" -b --since=-30min -n 600 --no-pager --quiet -o cat 2>/dev/null); rc=$?
  if ((rc != 0)); then report SKIP "$title: journal unavailable (exit=$rc)"; return; fi
  log "$title (last 30 min, at most 600 matching records; line count):"
  printf '%s\n' "$raw" | awk '
    NF{n++;s=tolower($0);if(s~/segfault|segmentation fault|core dumped|assertion failed/)cr++;
      if(s~/apparmor.*denied|permission denied|access denied|not authorized/)den++;
      if(s~/wayland|xwayland|wl_display/)way++;
      if(s~/global.?menu|appmenu|dbus.?menu|menu.?registrar/)menu++;
      if(s~/portal|filechooser|globalshortcuts|screencast/)portal++;
      if(s~/egl|opengl|drm|gpu|render|vulkan/)gpu++;
      if(s~/pipewire|wireplumber|audio|alsa/)audio++;
      if(s~/timeout|timed out|not responding|hang/)lag++}
    END{printf "lines=%d crash/assertion=%d permission=%d wayland=%d global-menu=%d portal=%d gpu/render=%d audio=%d timeout/hang=%d\n",n,cr,den,way,menu,portal,gpu,audio,lag}' >&3
}
if has journalctl; then
  journal_counts "User warnings" --user -p warning
  journal_counts "System kernel targeted warnings" -k -p warning --grep='[Aa]pp[Aa]rmor|[Dd][Rr][Mm]|[Ii]915|[Aa][Mm][Dd][Gg][Pp][Uu]|[Nn][Vv][Ii][Dd][Ii][Aa]|[Gg][Pp][Uu]|[Ss]uspend|[Rr]esume'
else report SKIP "journalctl missing"; fi
log "Counts are clues, NOT confirmed Cutefish errors; journal visibility depends on user permissions."

if ((guided)); then
  section "Guided UI tests / manual regression evidence"
  printf '\nJawab p=pass, f=fail/bug, n=fitur belum ada, s=skip.\nJangan lakukan shutdown, logout, suspend, force quit, atau perubahan profil Firefox dari script ini.\n' >&2
  ask() {
    local id=$1 prompt=$2 ans note
    printf '\n[%s] %s\n' "$id" "$prompt" >&2
    while true; do
      printf 'p/f/n/s [s]: ' >&2
      if ! IFS= read -r ans; then ans=s; fi
      case "${ans,,}" in
        p) log "MANUAL $id PASS"; ((p_count+=1)); break ;;
        f)
          log "MANUAL $id FAIL"; ((f_count+=1))
          printf 'Catatan bug singkat (jangan tulis URL, nama file pribadi, atau password): ' >&2
          IFS= read -r note || note=""
          # Strip control characters; limit note length.
          note=$(printf '%s' "$note" | tr -d '\000-\037\177' | head -c 300)
          log "  Note: ${note:-none}"; break ;;
        n) log "MANUAL $id NOT_IMPLEMENTED"; ((n_count+=1)); break ;;
        s|"") log "MANUAL $id SKIPPED"; ((s_count+=1)); break ;;
        *) printf 'Pilih p, f, n, atau s.\n' >&2 ;;
      esac
    done
  }
  # UI cases are intentionally selected by milestone. G runs the whole suite.
  # Stable IDs make before/after logs comparable. Auto-only never claims UI PASS.
  check_for() {
    local stages=$1; shift
    if stage_has "$stages"; then ask "$@"; fi
  }
  check_for "baseline A1 A2" A01 "Klik logo/menu sistem, About dan Settings. Menu tampil, action benar, Esc menutup, tanpa mengeksekusi power actions?"
  check_for "A1" A1-02 "About Computer: OS, CPU/RAM/GPU/versi Cutefish sesuai data asli, Details membuka Settings About?"
  check_for "A1" A1-03 "Recent, Software Updates, Force Quit (jika sudah tersedia) membuka tujuan valid. Jangan konfirmasi force quit/power action; Esc/Cancel aman?"
  check_for "baseline A2 A3 A4 F" A02 "Pindah fokus File Manager, Terminal native, Settings dan desktop. Nama/menu aktif ikut berubah; submenu dan disabled item benar?"
  check_for "A2" A2-02 "Pindah app/window cepat, dialog modal, tutup app pemilik menu. Menu lama tidak tertinggal dan action tetap benar?"
  check_for "baseline A2 A3 F" A03 "Klik Wi-Fi, Bluetooth (jika ada), volume, battery, clock/notifications dan Control Center. Data/status cocok? Jangan putuskan jaringan."
  check_for "baseline A3 A4 F" A04 "Coba fullscreen di app biasa/Firefox, reveal bar dan kembali. Menu tidak overlap atau hilang?"
  check_for "baseline A2 A3 E" A05 "Buka Menu Bar Settings. Uji visibility toggle yang aman, lalu kembalikan setting semula. Tampilan dan persistensi benar?"
  check_for "A3" A3-02 "Jika tersedia, coba display kedua/narrow layout, banyak status icon dan overflow. Jangan cabut display utama. Periksa bar di output yang benar."
  check_for "A3 F" A3-03 "Light/dark, scaling dan reduced effects (jika ada): bar terbaca, text/icon tidak overlap, focus keyboard benar? Pulihkan preferensi awal."
  if stage_has baseline A4; then
    ask F01 "Buka Firefox normal dari Dock/launcher. about:support -> Window Protocol menunjukkan wayland, dan browser responsif? Jangan ubah about:config."
    printf '  Window Protocol [wayland/xwayland/x11/unknown]: ' >&2
    IFS= read -r protocol || protocol=unknown
    case "${protocol,,}" in wayland|xwayland|x11) log "Firefox reported Window Protocol: ${protocol,,}";; *) log "Firefox reported Window Protocol: unknown";; esac
    ask F02 "Dengan konfigurasi Firefox sekarang, Global Menu muncul dan action File/Edit/View berfungsi? Cek window normal/private dan fokus app lain; jangan akses riwayat pribadi."
    ask F03 "Firefox tabs, typing, scrolling, submenu, fullscreen, titlebar dan close/restore normal? Bila Global Menu belum aktif, nilai fallback browser native."
    ask F04 "Firefox Ctrl+O/file chooser tampil dan bisa Cancel tanpa error? Cek native menu tetap dapat digunakan."
  fi
  check_for "A4" A4-05 "Cek about:config kedua pref GTK Global Menu hanya jika tersedia. Catat status aktif/fallback lewat catatan bug; jangan ubah profil pribadi. Menu dan extension responsif?"
  check_for "A4" A4-06 "Uji chooser Open/Save, private window, Dock/grouping, theme dan window controls tanpa memilih file pribadi. Cancel chooser; tidak perlu share screen."
  check_for "baseline A4 F" D01 "Buka dua window app sama. Super+Tab dan Super+grave (backtick) grouping/same-app cycle benar? Dock tidak menduplikasi app secara keliru?"
  if stage_has baseline C1 C2 C3 D; then
    fixture=$(mktemp -d "$HOME/cutefish-test.XXXXXX" 2>/dev/null) || fixture=""
    if [[ -n "$fixture" ]]; then
      if mkdir "$fixture/Folder uji - café" && printf 'Cutefish test A\n' > "$fixture/sample-a.txt" && printf 'Cutefish test B\n' > "$fixture/sample-b.txt" && printf 'Hidden test\n' > "$fixture/.hidden-test"; then
        # Valid minimal synthetic PPM image, malformed PDF test input.
        printf 'P3\n2 2\n255\n255 0 0  0 255 0\n0 0 255  255 255 255\n' > "$fixture/sample-image.ppm"
        printf 'Not a valid PDF - synthetic error test.\n' > "$fixture/broken.pdf"
        printf '\nFolder uji sintetis: %s\nPakai HANYA folder ini untuk tes file. Folder ditinggal agar lo bisa cek/hapus sendiri. Jangan pakai file pribadi.\n' "$fixture" >&2
        log "Synthetic file test fixture created (path intentionally omitted)"
        check_for "baseline C1 C2 C3" C01 "Di folder uji: Grid/List, sidebar, path bar, sort, hidden items, tab baru dan navigation bekerja?"
        check_for "baseline C1" C02 "Menu View punya Show/Hide Status Bar dan Path Bar terpisah, count/capacity sesuai, preferensi bertahan saat reopen? Jika belum ada jawab n."
        check_for "C1" C1-03 "Status Bar hitungan item/selection benar untuk banyak item, folder kosong, hidden files dan search. Path Bar/Status Bar dapat dipisah?"
        check_for "baseline C2" C03 "Column/Gallery view dan preview panel tersedia dan bekerja? Jika belum, jawab n."
        check_for "C2" C2-02 "Di Column/Gallery, ganti selection, naik/turun folder, back/forward, resize window dan buka tab. Preview tidak tertukar?"
        check_for "baseline C1 C2 C3" C04 "Copy, rename, move dan undo hanya file sample dalam folder uji; jangan permanent delete. Berfungsi?"
        check_for "baseline C2 D" C05 "Pilih sample text, tekan Space (Quick Look), tutup. Preview dan fokus kembali benar?"
        check_for "baseline C1" C06 "Buka terminal dari folder uji bernama café. Terminal native Cutefish terbuka, pwd menuju folder yang tepat?"
        check_for "C3" C3-01 "Tags, Recents, saved searches dan search cancellation: coba pada file sintetis; apakah hasil dan persistensi akurat?"
        check_for "C3" C3-02 "Toolbar/sidebar/custom view options dapat diatur dan direset, per-folder/mode tidak tertukar? Pulihkan setting awal."
        check_for "D" D-02 "Preview sample-image.ppm dan broken.pdf melalui Space. Bila format didukung, preview gambar benar; PDF rusak gagal dengan aman tanpa shell crash?"
        check_for "D" D-03 "Jika ada sample PDF/media lokal nonprivat yang memang milik lo, uji preview multi-item, cancel/loading, navigation, open-with. Jika tidak ada test sample, skip."
      else report WARN "Fixture creation incomplete; skip file tests; folder left intact"
      fi
    else report SKIP "Cannot create synthetic fixture; file tests not run"; fi
  fi
  check_for "baseline B E" B01 "Super+Space atau ikon Search membuka universal search dan menemukan app/settings? Jika fitur belum ada jawab n."
  check_for "B" B-02 "Uji file-name search, kategori, kalkulator, ESC dan Enter. Ketik cepat dan ganti query, hasil tidak stale? Jangan cari file pribadi."
  check_for "B" B-03 "Search privacy/exclusions/clear history, clipboard opt-in (tanpa membaca atau menyalin rahasia), pengaturan Search bekerja?"
  check_for "baseline A1 E" E01 "Settings sidebar search, navigasi, halaman About, Menu Bar dan Audio dapat dibuka tanpa crash?"
  check_for "E" E-02 "Deep link ke halaman relevan, back/forward, narrow window, keyboard/focus, active search, dark/light terbaca?"
  check_for "E" E-03 "Network, Bluetooth, audio, power, display dan privacy menunjukkan kondisi hardware asli; jika tidak tersedia, feedback jelas?"
  check_for "F" F-02 "Overview, gestures bila hardware mendukung, panel popup, keyboard shortcuts dan context menu bekerja; tidak memicu action salah?"
  check_for "F" F-03 "Catat kondisi setelah suspend/resume atau login ulang jika SUDAH diuji terpisah. Jangan suspend atau logout selama runner aktif; skip jika belum."
  check_for "F" F-04 "Dengan beban ringan seperti baseline, animasi, scrolling, tab dan window move responsif; no flicker/hang?"
  if [[ "$milestone" == G ]]; then
    ask G-01 "Apakah build modern/legacy, validasi paket/checksum dan APT simulation telah diuji terpisah? Jawab skip jika belum."
    ask G-02 "Apakah fresh install VM, upgrade dari R3, rollback dan reboot/suspend-resume telah diuji terpisah? Jawab skip jika belum."
  fi
  section "Post-guided process snapshot"
  process_snapshot
else log "Guided UI test not run. Rerun this milestone with --guided to record manual visual/interaction evidence."; fi

section "Summary"
log "Automatic probes: OK=$ok WARN=$warn FAIL=$fail SKIP=$skip"
log "Manual tests: PASS=$p_count FAIL=$f_count NOT_IMPLEMENTED=$n_count SKIP=$s_count"
log "No release PASS implied: actual build/runtime UI behaviors require separate evidence."
log "No packages installed, no settings/profiles written, no services restarted or power actions invoked by script."
log "End: $(date -Is)"
log "COMPLETE"
finished=1
printf '\nSelesai. Upload log TXT milestone ini untuk dianalisis:\n%s\n' "$logfile"
printf 'Probe: OK=%d WARN=%d FAIL=%d SKIP=%d | UI: PASS=%d FAIL=%d N/A=%d SKIP=%d\n' "$ok" "$warn" "$fail" "$skip" "$p_count" "$f_count" "$n_count" "$s_count"
printf 'Review log sebelum upload. WARN/SKIP tidak otomatis berarti bug.\n'
