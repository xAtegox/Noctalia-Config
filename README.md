# Noctalia (locally patched)

My Noctalia configuration, plus the local source patches that add pywal
colorschemes to the built-in palette list (with dark/light scheme folders) and
per-wallpaper palette memory.

Umbriel-related config stays in `../umbriel-wm`.

## Repository layout

```text
~/Linux_Config/noctalia-shell/
├── README.md              ← this file
├── Configs/               ← Noctalia config tree (symlinked from $HOME)
├── patches/               ← local patches, re-apply after updating upstream
└── source/                ← patched Noctalia source (included, build output ignored)
```

## What is tracked vs. local-only

| Tracked in this repo | Ignored / kept local (per machine) |
|---|---|
| `Configs/.config/noctalia/` (`config.toml`, templates, palettes) | `Configs/.local/state/noctalia/*.bak-*` and `*.log` |
| `Configs/.local/state/noctalia/settings.toml` | `source/build-release/` and other build output |
| `source/` (patched upstream source) | `*.bak*`, editors, OS junk |
| `patches/`, `README.md`, `.gitignore` | |

So a fresh clone has the settings, palettes, and patched source needed to
reproduce the setup. Only backups, logs, and compiled build artifacts stay
local and are not overwritten by `git pull`.

## Symlinks

These live in `$HOME` and resolve into `Configs/`:

| Symlink | Points at |
|---|---|
| `~/.config/noctalia` | `~/Linux_Config/noctalia-shell/Configs/.config/noctalia` |
| `~/.local/state/noctalia/settings.toml` | `~/Linux_Config/noctalia-shell/Configs/.local/state/noctalia/settings.toml` |

To recreate them:

```sh
ln -sfn ~/Linux_Config/noctalia-shell/Configs/.config/noctalia ~/.config/noctalia
ln -sfn ~/Linux_Config/noctalia-shell/Configs/.local/state/noctalia/settings.toml \
        ~/.local/state/noctalia/settings.toml
```

If `~/.config/noctalia` already exists as a real directory (not a symlink),
move or back it up first.

## Local patch 1 — pywal colorschemes in "Built-in"

Normally Noctalia's built-in palettes are compiled in, and the wallpaper
picker's **Built-in** segment only shows those 10. The local patch adds a
config key so it also lists pywal/pywal-16 colorschemes from disk:

```toml
[theme]
# Directories scanned for extra built-in palettes (pywal-style colorscheme JSON).
# ~ and $VARS are expanded. Missing/invalid files are skipped.
builtin_palette_dirs = [
  "/home/atego/Linux_Config/dotfiles/config-wal/.config/wal/colorschemes/dark",
  "/home/atego/Linux_Config/dotfiles/config-wal/.config/wal/colorschemes/light",
]
```

- The default value (in `source/src/config/config_types.h`) already lists both
  paths, so it works without a config edit. Add more folders here if wanted.
- Each `*.json` becomes a palette named after the file (for example
  `doom-one.json` → **doom-one**). It appears everywhere built-ins do: the
  wallpaper picker, **Settings → Appearance**, and the setup wizard.
- Pywal schemes only carry terminal colours, so Noctalia role colours are
  derived from them: background → surface, foreground → on-surface,
  blue/green/cyan → primary/secondary/tertiary, red → error, and the 16 ANSI
  colours feed the terminal palette.
- Files whose names collide with a compiled built-in are skipped.
- Select one under **Palette Source: Built-in**. It applies and persists like
  any built-in palette (`noctalia msg color-scheme-set builtin <name>`).
- The `dark`/`light` split is handled by patch 3 (same-named files merge into
  one palette with a variant per mode).

## Local patch 2 — per-wallpaper palette memory

Upstream only stores a palette preset per wallpaper for starred **favorites**,
and only when the image is starred. This patch remembers the palette used with
*every* wallpaper, so switching back to an image restores its colors without
re-picking them.

- Selecting a wallpaper, then changing the **Theme** / **Colors** row (mode,
  palette source, palette), records that preset for the image.
- Presets are remembered **per mode**: a wallpaper can use a different palette in
  dark and light. Picking a palette records it for the current mode; selecting the
  image again applies that mode's preset; and flipping dark/light on the current
  wallpaper applies the new mode's remembered **custom** palette (other sources
  regenerate or carry their own dark/light variant).
- Selecting the image again re-applies it — from the grid, the shuffle/rotation
  automation, or IPC.
- A starred favorite always wins over the remembered preset.
- Presets live under `[[wallpaper.theme_memory]]` in `settings.toml` (same keys
  as a `[[wallpaper.favorite]]`, plus `theme_mode`, always written with absolute
  paths). Multiple entries per wallpaper carry the per-mode presets. They are
  app-managed; edit them by using the panel.
- Off switch:

```toml
[wallpaper]
# Remember the palette used with each wallpaper and restore it on re-selection.
remember_theme = true
```

  When `false`, stored presets are ignored and no new ones are written (they are
  not deleted, so turning it back on restores them).

This patch is applied **after** patch 1 (they touch some of the same files).

## Local patch 3 — pywal dark/light schemes

Extends patch 1 so the pywal schemes can be split into dark and light folders
and follow **Theme Mode**. The `colorschemes/dark` and `colorschemes/light`
folders are both scanned by default.

- A directory whose final path component is exactly `dark` or `light`
  (case-insensitive) feeds only that mode. Files with the same name in a dark
  and a light folder are merged into one built-in palette with separate dark and
  light variants, so flipping light/dark swaps to the other file.
- A name present on only one side is used for both modes (no missing variant).
- Noctalia tolerates `//` and `/* */` comments in the scheme JSON, so Noctalia-only
  schemes can be annotated. The `wal` CLI does **not** (strict JSON), so keep
  schemes you also feed to `wal --theme` comment-free.
- Because `surface_container` comes from `black` and `on_surface_variant` from
  `white`, a **light** scheme must set those two to a light container and a dark
  muted-text color respectively.
- Valid-JSON scaffolds live at `.../colorschemes/dark/template.json` and
  `.../colorschemes/light/template.json` (same file name → one **template**
  palette); `.../colorschemes/TEMPLATE.md` explains where each color is used.
- Terminals and other `wal`-driven apps read `wal`, not Noctalia. The local
  setup pushes the active scheme into `wal` via
  `~/.config/scripts/system/noctalia-pywal-scheme-sync`, hooked on
  `colors_changed` / `theme_mode_changed` / `started` in
  `Configs/.config/noctalia/config.toml`, so they follow the scheme and its
  light/dark variant too.
- See `docs/user/theming/palette.mdx` for the full role mapping.

## Build & install

Only needed after changing `source/`.

```sh
cd ~/Linux_Config/noctalia-shell/source

# Configure once (release build, no tests). Re-run with --reconfigure after
# a source update.
meson setup build-release --buildtype=release -Dcpp_std=c++23 -Dtests=auto \
      --prefix=/usr/local

# Build (slow, a few minutes).
ninja -C build-release noctalia noctalia-pam-helper

# Install over the current build.
sudo meson install --no-rebuild -C build-release
```

`just build release` / `just install release` do the same, but with
`-Db_lto=true` (slower build, slightly faster runtime).

Log out and back in (or restart the session) so `/usr/local/bin/noctalia`
uses the new binary. Verify with:

```sh
noctalia --version
```

Prerequisites are in `source/BUILDING.md`. On Arch:

```sh
sudo pacman -S --needed meson ninja gcc just wayland wayland-protocols \
  libglvnd freetype2 fontconfig cairo pango harfbuzz libxkbcommon glib2 \
  libsecret libsodium sdbus-cpp libpipewire wireplumber polkit pam curl \
  libwebp libjxl libsndfile librsvg libqalculate libxml2 md4c tomlplusplus \
  libical nlohmann-json stb jemalloc
```

## On a new PC

Just clone this repo and create the symlinks (above). `source/` already
contains the patched Noctalia source, and `settings.toml` + the palettes are
tracked too. Build and install as described above.

`Configs/.local/state/noctalia/settings.toml` is tracked so it can be
restored; Noctalia will still update it as you use the desktop. If you want
to keep machine-local changes out of git, run `git update-index
--skip-worktree Configs/.local/state/noctalia/settings.toml` after cloning.

## Updating from upstream

`source/` is a vendored snapshot (patched), not a nested git checkout. The
patches were written against Noctalia `v5.7.0-21` (`8acaa217ab34`).

To bump upstream: clone Noctalia somewhere outside `source/`, check out the
new version, apply the patches **in order** (patches 2 and 3 build on the
pywal patch), then sync it into `source/` (keeping the local build dir):

```sh
git clone https://github.com/noctalia-dev/noctalia.git /tmp/noctalia-upstream
cd /tmp/noctalia-upstream
git checkout <commit-or-tag>
git apply ~/Linux_Config/noctalia-shell/patches/noctalia-builtin-pywal-palettes.patch
git apply ~/Linux_Config/noctalia-shell/patches/noctalia-wallpaper-theme-memory.patch
git apply ~/Linux_Config/noctalia-shell/patches/noctalia-pywal-light-dark.patch

rsync -a --delete --exclude .git --exclude build-release \
  --exclude compile_commands.json \
  /tmp/noctalia-upstream/ ~/Linux_Config/noctalia-shell/source/
```

Then rebuild and install (see above).

If a patch no longer applies cleanly after an update, the integration points
are listed in the patch header. Edit those spots manually and update the file
in `patches/` to match.
