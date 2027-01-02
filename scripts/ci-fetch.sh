#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p sources logs build packages
read -r name sha digest < <(grep '^skia ' versions.lock)
[[ $sha =~ ^[0-9a-f]{40}$ && $digest =~ ^[0-9a-f]{64}$ ]]
cd sources
echo "$digest  skia.tar.gz" > skia.sha256
if ! sha256sum --status -c skia.sha256; then
    curl -fLsS --retry 5 "https://codeload.github.com/google/skia/tar.gz/$sha" -o skia.tar.gz.part
    echo "$digest  skia.tar.gz.part" | sha256sum -c -
    mv skia.tar.gz.part skia.tar.gz
fi
sha256sum -c skia.sha256
