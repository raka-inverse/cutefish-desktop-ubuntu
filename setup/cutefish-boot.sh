#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Ubuntu Server 26.04. Changes boot enablement only; no --now or masking.
set -euo pipefail
export LC_ALL=C
mode=${1:---check}
opt=${2:-}
die(){ echo "STOP: $*" >&2; exit 1; }
case "$mode:$opt" in
 --check:|--plan:|--apply:|--plan:--include-iscsi|--apply:--include-iscsi|--rollback:) ;;
 *) echo 'Usage: bash cutefish-boot.sh [--check|--plan|--apply|--rollback] [--include-iscsi (plan/apply only)]'; exit 2;;
esac
(( $# <= 2 )) || exit 2
waitunit=systemd-networkd-wait-online.service
iscsi=(open-iscsi.service iscsid.socket)
state(){ systemctl is-enabled "$1" 2>/dev/null || :; }
if [[ $mode == --check ]]; then
 for u in NetworkManager.service NetworkManager-wait-online.service systemd-networkd.service systemd-networkd.socket "$waitunit" "${iscsi[@]}"; do
    printf '%-44s %s\n' "$u" "$(state "$u")"
 done
 systemd-analyze time || :
 systemd-analyze critical-chain graphical.target --no-pager || :
 systemctl --failed --no-pager
 exit 0
fi
[[ -z ${SSH_CONNECTION:-}${SSH_TTY:-}${SSH_CLIENT:-} || $mode == --plan ]] || die 'Gunakan konsol lokal.'
if (( EUID )); then exec sudo bash "$0" "$@"; fi
. /etc/os-release
[[ $ID == ubuntu && $VERSION_ID == 26.04 ]] || die 'Khusus Ubuntu 26.04.'
umask 077
dir=/var/backups/cutefish-boot
saved=$dir/enabled
if [[ $mode != --plan ]]; then
 install -d -m 700 "$dir"
 exec 9>"$dir/lock"
 flock -n 9 || die 'Skrip sedang berjalan.'
fi
restore(){
 local unit
 while read -r unit; do
   case "$unit" in
    systemd-networkd-wait-online.service|open-iscsi.service|iscsid.socket) systemctl enable "$unit" || return 1;;
    *) return 1;;
   esac
 done < "$saved"
 mv "$saved" "$dir/restored-$(date +%s)"
}
if [[ $mode == --rollback ]]; then
 [[ -s $saved ]] || die 'Tidak ada perubahan tersimpan.'
 restore || die "Cek $saved dan status unit."
 echo 'Unit sebelumnya diaktifkan untuk boot berikutnya.'
 exit 0
fi
todo=()
if [[ $(state "$waitunit") == enabled ]]; then
 systemctl is-active --quiet NetworkManager && [[ $(state NetworkManager) == enabled ]] || die 'NetworkManager belum aktif dan enabled.'
 [[ $(state systemd-networkd.service) == disabled && $(state systemd-networkd.socket) == disabled ]] || die 'networkd atau socket masih dikonfigurasi. Selesaikan migrasi jaringan dahulu.'
 [[ $(systemctl is-active systemd-networkd.service || :) == inactive ]] || die 'networkd belum inactive.'
 todo+=("$waitunit")
fi
if [[ $opt == --include-iscsi ]]; then
 for u in "${iscsi[@]}"; do
    if [[ $(state "$u") == enabled ]]; then todo+=("$u"); fi
 done
 if [[ " ${todo[*]} " == *iscsi* ]]; then
   for d in /etc/iscsi/nodes /var/lib/iscsi/nodes /sys/class/iscsi_session /sys/firmware/ibft; do
      if [[ -d $d && -n $(find "$d" -mindepth 1 -print -quit) ]]; then die "Data iSCSI ditemukan di $d."; fi
   done
   if compgen -G '/dev/disk/by-path/*iscsi*' >/dev/null || grep -Eiq 'iscsi|_netdev|[[:space:]](nfs4?|cifs)[[:space:]]' /proc/cmdline /etc/fstab /proc/mounts; then
      die 'Ada indikasi storage jaringan.'
   fi
   if command -v iscsiadm >/dev/null; then
      for kind in node session; do
        rc=0
        iscsiadm -m "$kind" >/dev/null 2>&1 || rc=$?
        [[ $rc == 21 ]] || die "Status iSCSI $kind tidak kosong atau tidak diketahui."
      done
   else die 'Tidak bisa memeriksa iscsiadm.'; fi
 fi
fi
(( ${#todo[@]} )) || { echo 'Tidak ada unit yang perlu diubah.'; exit 0; }
printf 'Disable untuk boot berikutnya: %s\n' "${todo[@]}"
[[ $mode != --plan ]] || exit 0
[[ ! -e $saved ]] || die 'Ada transaksi lama. Periksa --rollback.'
[[ -t 0 ]] || die 'Butuh terminal lokal.'
read -rp 'Pastikan laptop tidak memakai storage jaringan. Ketik LOKAL: ' answer
[[ $answer == LOKAL ]] || die 'Dibatalkan.'
printf '%s\n' "${todo[@]}" > "$saved"
trap 'trap - EXIT; restore || echo "Cek backup $saved"; exit 1' EXIT
trap 'exit 1' INT TERM
for u in "${todo[@]}"; do
 systemctl disable "$u"
 [[ $(state "$u") == disabled ]] || die "Cek $u"
done
trap - EXIT INT TERM
echo "Selesai. Daftar unit awal: $saved. Berlaku saat reboot."
