#!/usr/bin/env bash
set -euo pipefail

cd /workspace

export LC_ALL=C

mkdir -p logs

echo "=== Cutefish Package Validation ==="

echo "=== Checking generated packages ==="

if ! compgen -G "packages/*.deb" > /dev/null; then
    echo "ERROR: No DEB packages found"
    exit 1
fi

echo "=== Verifying SHA256 checksums ==="

sha256sum -c SHA256SUMS

echo "=== Checking required Ubuntu Full packages ==="

required_packages=(
    cutefish-desktop-ubuntu
    cutefish-toolkit
    cutefish-framework
    cutefish-core
    cutefish-compositor
    cutefish-dm
    cutefish-plymouth-theme
    cutefish-icon-theme
    cutefish-wallpapers
    cutefish-filemanager
    cutefish-settings
    cutefish-terminal
    cutefish-qt-plugins
    cutefish-calculator
    cutefish-calendar
    cutefish-clock
    cutefish-disk-utility
    cutefish-preview
    cutefish-system-monitor
    cutefish-text-editor
    cutefish-video-player
    xdg-desktop-portal-cutefish
)

for deb in packages/*.deb; do
    dpkg-deb -f "$deb" Package
done | sort -u > logs/package-list

for pkg in "${required_packages[@]}"; do
    if ! grep -Fxq "$pkg" logs/package-list; then
        echo "ERROR: Missing required package: $pkg"
        exit 1
    fi
    echo "[OK] $pkg"
done

for pkg in cutefish-release cutefish-computer-use cutefish-installer; do
    if grep -Fxq "$pkg" logs/package-list; then
        echo "ERROR: Unexpected package: $pkg"
        exit 1
    fi
done

echo "=== All required desktop packages present ==="

echo "=== Auditing package metadata ==="

python3 scripts/audit.py 2>&1 | tee logs/audit

echo "=== Checking ELF compatibility ==="

bash scripts/elf 2>&1 | tee logs/elf

if grep -Eq 'not found|undefined symbol' logs/elf; then
    echo "ERROR: Missing library or undefined symbol"
    exit 1
fi

if grep -Eq 'REVIEW-ISA|ISA needed:.*x86-64-v[34]' logs/elf; then
    echo "::warning::CPU compatibility requires runtime testing"
    grep -E 'REVIEW-ISA|ISA needed:' logs/elf > logs/cpu-review.log
fi

echo "=== Simulating APT installation ==="

apt-get --simulate --no-remove \
    install ./packages/*.deb \
    2>&1 | tee logs/simulation

if grep -Eq \
    'DOWNGRADED|^Remv |^Inst (cutefish-release|cutefish-computer-use|cutefish-installer) ' \
    logs/simulation; then

    echo "ERROR: Unexpected package transaction detected"
    exit 1
fi

echo "=== Generating package manifest ==="

for package in packages/*.deb; do
    dpkg-deb -f "$package" Package Version Architecture
done | tee logs/manifest

echo "=== Final checksum validation ==="

sha256sum -c SHA256SUMS

sha256sum SHA256SUMS > logs/validated

echo "========================================"
echo "Cutefish package validation completed"
echo "Target: Ubuntu Server 26.04 Full Desktop"
echo "Architecture: AMD64"
echo "========================================"

ls -lh packages/*.deb
