// SPDX-License-Identifier: GPL-3.0-or-later
// The enhancement assets folder (Enhancements/ beside openafu.exe) and each ship's ship.json:
// which original model files a ship replaces, its .glb variants (tactical, cinematic), how it is
// fitted to the original's size, its LOD switching and its emission controls.
// Format reference: docs/agent-notes/enhanced-models-asset-contract.md.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "afu/enhance/json.h"
#include "afu/enhance/math.h"

namespace afu::enhance {

// How an emission group glows over time.
struct EmissionControl {
  std::string pattern = "*";     // which groups ("Nacelle_*")
  float strength = 1;            // multiplies the material's emission
  float colour[3] = {1, 1, 1};   // tint
  enum class Kind { Steady, Pulse, Blink, Strobe, Flicker } kind = Kind::Steady;
  float period = 1;              // seconds
  float duty = 0.5f;             // blink / strobe: part of the period that is lit
  float minimum = 0;             // pulse: lowest level (0..1)
  float phase = 0;               // seconds added to the time
  int flashes = 1;               // strobe: flashes per period
  // The level (strength included) at time t seconds.
  float level(double t) const;
};

struct LodRule {
  int lod = 0;
  float max_distance = 0;        // metres (0: no limit)
  float min_screen = 0;          // part of the view's height the ship must cover to use this LOD (0: none)
};

struct ShipVariant {
  std::string file;              // relative to the ship's folder
  std::vector<LodRule> lods;     // in order; the first that fits is used, else the last LOD
  float lod_bias = 1;            // >1 keeps detailed LODs longer
};

struct ShipFit {
  enum class Mode { None, OriginalBounds, OriginalLength } mode = Mode::None;
  float scale = 1;
  Vec3 offset;                   // metres, model space (added after scaling)
  Vec3 rotate_deg;               // yaw, pitch, roll (corrections only)
};

struct ShipConfig {
  std::string folder;            // the ship's folder (absolute or relative to the working directory)
  std::string name, faction, ship_class, registry;
  std::vector<std::string> replaces;   // original model files ("enterprs.3dv"), lower case
  float length_m = 0;
  std::map<std::string, ShipVariant> variants;  // "tactical", "cinematic", ...
  ShipFit fit;
  std::vector<EmissionControl> emission;
  std::map<std::string, std::vector<std::string>> animations;  // "idle" -> animation names
  bool tactical_shadows = false, cinematic_shadows = true;
  float tactical_emission = 1, cinematic_emission = 1;

  // The variant's file path, falling back to the other variant when one is missing (cinematic -> tactical
  // or the reverse); empty if neither exists.
  std::string variant_path(const std::string& variant) const;
  // Emission level of a group at time t (product of every control whose pattern matches; 1 if none).
  float emission_level(const std::string& group, double t, float colour[3]) const;
};

// Reads ship.json. Problems that do not stop the ship from being used go into warnings.
bool read_ship_config(const std::string& path, ShipConfig& out, std::vector<std::string>& warnings, std::string& error);
bool parse_ship_config(const Json& j, const std::string& folder, ShipConfig& out, std::vector<std::string>& warnings,
                       std::string& error);

// The Enhancements folder: every Models/<Ship>/ship.json, and which ship replaces which original model.
struct EnhancementLibrary {
  std::string root;                                   // the Enhancements folder
  std::vector<ShipConfig> ships;
  std::map<std::string, int> by_original;             // "enterprs.3dv" -> index into ships
  std::vector<std::string> messages;                  // one line per problem found while scanning

  // Scans root (missing folder: empty library, no error). Models/mapping.json, when present, can point an
  // original model at a ship folder or at null (keeps the original) and wins over ship.json "replaces".
  void scan(const std::string& enhancements_root);
  const ShipConfig* for_original(const std::string& original_model) const;
  const ShipConfig* by_name(const std::string& name) const;
};

std::string lower(std::string s);

}  // namespace afu::enhance
