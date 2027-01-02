#!/usr/bin/env bash
set -euo pipefail
((EUID!=0)) || { echo 'Run without sudo'; exit 2; }
zipfile=${1:-"$HOME/Downloads/cutefish-ubuntu-26.04-full-amd64-modern.zip"}
[[ -f "$zipfile" ]] || { echo "Missing $zipfile"; exit 2; }
dir=$(mktemp -d "$HOME/Documents/cutefish-rc32-modern-XXXXXX")
echo "Extracting to $dir"
unzip -q "$zipfile" -d "$dir"
cd "$dir"
[[ -s SHA256SUMS && -d packages ]] || { echo 'Expected the full Modern artifact'; exit 2; }
sha256sum --check --strict SHA256SUMS
files=(./packages/cutefish-filemanager_*.deb)
((${#files[@]}==1)) || exit 2
f=${files[0]}
grep -Fqx "$(sha256sum "${f#./}")" SHA256SUMS
[[ $(dpkg-deb -f "$f" Package) == cutefish-filemanager ]]
apt-get -s --no-remove --reinstall install "$f"
sudo apt-get --no-remove --reinstall install "$f"
