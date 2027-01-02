#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Ubuntu Server 26.04, local desktop only. Never print Netplan credentials.
set -euo pipefail
export LC_ALL=C
mode=${1:---check}
die(){ echo "STOP: $*" >&2; exit 1; }
case "$mode" in
 --check|--plan|--apply|--rollback) ;;
 *) echo 'Usage: bash cutefish-network.sh [--check|--plan|--apply|--rollback]'; exit 2;;
esac
(( $# <= 1 )) || exit 2
[[ -z ${SSH_CONNECTION:-}${SSH_TTY:-}${SSH_CLIENT:-} || $mode == --check || $mode == --plan ]] || die "Gunakan konsol lokal."
if (( EUID )); then exec sudo bash "$0" "$mode"; fi
umask 077
dir=/var/backups/cutefish-network
file=/etc/netplan/99-cutefish-renderer.yaml
overlay(){ printf 'network:\n  version: 2\n  renderer: NetworkManager\n'; }
renderer(){ netplan get network.renderer | tr -d "\"' "; }
command -v netplan >/dev/null || die "Netplan tidak tersedia."
current=$(renderer) || die "Netplan tidak valid."
echo "Renderer global: ${current:-default}"
systemctl is-active NetworkManager.service || :
nmcli -f DEVICE,TYPE,STATE device status || :
if [[ $mode == --check ]]; then exit 0; fi
if [[ $mode != --rollback && $current == NetworkManager ]]; then
 echo 'Renderer sudah NetworkManager. Tidak ada perubahan. Periksa juga status per interface di atas.'
 exit 0
fi
. /etc/os-release
[[ $ID == ubuntu && $VERSION_ID == 26.04 ]] || die "Khusus Ubuntu 26.04."
if [[ $mode == --rollback ]]; then
 [[ -f $dir/current && -f $file && ! -L $file ]] && cmp -s "$dir/current" "$file" || die 'Tidak ada overlay milik skrip yang cocok.'
 echo 'Rollback menghapus hanya overlay buatan skrip.'
else
 [[ ! -e $file && ! -L $file && ! -e $dir/current ]] || die 'Overlay atau status lama sudah ada.'
 command -v nmcli >/dev/null || die 'Pasang network-manager dahulu.'
 systemctl is-active --quiet NetworkManager && systemctl is-enabled --quiet NetworkManager || die 'NetworkManager harus aktif dan enabled.'
 cfg=$(netplan get) || die 'Gagal membaca konfigurasi.'
 if grep -Eq '^[[:space:]]*(addresses|routes|routing-policy|gateway[46]|bridges|bonds|vlans|tunnels|vrfs|ovs|openvswitch|modems|virtual-ethernets|nm-devices|networkd|openvswitch):|^[[:space:]]{3,}renderer:.*networkd' <<<"$cfg"; then
    die 'Ada IP statik, renderer khusus, atau konfigurasi kompleks. Perlu review manual.'
 fi
 unset cfg
 echo "Rencana: tambah $file untuk DHCP desktop. Profil lama tetap di tempat. Tidak menonaktifkan networkd."
 [[ $mode != --plan ]] || exit 0
fi
[[ -t 0 ]] || die 'Butuh terminal lokal interaktif.'
echo 'Koneksi bisa terputus. Pastikan ada akses fisik dan tidak ada mount jaringan/iSCSI.'
read -rp 'Ketik LOKAL untuk melanjutkan: ' answer
[[ $answer == LOKAL ]] || die 'Dibatalkan.'
install -d -m 700 "$dir"
exec 9>"$dir/lock"
flock -n 9 || die 'Skrip sedang berjalan.'
backup=$(mktemp -d "$dir/snapshot.XXXXXXXX")
cp -a /etc/netplan "$backup/"
echo "Backup: $backup/netplan"
restore(){
 trap - EXIT INT TERM
 if [[ $mode == --apply ]]; then
    if cmp -s "$file" "$dir/current"; then rm -- "$file" "$dir/current"; fi
 else
    if [[ ! -e $file ]]; then cp "$dir/current" "$file"; fi
 fi
 echo 'Mengembalikan konfigurasi semula. Periksa konektivitas.'
 netplan generate && netplan apply || echo "Periksa backup $backup/netplan secara manual." >&2
 exit 1
}
if [[ $mode == --apply ]]; then
 [[ ! -e $file && ! -L $file && ! -e $dir/current ]] || die 'Konfigurasi berubah.'
 overlay > "$dir/current"
 (set -C; overlay > "$file")
else
 cmp -s "$dir/current" "$file" || die 'Overlay berubah.'
 rm -- "$file"
fi
trap restore EXIT
trap 'exit 1' INT TERM
netplan generate
if [[ $mode == --apply ]]; then [[ $(renderer) == NetworkManager ]] || die 'Renderer tertimpa konfigurasi lain.'; fi
echo 'Cek jaringan dari terminal lain sebelum menerima netplan try.'
netplan try --timeout 120
nmcli -f DEVICE,TYPE,STATE device status || :
read -rp 'Koneksi sudah sesuai? Ketik SIMPAN atau tunggu 60 detik untuk rollback: ' -t 60 answer
[[ $answer == SIMPAN ]] || exit 1
trap - EXIT INT TERM
if [[ $mode == --rollback ]]; then rm -- "$dir/current"; fi
echo 'Selesai. Periksa kembali setelah reboot.'
