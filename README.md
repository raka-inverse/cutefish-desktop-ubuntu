# Cutefish Desktop for Ubuntu

An independent community port of [Cutefish Desktop](https://cutefish.org/) for **Ubuntu 26.04 on AMD64**, maintained by [Raka Wijaya (@raka-inverse)](https://github.com/raka-inverse).

This project builds Cutefish from upstream source, adapts it to Ubuntu, and packages the desktop and its applications as Debian packages. The goal is to make Cutefish practical for everyday use on Ubuntu while keeping local changes easy to review as upstream evolves.

## What this port adds

- **Wayland and XWayland integration** — Uses the standard Wayland socket naming convention and adjusts XWayland authentication for compatibility with sandboxed applications.
- **Desktop shortcuts** — Adds keyboard shortcuts for cycling between windows of the same application.
- **Global shortcuts on Wayland** — Lets applications request shortcuts through the XDG Desktop Portal. A native Cutefish dialog lets users review, record, and approve key combinations. The compositor forwards press and release events even when another window has focus.
- **Application integration** — Adapts the desktop session for Snap applications and improves GTK theme integration.
- **Ubuntu packaging** — Builds the desktop, login manager, Plymouth boot theme, toolkit, and bundled applications together. The `cutefish-desktop-ubuntu` metapackage groups the desktop packages for installation.

## Build profiles

Both profiles target 64-bit x86 processors.

| Profile | Compiler target | Intended hardware |
| --- | --- | --- |
| Modern | `x86-64-v3` | CPUs supporting the x86-64-v3 instruction set |
| Legacy | Generic `x86-64` | Older CPUs, including Sandy Bridge as a target for testing |

Legacy hardware compatibility still needs verification on physical devices.

## How the build works

1. [versions.lock](versions.lock) records the upstream commit and archive SHA-256 checksum for each source.
2. The build downloads and verifies the source archives. [scripts/prepare](scripts/prepare) applies the [Ubuntu patches](patches/) in a deterministic order.
3. [GitHub Actions](https://github.com/raka-inverse/cutefish-desktop-ubuntu/actions) builds and validates the packages. The resulting ZIP includes the DEBs, build information, package list, source lockfile, and checksums.

Upstream updates are adopted by changing the pinned revisions and reviewing the affected patches. Rebuilding an existing revision keeps the same upstream source selection.

## R2 testing snapshot

The Ubuntu 26.04 R2 Modern build produced **22 DEB packages**. The patch series was replayed against fresh source archives for the desktop core, compositor, and portal backend. The [tests](tests/) directory includes checks for shortcut conflicts, permissions, cancellation, rollback, and session cleanup.

On a Dell Latitude 5300 with an Intel Core i5-8365U, the maintainer upgraded the core, compositor, and portal backend from R1 to R2 and tested the Wayland session. A standalone client registered and listed a shortcut through the public portal and received both press and release events. Discord Snap also registered **Toggle Mute** and received both events through the portal.

This testing covered an upgrade on one laptop. A clean installation, OBS Studio integration, and Discord Push to Talk remain separate test cases.

## Credits

- **[Cutefish developers and contributors](https://github.com/cutefishos)** created the desktop environment, compositor, toolkit, applications, artwork, and upstream packaging. Their work is the foundation of this port. See the [upstream repositories](https://github.com/orgs/cutefishos/repositories) and [pinned source list](versions.lock) for the individual projects.
- **[Ubuntu](https://ubuntu.com/) and [Debian](https://www.debian.org/) contributors** provide the distribution, packaging tools, and libraries used to build and run the desktop.
- **[XDG Desktop Portal contributors](https://github.com/flatpak/xdg-desktop-portal)** provide the portal framework and the public GlobalShortcuts interface used by applications.
- **[Raka Wijaya (@raka-inverse)](https://github.com/raka-inverse)** maintains the Ubuntu port, directs development, runs the builds, and tests the desktop on physical hardware.

### AI assistance

[OpenAI Codex](https://openai.com/codex/) assisted throughout the development of this Ubuntu port, including source analysis, patch development, packaging, GitHub Actions workflows, regression tests, troubleshooting, and documentation. The maintainer makes the integration and release decisions.

This is an independent community project. It is not an official release from Cutefish or Canonical.

## Licensing

See [LICENSE](LICENSE) for this repository's license. Upstream components and third-party dependencies retain their respective licenses and copyright notices.
