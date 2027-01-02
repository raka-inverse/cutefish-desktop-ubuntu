#!/usr/bin/env bash
set -euo pipefail

cd /workspace

export DEBIAN_FRONTEND=noninteractive
export LC_ALL=C.UTF-8
export TZ=UTC

echo "=== Cutefish Ubuntu 26.04 Full Desktop CI Build ==="

mkdir -p build/done
mkdir -p logs
mkdir -p packages/dev
mkdir -p packages/debug

echo "=== Installing build dependencies ==="

apt-get update

apt-get install -y --no-install-recommends \
    build-essential \
    ccache \
    ca-certificates \
    curl \
    git \
    patch \
    xz-utils \
    unzip \
    gettext \
    file \
    python3 \
    python-is-python3 \
    binutils \
    gnupg \
    dpkg-dev \
    $(cat scripts/deps)

export CCACHE_DIR=/workspace/.ccache
export CCACHE_MAXSIZE=5G
export CCACHE_COMPRESS=true
export CCACHE_BASEDIR=/workspace
export CCACHE_COMPILERCHECK=content

export CMAKE_C_COMPILER_LAUNCHER=ccache
export CMAKE_CXX_COMPILER_LAUNCHER=ccache

export PATH="/usr/lib/ccache:$PATH"

mkdir -p "$CCACHE_DIR"

ccache --zero-stats
ccache --show-stats
echo "=== Fetching pinned external Skia ==="

bash scripts/ci-fetch.sh

echo "=== Verifying source archives ==="

(
    cd sources
    sha256sum -c *.sha256
)

echo "=== Preparing build tree ==="

bash scripts/prepare

echo "=== Preparing PDFium ==="

bash scripts/pdfium 2>&1 | tee logs/pdfium-check

echo "=== Configuring parallel compilation ==="

cp scripts/one scripts/ci-one

sed -i \
    -e 's/parallel=2/parallel=4/g' \
    -e 's/CMAKE_BUILD_PARALLEL_LEVEL=2/CMAKE_BUILD_PARALLEL_LEVEL=4/g' \
    scripts/ci-one

echo "=== Building metapackage ==="

dpkg-deb --root-owner-group \
    -Zxz -z6 \
    --build packaging/meta packages/

echo "=== Starting compilation ==="

for component in \
    icons \
    wallpapers \
    cutefish-toolkit \
    cutefish-framework \
    cutefish-core \
    cutefish-compositor \
    cutefish-dm \
    plymouth-theme \
    filemanager \
    settings \
    xdg-desktop-portal-cutefish \
    qt-plugins \
    calculator \
    calendar \
    clock \
    disk-utility \
    preview \
    system-monitor \
    text-editor \
    video-player \
    cutefish-ghostty-vt \
    terminal
do

    echo "::group::Building $component"

    echo "$(date -Is) Building $component" \
        | tee -a logs/progress

    if [[ "$component" == "cutefish-ghostty-vt" ]]; then

        bash scripts/ghost \
            2>&1 | tee "logs/$component.build"

    else

        bash scripts/ci-one "$component" \
            2>&1 | tee "logs/$component.build"

        case "$component" in
            cutefish-toolkit|cutefish-framework)
                apt-get install -y --no-install-recommends --no-remove ./packages/"${component}"_*.deb
                ;;
        esac

    fi

    touch "build/done/$component"

    echo "$(date -Is) Completed $component" \
        | tee -a logs/progress

    df -h /

    echo "::endgroup::"

done

echo "=== Generating checksums ==="

sha256sum packages/*.deb > SHA256SUMS

echo "=== Generated packages ==="

ls -lh packages/*.deb

ccache --show-stats

echo "=== Compilation completed ==="
