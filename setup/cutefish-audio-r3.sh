#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Ubuntu 26.04 + Cutefish. Run as the logged-in desktop user.
set -euo pipefail
export LC_ALL=C
usage() {
    cat <<'EOF'
bash cutefish-audio-r3.sh [--check|--plan|--apply|--install|--test]
  --check    Lihat paket, unit, kartu dan output. Tidak menjalankan service.
  --plan     Simulasi APT untuk paket audio yang kurang.
  --apply    Aktifkan audio user dengan paket yang sudah tersedia.
  --install  Pasang paket yang kurang via sudo APT lalu jalankan --apply.
  --test     Putar suara uji kiri/kanan pada output default, lalu speaker-test.
Tidak mengubah volume, perangkat default, konfigurasi jaringan, atau PAM.
EOF
}
fail() { printf 'STOP: %s\n' "$*" >&2; exit 1; }
mode=${1:---check}
(( $# <= 1 )) || { usage; exit 2; }
case "$mode" in
    --help|-h) usage; exit 0 ;;
    --check|--plan|--apply|--install|--test) ;;
    *) usage; exit 2 ;;
esac
(( EUID != 0 )) || fail 'Jalankan tanpa sudo dari terminal Cutefish.'
[[ -r /etc/os-release ]] || fail 'OS tidak terdeteksi.'
. /etc/os-release
if [[ "${ID:-}:${VERSION_ID:-}" != ubuntu:26.04 && "$mode" != --check ]]; then
    fail 'Mode ini khusus Ubuntu 26.04.'
fi
packages=(pipewire-audio bluez alsa-utils alsa-ucm-conf alsa-topology-conf rtkit)
units=(pipewire.socket pipewire-pulse.socket wireplumber.service pipewire.service pipewire-pulse.service)
missing=()
for pkg in "${packages[@]}"; do
    if [[ $(dpkg-query -W -f='${Status}' "$pkg" 2>/dev/null || :) != 'install ok installed' ]]; then
        missing+=("$pkg")
    fi
done
if (( ${#missing[@]} )); then
    echo "Paket belum terpasang: ${missing[*]}"
else
    echo 'Paket dasar audio lengkap.'
fi
install_missing() {
    (( ${#missing[@]} )) || return 0
    apt-get -s --no-remove --no-install-recommends install "${missing[@]}" || fail 'Simulasi gagal. Cek indeks APT atau konflik paket.'
    if [[ "$mode" == --install ]]; then
        read -r -p 'Lanjut instalasi? Ketik YA: ' answer || exit 1
        [[ "$answer" == YA ]] || fail 'Dibatalkan.'
        sudo apt-get --no-remove --no-install-recommends install "${missing[@]}"
    fi
}
if [[ "$mode" == --plan ]]; then install_missing; exit 0; fi
[[ -n ${XDG_RUNTIME_DIR:-} && -S $XDG_RUNTIME_DIR/bus ]] ||
    fail 'Buka terminal di sesi desktop user yang sedang login.'
systemctl --user show-environment >/dev/null || fail 'User manager tidak tersedia.'
report() {
    printf "Bluetooth service: "; systemctl is-active bluetooth.service || :
    dpkg-query -W pipewire-alsa libspa-0.2-bluetooth 2>/dev/null || :
    local u state enabled
    for u in "${units[@]}"; do
        state=$(systemctl --user is-active "$u" 2>/dev/null || :)
        enabled=$(systemctl --user is-enabled "$u" 2>/dev/null || :)
        printf '%-26s %-15s %s\n' "$u" "${state:-unknown}" "${enabled:-unknown}"
    done
    if [[ -r /proc/asound/cards ]]; then cat /proc/asound/cards; fi
    if systemctl --user is-active --quiet pipewire.service && command -v wpctl >/dev/null; then
        timeout 6 wpctl status || echo 'Tidak dapat membaca status PipeWire.'
        timeout 5 wpctl get-volume @DEFAULT_AUDIO_SINK@ || echo 'Output default belum siap.'
    fi
    return 0
}
if [[ "$mode" == --check ]]; then report; exit 0; fi
if [[ "$mode" == --test ]]; then
    echo 'Cek volume dan lepas headphone jika perlu. Tes akan memutar suara.'
    read -r -p 'Tekan Enter untuk mulai, Ctrl+C untuk batal. ' _
    for side in Left Right; do
        wav="/usr/share/sounds/alsa/Front_$side.wav"
        [[ -r "$wav" ]] || fail "Tidak ada $wav. Cek alsa-utils."
        timeout 12 pw-play "$wav"
    done
    timeout 25 speaker-test -c 2 -t wav -l 1
    echo 'Tes selesai. Pastikan suara terdengar di kedua sisi.'
    exit 0
fi
if [[ -n ${SSH_CONNECTION:-} || -z ${WAYLAND_DISPLAY:-}${DISPLAY:-} ]]; then
    fail 'Gunakan terminal lokal di desktop Cutefish.'
fi
if systemctl --user is-active --quiet pulseaudio.service pulseaudio.socket pipewire-media-session.service; then
    fail 'Pulseaudio atau pipewire-media-session aktif. Cek konflik sebelum mengubah audio.'
fi
if [[ "$mode" == --install ]]; then install_missing; fi
if [[ "$mode" == --apply && ${#missing[@]} -gt 0 ]]; then echo "Aktivasi saja. Jalankan --plan untuk melihat paket tambahan."; fi
systemctl --user daemon-reload
for u in "${units[@]}"; do
    [[ $(systemctl --user show "$u" -p LoadState --value) == loaded ]] ||
        fail "Unit $u tidak tersedia atau dimask. Cek --plan."
done
systemctl --user enable --now pipewire.socket pipewire-pulse.socket
systemctl --user enable --now wireplumber.service
systemctl --user start pipewire.service pipewire-pulse.service
for u in "${units[@]}"; do
    systemctl --user is-active --quiet "$u" || fail "$u belum aktif."
done
command -v wpctl >/dev/null || fail 'wpctl tidak tersedia. Cek paket wireplumber.'
for attempt in {1..10}; do
    if timeout 3 wpctl get-volume @DEFAULT_AUDIO_SINK@ >/dev/null 2>&1; then break; fi
    sleep 1
done
report
sink=$(timeout 5 wpctl inspect @DEFAULT_AUDIO_SINK@) || fail 'Tidak ada output default. Cek wpctl status dan aplay -l.'
if grep -Eq 'node.name = "auto_null"|Dummy Output' <<<"$sink"; then
    fail 'Hanya Dummy Output. Periksa driver, firmware dan profil kartu.'
fi
echo 'Service aktif dan output default tersedia. Gunakan --test untuk cek suara.'
