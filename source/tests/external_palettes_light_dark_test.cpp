#include "render/core/color.h"
#include "tests/test_check.h"
#include "theme/external_palettes.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unistd.h>
#include <vector>

namespace {

  using noctalia::theme::allBuiltinPalettes;
  using noctalia::theme::findAnyBuiltinPalette;
  using noctalia::theme::setExternalBuiltinPaletteDirs;

  class TempDir {
  public:
    TempDir() {
      std::string pattern = (std::filesystem::temp_directory_path() / "noctalia-external-palettes-XXXXXX").string();
      std::array<char, 4096> buffer{};
      TEST_CHECK(pattern.size() < buffer.size());
      std::ranges::copy(pattern, buffer.begin());
      const char* result = ::mkdtemp(buffer.data());
      TEST_CHECK(result != nullptr);
      m_path = result;
      std::filesystem::create_directories(m_path / "dark");
      std::filesystem::create_directories(m_path / "light");
    }

    ~TempDir() {
      std::error_code ec;
      std::filesystem::remove_all(m_path, ec);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const std::filesystem::path& path() const { return m_path; }

  private:
    std::filesystem::path m_path;
  };

  // A minimal pywal scheme whose color4 (blue -> Noctalia primary) is `blue`.
  std::string scheme(std::string_view blue, std::string_view extra = "") {
    std::string out = "{\n";
    out += extra;
    out += "  \"special\": {\"background\": \"#101010\", \"foreground\": \"#e0e0e0\", \"cursor\": \"#00ffff\"},\n";
    out += "  \"colors\": {\n";
    out += "    \"color0\": \"#000000\", \"color1\": \"#ff0000\", \"color2\": \"#00ff00\", \"color3\": \"#ffff00\",\n";
    out += "    \"color4\": \"" + std::string(blue) + "\", \"color5\": \"#ff00ff\", \"color6\": \"#00ffff\", \"color7\": \"#ffffff\",\n";
    out += "    \"color8\": \"#808080\", \"color9\": \"#ff8080\", \"color10\": \"#80ff80\", \"color11\": \"#ffff80\",\n";
    out += "    \"color12\": \"#8080ff\", \"color13\": \"#ff80ff\", \"color14\": \"#80ffff\", \"color15\": \"#f8f8f8\"\n";
    out += "  }\n}\n";
    return out;
  }

  void write(const std::filesystem::path& path, std::string_view content) {
    std::ofstream out(path);
    TEST_CHECK(out.good());
    out << content;
  }

  ::Color primaryOf(const noctalia::theme::BuiltinPalette& palette, bool light) {
    return light ? palette.light.palette.primary : palette.dark.palette.primary;
  }

} // namespace

int main() {
  TempDir dir;

  // Same file name in dark/ and light/: merged into one palette with two variants.
  write(dir.path() / "dark" / "same.json", scheme("#1111ff"));
  write(dir.path() / "light" / "same.json", scheme("#2222ee"));
  // Only one side present: the missing side falls back to the other.
  write(dir.path() / "dark" / "darkonly.json", scheme("#3333dd"));
  write(dir.path() / "light" / "lightonly.json", scheme("#4444cc"));
  // Comments must not stop a scheme from loading.
  write(
      dir.path() / "dark" / "commented.json", scheme("#5555bb", "  // leading line comment\n  /* block comment */\n")
  );

  setExternalBuiltinPaletteDirs({(dir.path() / "dark").string(), (dir.path() / "light").string()});

  const auto* same = findAnyBuiltinPalette("same");
  TEST_CHECK(same != nullptr);
  if (same != nullptr) {
    TEST_CHECK(primaryOf(*same, /*light=*/false) == hex("#1111ff"));
    TEST_CHECK(primaryOf(*same, /*light=*/true) == hex("#2222ee"));
  }

  const auto* darkOnly = findAnyBuiltinPalette("darkonly");
  TEST_CHECK(darkOnly != nullptr);
  if (darkOnly != nullptr) {
    TEST_CHECK(primaryOf(*darkOnly, false) == hex("#3333dd"));
    TEST_CHECK(primaryOf(*darkOnly, true) == hex("#3333dd")); // light falls back to dark
  }

  const auto* lightOnly = findAnyBuiltinPalette("lightonly");
  TEST_CHECK(lightOnly != nullptr);
  if (lightOnly != nullptr) {
    TEST_CHECK(primaryOf(*lightOnly, true) == hex("#4444cc"));
    TEST_CHECK(primaryOf(*lightOnly, false) == hex("#4444cc")); // dark falls back to light
  }

  TEST_CHECK(findAnyBuiltinPalette("commented") != nullptr);

  // A scheme removed from disk disappears on the next scan, without the
  // directory list changing (the dir signature changes).
  std::filesystem::remove(dir.path() / "dark" / "darkonly.json");
  TEST_CHECK(findAnyBuiltinPalette("darkonly") == nullptr);
  TEST_CHECK(findAnyBuiltinPalette("same") != nullptr); // others unaffected

  // The compiled-in built-ins are still present and come first.
  TEST_CHECK(!allBuiltinPalettes().empty());
  TEST_CHECK(allBuiltinPalettes().front().name == "Ayu");
  TEST_CHECK(findAnyBuiltinPalette("Noctalia") != nullptr);
}
