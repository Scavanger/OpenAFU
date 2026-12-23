// SPDX-License-Identifier: GPL-3.0-or-later
// afu-lang: makes a language pack from a translated release of the game (assets/languages/README.md).
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "afu/asset_import.h"
#include "afu/dos/game_files.h"
#include "afu/language.h"
#include "afu/program_texts.h"
#include "afu/text_import.h"

namespace fs = std::filesystem;

namespace {

int usage() {
  std::puts("afu-lang import <English game> <translated game> <pack folder> [--lang xx] [--update]\n"
            "    makes a language pack from a translated release of the game\n"
            "<game>: the game's folder, CD drive, or CD image\n"
            "--update: import into an existing pack; its translations stay where the release has none, and its\n"
            "    pictures and subtitles stay as they are");
  return 2;
}

bool collect(const std::string& where, std::vector<afu::GameText>& out, std::vector<std::uint8_t>& program,
             std::shared_ptr<afu::dos::GameFiles>& game) {
  std::string report;
  game = afu::dos::GameFiles::detect(fs::path(where), report);
  if (!game) { std::fprintf(stderr, "%s: %s\n", where.c_str(), report.c_str()); return false; }
  std::printf("%s\n", report.c_str());
  out = afu::collect_game_texts(game->resource_names(), [&](const std::string& n) { return game->resource(n); });
  program = game->program();
  std::printf("  %zu texts\n", out.size());
  if (out.empty()) std::fprintf(stderr, "%s: no texts found\n", where.c_str());
  return !out.empty();
}

bool save(const fs::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary);
  out << text;
  out.close();
  if (!out) std::fprintf(stderr, "cannot write %s\n", path.string().c_str());
  return bool(out);
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> args;
  std::string language;
  bool update = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--lang" && i + 1 < argc) language = argv[++i];
    else if (a == "--update") update = true;
    else if (a.rfind("--", 0) == 0) return usage();
    else args.push_back(a);
  }
  if (args.size() != 4 || args[0] != "import") return usage();

  std::error_code ec;
  const fs::path folder = fs::absolute(fs::path(args[3]) / "", ec).parent_path();
  const std::string id = folder.filename().string();
  if (id.empty() || id == "original" || id.size() > 64 ||
      id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) {
    std::fprintf(stderr, "%s: a pack's folder name has only letters, digits, _ and -, and is not \"original\"\n", id.c_str());
    return 2;
  }
  if (language.empty()) language = id;
  // read what is there first: nothing is written unless all of it is understood
  std::map<std::string, afu::PoFile> before;
  for (const char* name : {"dialogue.po", "interface.po", "actions.po"}) {
    if (!fs::exists(folder / name, ec)) continue;
    if (!update) {
      std::fprintf(stderr, "%s already holds a language pack; nothing was changed (--update imports into it)\n", args[3].c_str());
      return 1;
    }
    std::ifstream in(folder / name, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::string error;
    auto po = in ? afu::parse_po(text, &error) : std::nullopt;
    if (!po) { std::fprintf(stderr, "%s: %s; nothing was changed\n", (folder / name).string().c_str(), error.empty() ? "cannot be read" : error.c_str()); return 1; }
    before[name] = std::move(*po);
  }
  std::vector<afu::GameText> original, translated;
  std::vector<std::uint8_t> program_here, program_there;
  std::shared_ptr<afu::dos::GameFiles> here, there;
  if (!collect(args[1], original, program_here, here) || !collect(args[2], translated, program_there, there)) return 1;
  const afu::ProgramTexts labels = afu::pair_program_texts(program_here, program_there);
  std::printf("%zu labels from the programs, %zu not found\n", labels.original.size(), labels.missing);
  original.insert(original.end(), labels.original.begin(), labels.original.end());
  translated.insert(translated.end(), labels.translated.begin(), labels.translated.end());

  afu::ImportReport report;
  auto files = afu::import_translation(original, translated, language, report);
  std::size_t kept = 0;
  for (auto& [name, po] : files)
    if (const auto it = before.find(name); it != before.end()) kept += afu::keep_translations(po, it->second);
  fs::create_directories(folder, ec);
  for (const auto& [name, po] : files)
    if (!save(folder / name, afu::write_po(po))) return 1;

  std::string summary = std::to_string(report.places) + " places: " + std::to_string(report.translated) + " translated, " +
                        std::to_string(report.same) + " the same in both, " + std::to_string(report.missing) + " without a counterpart, " +
                        std::to_string(report.unsure) + " unsure, " + std::to_string(report.unusable) + " left out; " +
                        std::to_string(report.ambiguous) + " texts translated in several ways\n";
  if (update) summary += std::to_string(kept) + " translations kept from the pack as it was\n";
  const afu::PackAssets assets = afu::import_assets(here->resource_names(), [&](const std::string& n) { return here->resource(n); },
                                                    there->resource_names(), [&](const std::string& n) { return there->resource(n); });
  if (!afu::write_assets(folder, assets.files)) { std::fprintf(stderr, "cannot write the pictures and subtitles\n"); return 1; }
  summary += std::to_string(assets.pictures) + " picture files, " + std::to_string(assets.films) + " film subtitles\n";
  std::string text = summary;
  for (const auto& l : assets.lines) text += l + "\n";
  for (const auto& l : report.lines) text += l + "\n";
  if (!save(folder / "import-report.txt", text)) return 1;
  std::fputs(summary.c_str(), stdout);

  // read it back the way the game does
  afu::language::Pack pack;
  pack.load(folder.parent_path(), id, "original");
  std::printf("%s: the game reads %zu translations, %u rejected\n", id.c_str(), pack.messages.size(), pack.rejected);
  std::puts("The translation belongs to its owners: keep this pack for your own use.");
  return pack.messages.empty() || pack.rejected ? 1 : 0;
}
