## Monorepo migration candidate

Edit src/<component> and src/packaging/debian directly. Old patches are retained for reference only, except patches/skia-only.patch. versions.lock records import provenance and pins external Skia. PDFium is fetched separately. Review SOURCE-NOTICES.tsv before publication. See [NOTICE](NOTICE) and [UPSTREAM.md](UPSTREAM.md). Run `python3 scripts/check-notices.py` before builds. This checks integrity only. Use a fresh checkout for each build. The remaining historical instructions refer to the original baseline unless updated below.

# Cutefish Desktop for Ubuntu

An independent community port of [Cutefish Desktop](https://cutefish.org/) for **Ubuntu 26.04 on AMD64**.

This project builds Cutefish from upstream source, adapts it to Ubuntu, and packages the desktop and its applications as Debian packages. The goal is to make Cutefish practical for everyday use on Ubuntu while keeping local changes easy to review as upstream evolves.

## What this port adds

- **Wayland and XWayland integration** — Uses the standard Wayland socket naming convention and adjusts XWayland authentication for compatibility with sandboxed applications.
- **Desktop shortcuts** — Adds keyboard shortcuts for cycling between windows of the same application.
- **Global shortcuts on Wayland** — Lets applications request shortcuts through the XDG Desktop Portal. A native Cutefish dialog lets users review, record, and approve key combinations. The compositor forwards press and release events even when another window has focus.
- **Application integration** — Adapts the desktop session for Snap applications and improves GTK theme integration.
- **Ubuntu packaging** — Builds the desktop, login manager, Plymouth boot theme, toolkit, and bundled applications together. The `cutefish-desktop-ubuntu` metapackage groups the desktop packages for installation.

## R3 desktop changes

Cutefish already provides the Wayland compositor, desktop shell, transparent menu bar, global menus, Control Center, Dock, application grouping, Overview, launcher and native applications. The port keeps Cutefish Terminal and builds on the desktop's existing translucency and blur effects.

### Shell and window management

- **System menu** includes About Computer, recent applications for the current session and Force Quit. Force Quit asks for confirmation and lists eligible native Wayland applications. Protected desktop processes are excluded.
- **Menu bar and Control Center** receive layout and contrast adjustments, along with changes to the volume slider. Dock refinements focus on menus, tooltips and keyboard focus.
- **Window switching** includes changes to switching between applications and cycling through windows of the same application. Check Keyboard Shortcuts for the active bindings.

### Cutefish Search

Press **Super+Space** to open or close Search. The panel runs inside the shell and stays out of the Dock and window switcher. Click outside it or press **Esc** to dismiss it. The existing app launcher remains available separately.

Search for an application, file or settings page, enter a calculation such as `17*3`, or try `weather Metro`. Use the arrow keys to select a result and **Enter** to open it.

Change the binding under **Settings → Keyboard → Keyboard Shortcuts → General → Show Cutefish Search**. Hiding the Search icon under **Settings → Menu Bar** leaves the shortcut active.

### Desktop widgets and Weather

Use **Edit Widgets** to add or remove Clock, Calendar, Weather, Battery, Memory and Storage widgets. Drag a widget to reposition it. The grid aligns tiles on drop and saves their positions across sessions.

Right-click a Weather widget to change its location. Two widgets can show different cities. Open Weather to search for and save cities, review hourly conditions and check the ten-day forecast. Saved locations remain available offline. Refreshing forecast data requires a connection.

Weather data comes from [Open-Meteo](https://open-meteo.com/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Location data comes from [GeoNames](https://www.geonames.org/).

### Files

View options control the path and status bars. In List view, drag a header divider to resize a column. Columns view keeps parent folders visible and supports horizontal scrolling with two fingers or **Shift+wheel**. Gallery has a resizable preview area and prioritizes a quick first preview of large images.

| Action | Behavior |
| --- | --- |
| Enter or keypad Enter | Opens the selected file or folder. Confirms a name while editing. |
| F2 | Renames the selection. |
| Ctrl+Shift+N | Creates a folder, clears the old selection and starts editing the new folder's name. |
| Space | Previews the selected item. |
| Alt+Enter | Opens properties. |
| Type a name | Matches a prefix across consecutive keystrokes. Pause for a second to start over, or repeat a letter to cycle through matches. |
| Ctrl+X | Dims cut items even after the selection changes. Esc cancels the cut. Copying another item or completing the move also clears the dimming. |

### Settings and hardware information

The Displays diagram lets you select the monitor to configure. About Computer summarizes the device and shows the GPU model. **More Info** opens the detailed About page, which lists the graphics device and kernel driver separately.

The source changes are grouped under [compositor](patches/cutefish-compositor/), [Files and desktop widgets](patches/filemanager/) and [Settings and Weather](patches/settings/).

## Build profiles

Both profiles target 64-bit x86 processors.

| Profile | Compiler target | Intended hardware |
| --- | --- | --- |
| Modern | `x86-64-v3` | CPUs supporting the x86-64-v3 instruction set |
| Legacy | Generic `x86-64` | Older CPUs, including Sandy Bridge as a target for testing |

Legacy hardware compatibility still needs verification on physical devices.

## How the build works

1. [versions.lock](versions.lock) records the upstream commit and archive SHA-256 checksum for each source.
2. CI copies local components and Debian packaging. It downloads pinned Skia, applies the Skia-only patch, and retrieves PDFium, Zig and Ghostty separately.
3. [GitHub Actions](https://github.com/raka-inverse/cutefish-desktop-ubuntu/actions) builds and validates the packages. The resulting ZIP includes the DEBs, build information, package list, source lockfile, and checksums.

Review subtree updates against the local changes and record new pins. Editing versions.lock alone does not update imported sources.

## R3 testing

The maintainer reported working suspend and resume, lid handling, graphics after wake, Wi-Fi, Bluetooth, audio, external displays and power management on a Dell Latitude 5300 with an Intel Core i5-8365U and UHD Graphics 620. These observations cover the Modern build on that laptop.

Run the guided checks from the repository root as the logged-in Cutefish user. Save your work before testing and skip any disruptive check that is unsuitable for your session.

```bash
bash tests/cutefish-r3-rc3-test.sh --guided
bash tests/files-rc32.sh
```

The Files test creates a temporary folder under `~/Documents` that you can remove after testing. Review the text reports in `logs/desktop-tests/RC3/` and `logs/desktop-tests/RC3.2/` before sharing them.

## R2 testing snapshot

The Ubuntu 26.04 R2 Modern build produced **22 DEB packages**. The patch series was replayed against fresh source archives for the desktop core, compositor, and portal backend. The [tests](tests/) directory includes checks for shortcut conflicts, permissions, cancellation, rollback, and session cleanup.

On a Dell Latitude 5300 with an Intel Core i5-8365U, the maintainer upgraded the core, compositor, and portal backend from R1 to R2 and tested the Wayland session. A standalone client registered and listed a shortcut through the public portal and received both press and release events. Discord Snap also registered **Toggle Mute** and received both events through the portal.

This testing covered an upgrade on one laptop. A clean installation, OBS Studio integration, and Discord Push to Talk remain separate test cases.

## Credits

- **[Cutefish developers and contributors](https://github.com/cutefishos)** created the desktop environment, compositor, toolkit, applications, artwork, and upstream packaging. Their work is the foundation of this port. See the [upstream repositories](https://github.com/orgs/cutefishos/repositories) and [pinned source list](versions.lock) for the individual projects.
- **[Ubuntu](https://ubuntu.com/) and [Debian](https://www.debian.org/) contributors** provide the distribution, packaging tools, and libraries used to build and run the desktop.
- **[XDG Desktop Portal contributors](https://github.com/flatpak/xdg-desktop-portal)** provide the portal framework and the public GlobalShortcuts interface used by applications.

### AI assistance

[OpenAI Codex](https://openai.com/codex/) assisted throughout the development of this Ubuntu port, including source analysis, patch development, packaging, GitHub Actions workflows, regression tests, troubleshooting, and documentation. The maintainer makes the integration and release decisions.

This is an independent community project. It is not an official release from Cutefish or Canonical.

## Licensing

See [LICENSE](LICENSE) for this repository's license. Upstream components and third-party dependencies retain their respective licenses and copyright notices.

## Post-Installation Setup

> [!IMPORTANT]
> These scripts are intended exclusively for fresh installations of Ubuntu Server 26.04 with Cutefish Desktop installed.
> Do not run them on Ubuntu Desktop, other Linux distributions, production servers, or remote machines.

The scripts provide additional desktop configuration for systems originally installed using Ubuntu Server.

They are standalone utilities and do not require rebuilding Cutefish Desktop.

### Requirements

- Ubuntu Server 26.04 LTS (AMD64)
- Cutefish Desktop installed
- Active internet connection
- Local desktop session
- User with sudo privileges

### Download

```bash
git clone --branch main \
    https://github.com/raka-inverse/cutefish-desktop-ubuntu.git

cd cutefish-desktop-ubuntu
```

Run the following scripts as your regular desktop user. Administrator privileges will be requested when necessary.

### 1. Audio Setup

Configures PipeWire, WirePlumber, ALSA and Bluetooth audio support.

Check the current configuration:

```bash
bash setup/cutefish-audio-r3.sh --check
```

Preview package installation:

```bash
bash setup/cutefish-audio-r3.sh --plan
```

Install missing dependencies and activate audio services:

```bash
bash setup/cutefish-audio-r3.sh --install
```

Log out and log back in, then test audio playback:

```bash
bash setup/cutefish-audio-r3.sh --test
```

### 2. NetworkManager Setup

Configures NetworkManager as the global Netplan renderer for desktop networking.

Check and preview the configuration:

```bash
bash setup/cutefish-network.sh --check
bash setup/cutefish-network.sh --plan
```

Apply the configuration if migration is required:

```bash
bash setup/cutefish-network.sh --apply
```

Restore the previous renderer configuration if necessary:

```bash
bash setup/cutefish-network.sh --rollback
```

> [!WARNING]
> Network migration may temporarily interrupt connectivity.
> Verify Wi-Fi, Ethernet and internet access before confirming changes.
> The script does not automatically disable systemd-networkd.

### 3. Boot Optimization

Checks startup performance and identifies unnecessary network wait services.

```bash
bash setup/cutefish-boot.sh --check
bash setup/cutefish-boot.sh --plan
```

Apply reviewed changes:

```bash
bash setup/cutefish-boot.sh --apply
```

Optional optimization for systems that do not use iSCSI:

```bash
bash setup/cutefish-boot.sh --plan --include-iscsi
bash setup/cutefish-boot.sh --apply --include-iscsi
```

Restore previously enabled services:

```bash
bash setup/cutefish-boot.sh --rollback
```

> [!WARNING]
> Do not disable iSCSI services on systems that depend on network storage.
> NetworkManager-wait-online is intentionally preserved.
> Additional manual configuration may be required if systemd-networkd remains enabled.

### 4. Reboot

After completing the required configuration, save your work and reboot.

```bash
sudo reboot
```

### Script Overview

| Script | Purpose | Rollback |
|---|---|---|
| cutefish-audio-r3.sh | Audio services and dependencies | Manual |
| cutefish-network.sh | Netplan and NetworkManager migration | Supported |
| cutefish-boot.sh | Startup optimization | Supported |

### Validation Status

| Component | Status |
|---|---|
| Audio installation and playback | Verified on Dell Latitude 5300 |
| Audio persistence after reboot | Verified |
| Network configuration detection | Verified |
| Boot configuration detection | Verified |
| Fresh installation migration | Pending |
| Bluetooth headset playback | Pending |

These scripts are under active development. Review the proposed changes before applying them.


## GTK integration and optional Firefox Global Menu

The desktop metapackage installs `xdg-desktop-portal-gtk`. Cutefish prefers GTK
for Settings so applications can read the desktop window button layout.
FileChooser, AppChooser, Inhibit, ScreenCast and GlobalShortcuts stay on Cutefish.
A per-user portal configuration can override the packaged defaults.

### Firefox on Wayland (optional)

Skip this section if you do not use Firefox. The metapackage does not install Firefox.
To show Firefox menus in the Cutefish top panel, open `about:config` in Firefox.
Record the original values and set both existing preferences to `true`.

- `widget.gtk.global-menu.enabled`
- `widget.gtk.global-menu.wayland.enabled`

If either preference is missing, skip this step. Quit Firefox completely and
reopen it. Focus a browser window and check for File, Edit and View in the
top panel. To undo the change, restore the original values and restart Firefox.
