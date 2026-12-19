// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/enhance/ship_config.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>

#include "afu/enhance/model_asset.h"

namespace afu::enhance {

namespace fs = std::filesystem;

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

namespace {

std::string join(const std::string& folder, const std::string& file) {
  if (folder.empty()) return file;
  const char last = folder.back();
  return folder + ((last == '/' || last == '\\') ? "" : "/") + file;
}

bool exists(const std::string& p) {
  std::error_code ec;
  return fs::is_regular_file(utf8_path(p), ec);
}

std::string to_utf8(const fs::path& p) {
  const std::u8string u = p.u8string();
  return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

}  // namespace

float EmissionControl::level(double t) const {
  constexpr double kTwoPi = 6.283185307179586;
  const double p = period > 1e-4f ? period : 1.0;
  double ph = std::fmod(t + phase, p) / p;
  if (ph < 0) ph += 1;
  double v = 1;
  switch (kind) {
    case Kind::Steady: v = 1; break;
    case Kind::Pulse: v = minimum + (1 - minimum) * (0.5 + 0.5 * std::sin(kTwoPi * ph)); break;
    case Kind::Blink: v = ph < duty ? 1 : 0; break;
    case Kind::Strobe: {
      // n short flashes at the start of the period, each `duty` of the period long with an equal gap
      v = 0;
      for (int k = 0; k < std::max(1, flashes); ++k) {
        const double start = k * duty * 2;
        if (ph >= start && ph < start + duty) v = 1;
      }
      break;
    }
    case Kind::Flicker: {
      // repeatable noise from the time (no random state, so scrubbing gives the same picture)
      const double x = std::floor((t + phase) * 30.0);
      const double n = std::fmod(std::sin(x * 12.9898) * 43758.5453, 1.0);
      v = minimum + (1 - minimum) * std::fabs(n);
      break;
    }
  }
  return float(v) * strength;
}

std::string ShipConfig::variant_path(const std::string& variant) const {
  auto file_of = [&](const std::string& name) -> std::string {
    const auto it = variants.find(name);
    if (it == variants.end() || it->second.file.empty()) return {};
    const std::string p = join(folder, it->second.file);
    return exists(p) ? p : std::string();
  };
  std::string p = file_of(variant);
  if (p.empty()) p = file_of(variant == "cinematic" ? "tactical" : "cinematic");
  return p;
}

float ShipConfig::emission_level(const std::string& group, double t, float colour[3]) const {
  float level = 1;
  if (colour) colour[0] = colour[1] = colour[2] = 1;
  for (const EmissionControl& c : emission)
    if (name_matches(c.pattern, group)) {
      level *= c.level(t);
      if (colour)
        for (int k = 0; k < 3; ++k) colour[k] *= c.colour[k];
    }
  return level;
}

bool parse_ship_config(const Json& j, const std::string& folder, ShipConfig& out, std::vector<std::string>& warnings,
                       std::string& error) {
  out = ShipConfig{};
  out.folder = folder;
  if (!j.is_object()) { error = "ship.json must be an object { ... }"; return false; }
  if (j.str("format") != "openafu-ship")
    warnings.push_back("\"format\" should be \"openafu-ship\"");
  if (j.num("version", 1) > 1) warnings.push_back("written for a newer OpenAFU (version " + std::to_string(int(j.num("version", 1))) + "); unknown parts are ignored");
  out.name = j.str("name");
  if (out.name.empty()) {
    out.name = fs::path(utf8_path(folder)).filename().string();
    warnings.push_back("no \"name\": using the folder's name, " + out.name);
  }
  out.faction = j.str("faction");
  out.ship_class = j.str("class");
  out.registry = j.str("registry");
  out.length_m = float(j.num("length_m", 0));
  const Json& rep = j["replaces"];
  if (rep.is_string()) out.replaces.push_back(lower(rep.as_string()));
  for (const Json& r : rep.items())
    if (r.is_string()) out.replaces.push_back(lower(r.as_string()));

  const Json& vars = j["variants"];
  if (!vars.is_object() || vars.size() == 0) { error = "\"variants\" must name at least one model file, e.g. \"tactical\": {\"file\": \"tactical.glb\"}"; return false; }
  for (const auto& [name, v] : vars.members()) {
    ShipVariant sv;
    if (v.is_string()) sv.file = v.as_string();
    else {
      sv.file = v.str("file");
      sv.lod_bias = float(v.num("lod_bias", 1));
      for (const Json& l : v["lods"].items()) {
        LodRule r;
        r.lod = int(l.num("lod", double(sv.lods.size())));
        r.max_distance = float(l.num("max_distance", 0));
        r.min_screen = float(l.num("min_screen", 0));
        sv.lods.push_back(r);
      }
    }
    if (sv.file.empty()) { warnings.push_back("variant \"" + name + "\" has no \"file\""); continue; }
    if (!exists(join(folder, sv.file))) warnings.push_back("variant \"" + name + "\": " + sv.file + " is not in the ship's folder");
    if (name != "tactical" && name != "cinematic") warnings.push_back("variant \"" + name + "\" is not used by the engine yet (tactical, cinematic)");
    out.variants[name] = sv;
  }
  if (out.variants.empty()) { error = "no usable variant"; return false; }

  const Json& fit = j["fit"];
  if (fit.is_object()) {
    const std::string mode = fit.str("mode", "none");
    out.fit.mode = mode == "original_bounds" ? ShipFit::Mode::OriginalBounds : mode == "original_length" ? ShipFit::Mode::OriginalLength : ShipFit::Mode::None;
    if (mode != "none" && mode != "original_bounds" && mode != "original_length") warnings.push_back("fit mode \"" + mode + "\" unknown (none, original_bounds, original_length)");
    out.fit.scale = float(fit.num("scale", 1));
    float v[3];
    if (fit.vec("offset", v, 3)) out.fit.offset = {v[0], v[1], v[2]};
    if (fit.vec("rotate_deg", v, 3)) out.fit.rotate_deg = {v[0], v[1], v[2]};
  }

  const Json& em = j["emission"];
  for (const auto& [pattern, e] : em.members()) {
    EmissionControl c;
    c.pattern = pattern;
    if (e.is_number()) c.strength = float(e.as_number());
    else if (e.is_object()) {
      c.strength = float(e.num("strength", 1));
      e.vec("colour", c.colour, 3) || e.vec("color", c.colour, 3);
      const std::string k = e.str("pattern", "steady");
      c.kind = k == "pulse" ? EmissionControl::Kind::Pulse : k == "blink" ? EmissionControl::Kind::Blink
             : k == "strobe" ? EmissionControl::Kind::Strobe : k == "flicker" ? EmissionControl::Kind::Flicker : EmissionControl::Kind::Steady;
      if (k != "steady" && k != "pulse" && k != "blink" && k != "strobe" && k != "flicker")
        warnings.push_back("emission \"" + pattern + "\": pattern \"" + k + "\" unknown (steady, pulse, blink, strobe, flicker)");
      c.period = float(e.num("period", 1));
      c.duty = float(e.num("duty", c.kind == EmissionControl::Kind::Strobe ? 0.05 : 0.5));
      c.minimum = float(e.num("min", 0));
      c.phase = float(e.num("phase", 0));
      c.flashes = int(e.num("flashes", 1));
    } else {
      warnings.push_back("emission \"" + pattern + "\" should be a number or an object");
      continue;
    }
    out.emission.push_back(c);
  }

  for (const auto& [role, list] : j["animations"].members()) {
    std::vector<std::string> names;
    if (list.is_string()) names.push_back(list.as_string());
    for (const Json& n : list.items()) names.push_back(n.as_string());
    out.animations[role] = names;
  }
  const Json& tac = j["tactical"];
  out.tactical_shadows = tac.flag("shadows", false);
  out.tactical_emission = float(tac.num("emission_scale", 1));
  const Json& cin = j["cinematic"];
  out.cinematic_shadows = cin.flag("shadows", true);
  out.cinematic_emission = float(cin.num("emission_scale", 1));
  return true;
}

bool read_ship_config(const std::string& path, ShipConfig& out, std::vector<std::string>& warnings, std::string& error) {
  Json j;
  if (!Json::parse_file(path, j, error)) return false;
  const std::string folder = to_utf8(fs::path(utf8_path(path)).parent_path());
  if (!parse_ship_config(j, folder, out, warnings, error)) { error = path + ": " + error; return false; }
  return true;
}

void EnhancementLibrary::scan(const std::string& enhancements_root) {
  *this = EnhancementLibrary{};
  root = enhancements_root;
  std::error_code ec;
  const fs::path models = utf8_path(join(root, "Models"));
  if (!fs::is_directory(models, ec)) return;
  std::vector<fs::path> dirs;
  for (const auto& entry : fs::directory_iterator(models, ec))
    if (entry.is_directory(ec)) dirs.push_back(entry.path());
  std::sort(dirs.begin(), dirs.end());
  for (const fs::path& d : dirs) {
    const std::string cfg = to_utf8(d / "ship.json");
    if (!exists(cfg)) { messages.push_back(to_utf8(d.filename()) + ": no ship.json, folder skipped"); continue; }
    ShipConfig s;
    std::vector<std::string> warn;
    std::string err;
    if (!read_ship_config(cfg, s, warn, err)) { messages.push_back(err); continue; }
    for (const std::string& w : warn) messages.push_back(s.name + ": " + w);
    ships.push_back(std::move(s));
  }
  for (std::size_t i = 0; i < ships.size(); ++i)
    for (const std::string& r : ships[i].replaces) {
      if (by_original.count(r)) messages.push_back(r + " is replaced by both " + ships[std::size_t(by_original[r])].name + " and " + ships[i].name + "; the first is used");
      else by_original[r] = int(i);
    }
  const std::string mapping = join(join(root, "Models"), "mapping.json");
  if (exists(mapping)) {
    Json j;
    std::string err;
    if (!Json::parse_file(mapping, j, err)) messages.push_back(err);
    else
      for (const auto& [orig, target] : j.members()) {
        const std::string o = lower(orig);
        if (target.is_null() || (target.is_string() && target.as_string().empty())) { by_original.erase(o); continue; }
        bool found = false;
        for (std::size_t i = 0; i < ships.size(); ++i)
          if (ships[i].name == target.as_string() || to_utf8(fs::path(utf8_path(ships[i].folder)).filename()) == target.as_string()) {
            by_original[o] = int(i);
            found = true;
          }
        if (!found) messages.push_back("mapping.json: " + orig + " points at \"" + target.as_string() + "\", which is not a ship folder");
      }
  }
}

const ShipConfig* EnhancementLibrary::for_original(const std::string& original_model) const {
  const auto it = by_original.find(lower(original_model));
  return it == by_original.end() ? nullptr : &ships[std::size_t(it->second)];
}

const ShipConfig* EnhancementLibrary::by_name(const std::string& name) const {
  for (const ShipConfig& s : ships)
    if (s.name == name || to_utf8(fs::path(utf8_path(s.folder)).filename()) == name) return &s;
  return nullptr;
}

}  // namespace afu::enhance
