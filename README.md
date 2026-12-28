# Noctalia (locally patched)

My Noctalia configuration, plus the local source patch that adds pywal
colorschemes to the built-in palette list.

Umbriel-related config stays in `../umbriel-wm`.

## Repository layout

```text
~/Linux_Config/noctalia-shell/
├── README.md              ← this file
├── Configs/               ← Noctalia config tree (symlinked from $HOME)
├── patches/               ← local patch, re-apply after updating upstream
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

## The local patch — pywal colorschemes in "Built-in"

Normally Noctalia's built-in palettes are compiled in, and the wallpaper
picker's **Built-in** segment only shows those 10. The local patch adds a
config key so it also lists pywal/pywal-16 colorschemes from disk:

```toml
[theme]
# Directories scanned for extra built-in palettes (pywal-style colorscheme JSON).
# ~ and $VARS are expanded. Missing/invalid files are skipped.
builtin_palette_dirs = [
  "/home/atego/Linux_Config/dotfiles/config-wal/.config/wal/colorschemes/dark",
]
```

- The default value (in `source/src/config/config_types.h`) is already that
  path, so it works without a config edit. Add more folders here if wanted
  (e.g. also `.../colorschemes/light`).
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
patch was written against Noctalia `v5.7.0-21` (`8acaa217ab34`).

To bump upstream: clone Noctalia somewhere outside `source/`, check out the
new version, apply the patch, then sync it into `source/` (keeping the local
build dir):

```sh
git clone https://github.com/noctalia-dev/noctalia.git /tmp/noctalia-upstream
cd /tmp/noctalia-upstream
git checkout <commit-or-tag>
git apply ~/Linux_Config/noctalia-shell/patches/noctalia-builtin-pywal-palettes.patch

rsync -a --delete --exclude .git --exclude build-release \
  --exclude compile_commands.json \
  /tmp/noctalia-upstream/ ~/Linux_Config/noctalia-shell/source/
```

Then rebuild and install (see above).

If the patch no longer applies cleanly after an update, the integration
points are listed in the patch header. Edit those spots manually and update
the file in `patches/` to match.
