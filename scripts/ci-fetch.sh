#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

mkdir -p sources logs build packages

if [[ ! -s versions.lock ]]; then
    echo "ERROR: versions.lock is missing"
    exit 1
fi

while read -r name sha digest; do

    [[ "$name" =~ ^[a-z0-9_-]+$ ]]
    [[ "$sha" =~ ^[a-f0-9]{40}$ ]]
    [[ "$digest" =~ ^[a-f0-9]{64}$ ]]

    org="cutefishos"

    if [[ "$name" == "skia" ]]; then
        org="google"
    fi

    file="sources/${name}.tar.gz"

    echo "========================================"
    echo "Repository: $org/$name"
    echo "Commit: $sha"
    echo "========================================"

    if [[ ! -s "$file" ]] ||
       ! echo "$digest  $file" | sha256sum -c -; then

        curl -fLsS \
            --retry 5 \
            --retry-delay 5 \
            "https://codeload.github.com/$org/$name/tar.gz/$sha" \
            -o "$file.part"

        echo "$digest  $file.part" | sha256sum -c -

        mv "$file.part" "$file"
    fi

    echo "$digest  $name.tar.gz" > "sources/$name.sha256"

    echo "[OK] $name verified"

done < versions.lock

mkdir -p sources/packaging-ci

tar -xzf sources/packaging.tar.gz \
    --strip-components=1 \
    -C sources/packaging-ci

echo "All source archives downloaded and verified."
