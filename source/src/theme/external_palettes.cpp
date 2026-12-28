#include "theme/external_palettes.h"

#include "core/log.h"
#include "render/core/color.h"
#include "theme/color.h"
#include "theme/contrast.h"
#include "theme/fixed_palette.h"
#include "util/file_utils.h"

#include <algorithm>
#include <array>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace noctalia::theme {

  namespace {

    constexpr auto kLog = Logger("theme");

    // Owns the palette name so the BuiltinPalette's string_view into it stays valid.
    // Stored in a deque so growing the collection never moves an existing entry.
    struct OwnedPalette {
      std::string name;
      BuiltinPalette palette;
    };

    std::deque<OwnedPalette>& ownedStore() {
      static std::deque<OwnedPalette> store;
      return store;
    }

    std::vector<BuiltinPalette>& combinedStore() {
      static std::vector<BuiltinPalette> store;
      return store;
    }

    std::vector<std::string>& dirsStore() {
      static std::vector<std::string> dirs;
      return dirs;
    }

    bool& dirty() {
      static bool value = true;
      return value;
    }

    std::optional<Color> readHexField(const nlohmann::json& obj, std::string_view key) {
      if (!obj.is_object()) {
        return std::nullopt;
      }
      const auto it = obj.find(std::string(key));
      if (it == obj.end() || !it->is_string()) {
        return std::nullopt;
      }
      try {
        return Color::fromHex(it->get<std::string>());
      } catch (const std::exception&) {
        return std::nullopt;
      }
    }

    ::Color toGlobal(const Color& color) { return hex(color.toHex()); }

    // Black or white, whichever reads better on `background`.
    ::Color readableOn(const Color& background) { return isDark(background) ? hex("#ffffff") : hex("#000000"); }

    // Reads one pywal colorscheme. Returns nullopt when the file is not a usable scheme.
    std::optional<FixedPaletteMode> loadPywalScheme(const std::filesystem::path& path) {
      std::ifstream in(path);
      if (!in) {
        return std::nullopt;
      }

      nlohmann::json root;
      try {
        std::stringstream buffer;
        buffer << in.rdbuf();
        root = nlohmann::json::parse(buffer.str());
      } catch (const std::exception&) {
        return std::nullopt;
      }
      if (!root.is_object()) {
        return std::nullopt;
      }

      const nlohmann::json& colors = root.contains("colors") && root["colors"].is_object() ? root["colors"] : root;
      const nlohmann::json& special = root.contains("special") && root["special"].is_object() ? root["special"] : root;

      // color0..color7 are the normal ANSI row, color8..color15 the bright row; a scheme that
      // omits the bright row reuses the normal one. Missing entries make the scheme unusable.
      std::array<Color, 16> palette{};
      for (int i = 0; i < 8; ++i) {
        const auto normal = readHexField(colors, "color" + std::to_string(i));
        if (!normal.has_value()) {
          return std::nullopt;
        }
        palette[static_cast<std::size_t>(i)] = *normal;
        const auto bright = readHexField(colors, "color" + std::to_string(i + 8));
        palette[static_cast<std::size_t>(i + 8)] = bright.value_or(*normal);
      }

      const Color background = readHexField(special, "background").value_or(palette[0]);
      const Color foreground = readHexField(special, "foreground").value_or(palette[7]);
      const Color cursor = readHexField(special, "cursor").value_or(palette[4]);

      const Color& black = palette[0];
      const Color& red = palette[1];
      const Color& green = palette[2];
      const Color& blue = palette[4];
      const Color& magenta = palette[5];
      const Color& cyan = palette[6];
      const Color& white = palette[7];

      FixedPalette fixed{
          .primary = toGlobal(blue),
          .onPrimary = readableOn(blue),
          .secondary = toGlobal(green),
          .onSecondary = readableOn(green),
          .tertiary = toGlobal(cyan),
          .onTertiary = readableOn(cyan),
          .error = toGlobal(red),
          .onError = readableOn(red),
          .surface = toGlobal(background),
          .onSurface = toGlobal(foreground),
          .surfaceContainer = toGlobal(black),
          .onSurfaceVariant = toGlobal(white),
          .outlineVariant = toGlobal(palette[8]),
          .hover = toGlobal(cyan),
          .onHover = readableOn(cyan),
      };

      const auto ansiRow = [&palette](int offset) {
        return TerminalAnsiColors{
            .black = toGlobal(palette[static_cast<std::size_t>(offset + 0)]),
            .red = toGlobal(palette[static_cast<std::size_t>(offset + 1)]),
            .green = toGlobal(palette[static_cast<std::size_t>(offset + 2)]),
            .yellow = toGlobal(palette[static_cast<std::size_t>(offset + 3)]),
            .blue = toGlobal(palette[static_cast<std::size_t>(offset + 4)]),
            .magenta = toGlobal(palette[static_cast<std::size_t>(offset + 5)]),
            .cyan = toGlobal(palette[static_cast<std::size_t>(offset + 6)]),
            .white = toGlobal(palette[static_cast<std::size_t>(offset + 7)]),
        };
      };

      TerminalPalette terminal{
          .normal = ansiRow(0),
          .bright = ansiRow(8),
          .foreground = toGlobal(foreground),
          .background = toGlobal(background),
          .selectionFg = readableOn(magenta),
          .selectionBg = toGlobal(magenta),
          .cursorText = toGlobal(background),
          .cursor = toGlobal(cursor),
      };

      // Pywal schemes carry one mode only (the folder decides whether it is dark or light);
      // apply the same palette in both so the scheme looks identical whatever the theme mode is.
      return FixedPaletteMode{.palette = fixed, .terminal = terminal};
    }

    void rebuild() {
      auto& owned = ownedStore();
      auto& combined = combinedStore();
      owned.clear();
      combined.clear();

      std::unordered_set<std::string> seen;
      for (const auto& builtin : builtinPalettes()) {
        seen.insert(std::string(builtin.name));
        combined.push_back(builtin);
      }

      for (const std::string& rawDir : dirsStore()) {
        if (rawDir.empty()) {
          continue;
        }
        const std::filesystem::path dir = FileUtils::expandUserPath(FileUtils::expandEnvVars(rawDir));
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec) || ec) {
          continue;
        }

        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
          if (ec) {
            break;
          }
          if (!entry.is_regular_file(ec) || ec) {
            continue;
          }
          if (entry.path().extension() != ".json") {
            continue;
          }
          files.push_back(entry.path());
        }
        std::ranges::sort(files);

        std::size_t loaded = 0;
        for (const auto& file : files) {
          std::string name = file.stem().string();
          if (name.empty() || seen.contains(name)) {
            continue;
          }
          std::optional<FixedPaletteMode> mode = loadPywalScheme(file);
          if (!mode.has_value()) {
            continue;
          }
          owned.push_back(OwnedPalette{.name = std::move(name), .palette = BuiltinPalette{}});
          OwnedPalette& entry = owned.back();
          entry.palette.name = entry.name;
          entry.palette.dark = *mode;
          entry.palette.light = *mode;
          seen.insert(entry.name);
          combined.push_back(entry.palette);
          ++loaded;
        }
        kLog.info("loaded {} external palette(s) from '{}'", loaded, dir.string());
      }
    }

  } // namespace

  void setExternalBuiltinPaletteDirs(std::vector<std::string> dirs) {
    if (dirs == dirsStore()) {
      return;
    }
    dirsStore() = std::move(dirs);
    dirty() = true;
  }

  const std::vector<BuiltinPalette>& allBuiltinPalettes() {
    if (dirty()) {
      rebuild();
      dirty() = false;
    }
    return combinedStore();
  }

  const BuiltinPalette* findAnyBuiltinPalette(std::string_view name) {
    for (const auto& palette : allBuiltinPalettes()) {
      if (palette.name == name) {
        return &palette;
      }
    }
    return nullptr;
  }

} // namespace noctalia::theme
