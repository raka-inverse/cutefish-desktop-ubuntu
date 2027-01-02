#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")/.."
mkdir -p logs/desktop-tests/RC3.2
log=$(mktemp --suffix=.txt logs/desktop-tests/RC3.2/files-XXXXXXXX)
dir=$(mktemp -d "$HOME/Documents/Files-test-XXXXXXXX")
mkdir "$dir"/{Car,Carrot,Cutefish}
printf 'Folder uji %s\nLog %s\n' "$dir" "$log"
xdg-open "$dir" || echo "Buka folder uji di Files"
for q in 'Ketik cu cepat. Cutefish terpilih?' 'Tunggu satu detik lalu ketik carr. Carrot terpilih?' 'Tunggu satu detik lalu tekan c tiga kali. Seleksi bergantian?' 'Pilih dua folder lalu Ctrl+Shift+N. Hanya folder baru terpilih dan langsung rename? Tekan Enter untuk konfirmasi.' 'Cut dua folder uji lalu klik area kosong. Dua ikon tetap redup?' 'Esc mengembalikan opacity? Coba Cut lalu Copy item lain juga.' 'Cut Car dan paste ke folder baru. Setelah berhasil ikon kembali normal?';do
 read -rp "$q [y/n/s] " a || a=s
 case "$a" in y) status=PASS;; n) status=FAIL;; *) status=SKIP;; esac
 printf '[%s] %s\n' "$status" "$q" |tee -a "$log"
done
echo "Log $log. Folder uji boleh dihapus setelah selesai."
