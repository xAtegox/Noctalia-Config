#include "theme/external_palettes.h"

#include "core/log.h"
#include "render/core/color.h"
#include "theme/color.h"
#include "theme/contrast.h"
#include "theme/fixed_palette.h"
#include "util/file_utils.h"
#include "util/string_utils.h"

#include <algorithm>
#include <array>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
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

    // Signature of the scanned directories (names + mtimes). Lets a later call
    // notice files added/removed/edited without a config reload or restart.
    std::string& signatureStore() {
      static std::string sig;
      return sig;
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
        // ignore_comments = true, so a scheme can be annotated with // or /* */ notes
        // (the template.json files rely on it). Plain pywal JSON is unaffected.
        root = nlohmann::json::parse(buffer.str(), nullptr, true, true);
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

      // Pywal schemes carry one mode only; which mode a file belongs to is decided by the
      // directory it sits in (dark/ or light/), not by its contents.
      return FixedPaletteMode{.palette = fixed, .terminal = terminal};
    }

    // Which theme mode a scanned directory feeds. pywal ships colorschemes under
    // `colorschemes/dark` and `colorschemes/light`; a directory whose final path
    // component is exactly "dark" or "light" (case-insensitive) feeds only that
    // mode. Anything else feeds both, so a single unsplit folder behaves as before.
    enum class DirMode { Dark, Light, Both };

    DirMode dirModeFor(const std::filesystem::path& dir) {
      const std::string leaf = StringUtils::toLower(dir.filename().string());
      if (leaf == "light") {
        return DirMode::Light;
      }
      if (leaf == "dark") {
        return DirMode::Dark;
      }
      return DirMode::Both;
    }

    // Cheap per-directory signature (path + *.json names + mtimes) used to
    // detect deletions/additions/edits without re-parsing every scheme.
    std::string computeDirSignature() {
      std::string sig;
      for (const std::string& rawDir : dirsStore()) {
        sig += rawDir;
        sig.push_back('\n');
        if (rawDir.empty()) {
          continue;
        }
        const std::filesystem::path dir = FileUtils::expandUserPath(FileUtils::expandEnvVars(rawDir));
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec) || ec) {
          sig += "missing\n";
          continue;
        }
        std::vector<std::string> entries;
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
          std::error_code tec;
          const auto mtime = std::filesystem::last_write_time(entry.path(), tec);
          const auto stamp = tec ? 0LL : static_cast<long long>(mtime.time_since_epoch().count());
          entries.push_back(entry.path().filename().string() + ":" + std::to_string(stamp));
        }
        std::ranges::sort(entries);
        for (const std::string& entry : entries) {
          sig += entry;
          sig.push_back('\n');
        }
      }
      return sig;
    }

    void rebuild() {
      auto& owned = ownedStore();
      auto& combined = combinedStore();
      owned.clear();
      combined.clear();

      std::unordered_set<std::string> builtinNames;
      for (const auto& builtin : builtinPalettes()) {
        builtinNames.insert(std::string(builtin.name));
        combined.push_back(builtin);
      }

      // Collect variants per name across every directory first: a name can come from a
      // dark-only folder, a light-only folder, or both (same file name in each). The two
      // sides are merged into a single BuiltinPalette so a mode flip swaps the variant.
      struct Variants {
        std::optional<FixedPaletteMode> dark;
        std::optional<FixedPaletteMode> light;
      };
      std::map<std::string, Variants> variants;

      for (const std::string& rawDir : dirsStore()) {
        if (rawDir.empty()) {
          continue;
        }
        const std::filesystem::path dir = FileUtils::expandUserPath(FileUtils::expandEnvVars(rawDir));
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec) || ec) {
          continue;
        }

        const DirMode dirMode = dirModeFor(dir);
        const bool wantDark = dirMode != DirMode::Light;
        const bool wantLight = dirMode != DirMode::Dark;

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
          if (name.empty() || builtinNames.contains(name)) {
            continue;
          }
          Variants& slot = variants[name];
          const bool needDark = wantDark && !slot.dark.has_value();
          const bool needLight = wantLight && !slot.light.has_value();
          if (!needDark && !needLight) {
            continue;
          }
          std::optional<FixedPaletteMode> mode = loadPywalScheme(file);
          if (!mode.has_value()) {
            continue;
          }
          if (needDark) {
            slot.dark = *mode;
            ++loaded;
          }
          if (needLight) {
            slot.light = *mode;
            ++loaded;
          }
        }
        if (loaded > 0) {
          kLog.info("loaded {} external palette variant(s) from '{}'", loaded, dir.string());
        }
      }

      // std::map keeps the merge deterministic (name order). A name present on only one
      // side falls back to that side for both modes; a Both-mode folder fills both.
      for (const auto& [name, slot] : variants) {
        if (!slot.dark.has_value() && !slot.light.has_value()) {
          continue;
        }
        owned.push_back(OwnedPalette{.name = name, .palette = BuiltinPalette{}});
        OwnedPalette& entry = owned.back();
        entry.palette.name = entry.name;
        entry.palette.dark = slot.dark.has_value() ? *slot.dark : *slot.light;
        entry.palette.light = slot.light.has_value() ? *slot.light : *slot.dark;
        combined.push_back(entry.palette);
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
    // Rescan when the dir list changed (dirty) or the dirs' contents did
    // (signature), so deleting/adding/editing scheme files takes effect without
    // a restart.
    const std::string signature = computeDirSignature();
    if (dirty() || signature != signatureStore()) {
      rebuild();
      signatureStore() = signature;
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
