// SPDX-License-Identifier: GPL-3.0-or-later
// Checks enhancement assets against the asset contract and reports in plain words: used by the
// afu-asset-check tool, the model viewer and the game's log.
#pragma once

#include <string>
#include <vector>

namespace afu::enhance {

struct EnhancementLibrary;

struct CheckLine {
  enum class Level { Info, Warning, Error } level = Level::Info;
  std::string text;
};

struct CheckReport {
  std::vector<CheckLine> lines;
  int errors = 0, warnings = 0;
  void info(const std::string& t) { lines.push_back({CheckLine::Level::Info, t}); }
  void warn(const std::string& t) { lines.push_back({CheckLine::Level::Warning, t}); ++warnings; }
  void error(const std::string& t) { lines.push_back({CheckLine::Level::Error, t}); ++errors; }
  std::string text() const;
};

// variant: "tactical", "cinematic" or empty (no budget checks).
void check_model_file(const std::string& glb, const std::string& variant, CheckReport& r, float expected_length_m = 0);
void check_ship_file(const std::string& ship_json, CheckReport& r);
void check_scene_file(const std::string& scene_json, const EnhancementLibrary* library, CheckReport& r);
void check_enhancements(const std::string& root, CheckReport& r);
// A folder (Enhancements or a ship folder), a .glb/.gltf, a ship.json or a scene .json.
void check_path(const std::string& path, CheckReport& r);

}  // namespace afu::enhance
