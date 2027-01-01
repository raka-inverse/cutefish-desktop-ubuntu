#!/usr/bin/env bash
set -euo pipefail
((EUID!=0)) || { echo 'Run without sudo'; exit 2; }
zipfile=${1:-"$HOME/Downloads/cutefish-ubuntu-26.04-full-amd64-modern.zip"}
[[ -f "$zipfile" ]] || { echo "Missing $zipfile"; exit 2; }
dir=$(mktemp -d "$HOME/Documents/cutefish-rc3-modern-XXXXXX")
echo "Extracting to $dir"
unzip -q "$zipfile" -d "$dir"
cd "$dir"
[[ -s SHA256SUMS && -d packages ]] || { echo 'Expected the full Modern artifact'; exit 2; }
sha256sum --check --strict SHA256SUMS
shopt -s nullglob
debs=()
for bin in cutefish-compositor cutefish-settings cutefish-filemanager; do
 files=(./packages/"$bin"_*.deb)
 (("${#files[@]}"==1)) || { echo "Missing or ambiguous $bin"; exit 2; }
 debs+=("${files[0]}")
done
found=0
for f in ./packages/*.deb; do
 dpkg-deb --fsys-tarfile "$f" | tar -tf - > "$dir/files.list"
 if grep -Eq '/lib[^/]*[Cc]utefish[^/]*[Tt]oolkit[^/]*\.so|/lib[Cc]utefish[Uu][Ii]\.so' "$dir/files.list" || [[ $f == ./packages/cutefish-toolkit_*.deb ]];then
   debs+=("$f");found=1
 fi
 if [[ $f == ./packages/cutefish-settings_* ]];then
   dpkg-deb --fsys-tarfile "$f" | tar -xOf - ./usr/bin/cutefish-widgets | LC_ALL=C grep -aF "No matching widgets" >/dev/null || { echo "Not RC3";exit 2; }
   if grep -Eq '/usr/bin/cutefish-(hub|search)$' "$dir/files.list";then echo "Old RC2 artifact";exit 2;fi
   for cmd in weather widgets;do
     grep -q "/usr/bin/cutefish-$cmd$" "$dir/files.list" || { echo "Missing RC2 $cmd in settings"; exit 2; }
   done
 fi
done
((found)) || { echo 'Toolkit package unidentified. Stopped before installation.'; exit 2; }
for f in "${debs[@]}"; do
 grep -Fqx "$(sha256sum "${f#./}")" SHA256SUMS || { echo "Not listed in SHA256SUMS $f"; exit 2; }
done
apt-get -s --no-remove --reinstall install "${debs[@]}"
sudo apt-get --no-remove --reinstall install "${debs[@]}"
echo 'Save your work. Log out and log back in to Cutefish before testing.'
