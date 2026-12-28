# Noctalia (locally patched) — source + configs

Everything Noctalia-related lives here now (Umbriel stays in
`../umbriel`).

```
~/Linux_Config/noctalia/
├── README.md              ← this file
├── source/                ← the Noctalia git checkout (patched, built from here)
├── Configs/               ← the Noctalia config tree (was Configs/noctalia)
└── patches/               ← the local patch, for re-applying after an update
```

## Symlinks that point here

These live in `$HOME` and resolve into `Configs/`:

| Symlink | Points at |
|---|---|
| `~/.config/noctalia` | `~/Linux_Config/noctalia/Configs/.config/noctalia` |
| `~/.local/state/noctalia/settings.toml` | `~/Linux_Config/noctalia/Configs/.local/state/noctalia/settings.toml` |

To recreate them:

```sh
ln -sfn ~/Linux_Config/noctalia/Configs/.config/noctalia ~/.config/noctalia
ln -sfn ~/Linux_Config/noctalia/Configs/.local/state/noctalia/settings.toml \
        ~/.local/state/noctalia/settings.toml
```

## The local patch — pywal colorschemes in the "Built-in" list

Normally Noctalia's built-in palettes are compiled in and the wallpaper
picker's **Built-in** segment only shows those 10. This build adds an extra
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
  path, so it works with no config edit. Edit it here to add more folders
  (e.g. also `.../colorschemes/light`).
- Each `*.json` becomes a palette named after the file (e.g. `doom-one.json`
  → **doom-one**), shown next to the compiled built-ins everywhere built-ins
  appear: the wallpaper picker, **Settings → Appearance**, and the setup
  wizard.
- The pywal scheme only carries terminal colours, so Noctalia's role colours
  are derived from it: background → surface, foreground → on-surface,
  blue/green/cyan → primary/secondary/tertiary, red → error, and the 16 ANSI
  colours feed the terminal palette. Files that collide with a compiled
  built-in name are skipped.
- Pick one under **Palette Source: Built-in** — it applies and persists like
  any other built-in palette (`noctalia msg color-scheme-set builtin <name>`).

## Build & install

Only needed after changing `source/`.

```sh
cd ~/Linux_Config/noctalia/source

# Configure once (release build, no tests). Re-run with --reconfigure after
# a source update.
meson setup build-release --buildtype=release -Dcpp_std=c++23 -Dtests=auto \
      --prefix=/usr/local

# Build (this is the slow part; takes a few minutes).
ninja -C build-release noctalia noctalia-pam-helper

# Install over the current build.
sudo meson install --no-rebuild -C build-release
```

`just build release` / `just install release` do the same thing if you prefer
(they set `-Db_lto=true`, which builds slower but a bit faster to run).

Then restart the shell (log out/in, or restart the session) so
`/usr/local/bin/noctalia` is the new binary. Check it with:

```sh
noctalia --version
```

Prerequisites are in `source/BUILDING.md` (Arch: `meson ninja gcc just
wayland wayland-protocols libglvnd freetype2 fontconfig cairo pango harfbuzz
libxkbcommon glib2 libsecret libsodium sdbus-cpp libpipewire wireplumber polkit
pam curl libwebp libjxl libsndfile librsvg libqalculate libxml2 md4c
tomlplusplus libical nlohmann-json stb jemalloc`).

## Updating from upstream

`source/` is a normal git checkout (currently at `8acaa217ab34`, i.e.
`v5.7.0-21`). This checkout has local edits, so `git pull` may conflict.

```sh
cd ~/Linux_Config/noctalia/source
git fetch origin
git reset --hard origin/main          # drop local edits (re-apply patch below)
git apply ../patches/noctalia-builtin-pywal-palettes.patch
# then rebuild + install (see above)
```

If the patch does not apply cleanly after an update, the two integration
points are the ones listed in the patch header; rebuild straight from the
edited tree instead.
