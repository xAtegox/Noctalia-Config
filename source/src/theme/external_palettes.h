#pragma once

#include "theme/builtin_palettes.h"

#include <string>
#include <string_view>
#include <vector>

namespace noctalia::theme {

  // Extra "built-in" palettes loaded at runtime from user-configured directories.
  //
  // The directories are expected to contain pywal-style colorscheme JSON files
  // (`special` + `colors.color0..15`). Each file is turned into a BuiltinPalette
  // so it shows up wherever the compiled-in built-ins do. The directories come
  // from `[theme].builtin_palette_dirs` and are pushed in by ConfigService on
  // every (re)load; the scan itself is lazy and cached until the list changes.
  //
  // A directory whose final path component is "dark" or "light" (case-insensitive)
  // feeds only that mode. Two files with the same name in a dark/ and a light/
  // directory are merged into one palette with separate dark/light variants, so a
  // light/dark theme flip swaps them. A name found on only one side is used for
  // both modes. `//` and `/* */` comments are allowed in the JSON.

  // Replaces the scanned directory list. Cheap no-op when the list is unchanged.
  // Main thread only, like the rest of the theme services.
  void setExternalBuiltinPaletteDirs(std::vector<std::string> dirs);

  // Compiled-in built-ins followed by the extra palettes found on disk.
  const std::vector<BuiltinPalette>& allBuiltinPalettes();

  // Like findBuiltinPalette(), but also matches the extra palettes above.
  const BuiltinPalette* findAnyBuiltinPalette(std::string_view name);

} // namespace noctalia::theme
