// SPDX-License-Identifier: GPL-3.0-or-later
// See video_pack.h.
#include "afu/enhance/video_pack.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <system_error>

#include "afu/enhance/zip_reader.h"

namespace afu::enhance {
namespace fs = std::filesystem;
namespace {

std::string to_utf8(const fs::path& p) {
  const auto u = p.u8string();
  return std::string(u.begin(), u.end());
}
fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string lower(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return s;
}

std::string_view trim(std::string_view s) {
  const char* blank = " \t\r\n";
  const auto a = s.find_first_not_of(blank);
  if (a == s.npos) return {};
  return s.substr(a, s.find_last_not_of(blank) - a + 1);
}

// The part of TOML the packs use: [section] lines and key = "text" or number. Keys come out as "section.key",
// anything else (lists, dates ...) is left out.
std::map<std::string, std::string> read_toml(std::string_view text) {
  std::map<std::string, std::string> out;
  std::string section;
  if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
  while (!text.empty()) {
    const auto end = text.find('\n');
    const std::string_view line = trim(text.substr(0, end));
    text = end == text.npos ? std::string_view{} : text.substr(end + 1);
    if (line.empty() || line[0] == '#') continue;
    if (line[0] == '[') {
      const auto close = line.find(']');
      section = close == line.npos ? std::string() : std::string(trim(line.substr(1, close - 1)));
      continue;
    }
    const auto eq = line.find('=');
    if (eq == line.npos) continue;
    const std::string key = section + "." + std::string(trim(line.substr(0, eq)));
    std::string_view v = trim(line.substr(eq + 1));
    std::string value;
    if (v.starts_with('"') || v.starts_with('\'')) {
      const char quote = v[0];
      bool closed = false;
      for (std::size_t i = 1; i < v.size() && !closed; ++i) {
        if (v[i] == quote) closed = true;
        else if (v[i] == '\\' && quote == '"' && i + 1 < v.size()) value += v[++i];
        else value += v[i];
      }
      if (!closed) continue;
    } else {
      value = std::string(trim(v.substr(0, v.find('#'))));
    }
    out[key] = value;
  }
  return out;
}

std::string get(const std::map<std::string, std::string>& t, const char* key) {
  const auto it = t.find(key);
  return it == t.end() ? std::string() : it->second;
}

int number(const std::map<std::string, std::string>& t, const char* key) {
  const std::string v = get(t, key);
  if (v.empty() || v.size() > 7 || v.find_first_not_of("0123456789") != v.npos) return 0;
  return std::stoi(v);
}

std::string read_text(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::string s;
  char block[4096];
  while (s.size() < 65536 && (in.read(block, sizeof block) || in.gcount())) s.append(block, std::size_t(in.gcount()));
  return s;
}

bool valid_utf8(const std::string& s) {
  for (std::size_t i = 0; i < s.size();) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    const int more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xf0 && c < 0xf5 ? 3 : -1;
    if (more < 0 || i + std::size_t(more) >= s.size()) return false;
    std::uint32_t code = more ? c & (0x3f >> more) : c;
    for (int k = 1; k <= more; ++k) {
      const unsigned char d = static_cast<unsigned char>(s[i + std::size_t(k)]);
      if ((d & 0xc0) != 0x80) return false;
      code = code << 6 | (d & 0x3f);
    }
    if ((more == 2 && code < 0x800) || (more == 3 && code < 0x10000) || code > 0x10ffff || (code >= 0xd800 && code < 0xe000)) return false;
    i += std::size_t(more) + 1;
  }
  return true;
}

// The name of a file in the pack's own folder, not a way out of it.
bool plain_name(const std::string& s) {
  return !s.empty() && s != "." && s != ".." && s.find_first_of("/\\:") == s.npos && valid_utf8(s) &&
         std::none_of(s.begin(), s.end(), [](unsigned char c) { return c < 32; });
}

bool usable_id(const std::string& id) {
  if (id.empty() || id.size() > 200 || id[0] == '.' || id.front() == ' ' || id.back() == ' ' || lower(id) == "off") return false;
  return std::none_of(id.begin(), id.end(), [](unsigned char c) { return c < 32 || c == 127; });
}

// The files directly in a folder, in order (none if it cannot be read).
std::vector<fs::path> entries(const fs::path& folder, bool folders) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e2;
    if (folders ? it->is_directory(e2) : it->is_regular_file(e2)) out.push_back(it->path());
  }
  std::sort(out.begin(), out.end(), [](const fs::path& a, const fs::path& b) {
    const std::string x = to_utf8(a.filename()), y = to_utf8(b.filename());
    const std::string lx = lower(x), ly = lower(y);
    return lx != ly ? lx < ly : x < y;
  });
  return out;
}

bool has_extension(const fs::path& p, const char* ext) { return lower(to_utf8(p.extension())) == ext; }

// Where a pack's files are: a folder or a part of a ZIP file.
struct Files {
  std::vector<std::string> names;                              // in order
  std::function<std::string(const std::string&)> text;         // a small file's contents
  std::function<std::optional<std::uint64_t>(const std::string&)> size;  // nullopt: there is no such file
};

std::optional<VideoPack> read_pack(const std::string& id, const fs::path& folder, const Files& from, std::vector<std::string>* messages) {
  VideoPack pack;
  pack.id = id;
  pack.folder = folder;
  auto say = [&](const std::string& t) {
    if (messages) messages->push_back(pack.id + ": " + t);
  };
  auto add = [&](const std::string& name) {
    const auto size = from.size(name);
    if (size && std::none_of(pack.files.begin(), pack.files.end(), [&](const auto& f) { return f.name == name; })) pack.files.push_back({name, *size});
  };
  for (const std::string& name : from.names) {
    const std::string l = lower(name);
    if (l.ends_with(".txt") || l.ends_with(".md")) add(name);
    if (!l.ends_with(".toml")) continue;
    if (l == "pack.toml") {
      pack.name = get(read_toml(from.text(name)), "video_pack.name");
      add(name);
      continue;
    }
    std::string why;
    auto film = parse_pack_film(from.text(name), folder, why);
    const std::string video = film ? to_utf8(film->video.filename()) : std::string();
    if (film && !from.size(video)) {
      why = "its video " + video + " is missing";
      film.reset();
    }
    if (!film) {
      say(name + " left out: " + why);
      continue;
    }
    add(name);
    add(video);
    film->entry = folder / from_utf8(name);
    pack.films.push_back(std::move(*film));
  }
  if (pack.films.empty()) return std::nullopt;
  std::string shown;  // (one line)
  for (const char c : pack.name)
    if (static_cast<unsigned char>(c) >= 32 && c != 127) shown += c;
  pack.name = std::string(trim(shown));
  if (pack.name.empty() || !valid_utf8(pack.name)) pack.name = pack.id;
  return pack;
}

std::optional<VideoPack> read_folder(const fs::path& folder, std::vector<std::string>* messages) {
  Files from;
  for (const fs::path& f : entries(folder, false)) from.names.push_back(to_utf8(f.filename()));
  from.text = [&](const std::string& name) { return read_text(folder / from_utf8(name)); };
  from.size = [&](const std::string& name) -> std::optional<std::uint64_t> {
    std::error_code ec;
    const fs::path p = folder / from_utf8(name);
    if (!fs::is_regular_file(p, ec)) return std::nullopt;
    const auto size = fs::file_size(p, ec);
    return ec ? std::nullopt : std::optional<std::uint64_t>(size);
  };
  return read_pack(to_utf8(folder.filename()), folder, from, messages);
}

const ZipReader::Member* find_member(const ZipReader& zip, const std::string& name) {
  const std::string l = lower(name);  // (as on Windows, where packs are made)
  for (const auto& m : zip.members())
    if (lower(m.name) == l) return &m;
  return nullptr;
}

// The packs in a ZIP file. Its names are used only as names of files in one folder, never as paths.
std::vector<VideoPack> packs_in_zip(const fs::path& file) {
  std::vector<VideoPack> out;
  ZipReader zip;
  if (!zip.open(file)) return out;
  std::map<std::string, std::vector<std::string>> folders;
  for (const auto& m : zip.members()) {
    const auto slash = m.name.rfind('/');
    const std::string name = slash == m.name.npos ? m.name : m.name.substr(slash + 1);
    if (plain_name(name) && name[0] != '.') folders[m.name.substr(0, m.name.size() - name.size())].push_back(name);
  }
  for (auto& [inside, names] : folders) {
    std::string id = inside.empty() ? to_utf8(file.stem()) : inside.substr(0, inside.size() - 1);
    if (const auto slash = id.rfind('/'); slash != id.npos) id.erase(0, slash + 1);
    if (!usable_id(id) || !plain_name(id)) continue;
    if (std::any_of(out.begin(), out.end(), [&](const VideoPack& p) { return lower(p.id) == lower(id); })) continue;
    std::sort(names.begin(), names.end());
    Files from;
    from.names = names;
    from.size = [&, &inside = inside](const std::string& name) -> std::optional<std::uint64_t> {
      const auto* m = find_member(zip, inside + name);
      return m ? std::optional<std::uint64_t>(m->size) : std::nullopt;
    };
    from.text = [&, &inside = inside](const std::string& name) {
      std::string text;
      const auto* m = find_member(zip, inside + name);
      if (!m || m->size > 65536 || !zip.read(*m, [&](const std::uint8_t* p, std::size_t n) {
            text.append(reinterpret_cast<const char*>(p), n);
            return true;
          }))
        text.clear();
      return text;
    };
    if (auto pack = read_pack(id, {}, from, nullptr)) {
      pack->archive = file;
      pack->inside = inside;
      out.push_back(std::move(*pack));
    }
  }
  return out;
}

}  // namespace

std::uint32_t crc32(std::span<const std::uint8_t> bytes, std::uint32_t before) {
  static const auto table = [] {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256; ++i) {
      std::uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  std::uint32_t c = before ^ 0xffffffffu;
  for (const std::uint8_t b : bytes) c = table[(c ^ b) & 0xff] ^ (c >> 8);
  return c ^ 0xffffffffu;
}

const PackFilm* VideoPack::find(std::uint32_t crc, int frames) const {
  for (const PackFilm& f : films)
    if (f.source_crc == crc && f.source_frames == frames) return &f;
  return nullptr;
}

std::optional<PackFilm> parse_pack_film(std::string_view toml, const fs::path& folder, std::string& why) {
  const auto t = read_toml(toml);
  if (get(t, "pack.version") != "1") {
    why = "not a film's description of version 1";
    return std::nullopt;
  }
  PackFilm f;
  f.name = lower(get(t, "pack.name"));
  const std::string crc = get(t, "pack.source_crc");
  if (crc.size() != 8 || crc.find_first_not_of("0123456789abcdefABCDEF") != crc.npos) {
    why = "source_crc is not eight hexadecimal digits";
    return std::nullopt;
  }
  f.source_crc = std::uint32_t(std::stoul(crc, nullptr, 16));
  f.source_frames = number(t, "pack.source_frames");
  f.per_source = number(t, "pack.frames_per_source_frame");
  f.width = number(t, "pack.width");
  f.height = number(t, "pack.height");
  if (f.source_frames < 1 || f.per_source < 1 || f.per_source > 8 || f.width < 16 || f.height < 16 || f.width > 7680 || f.height > 4800) {
    why = "its frames or its size cannot be used";
    return std::nullopt;
  }
  const std::string video = get(t, "pack.video");
  if (!plain_name(video)) {
    why = "video is not a plain file name";
    return std::nullopt;
  }
  f.video = folder / from_utf8(video);
  return f;
}

std::vector<VideoPack> scan_video_packs(const fs::path& root, std::vector<std::string>* messages) {
  std::vector<VideoPack> out;
  for (const fs::path& folder : entries(root, true)) {
    const std::string id = to_utf8(folder.filename());
    if (!usable_id(id)) {
      if (messages && id[0] != '.') messages->push_back(id + ": a folder of this name cannot be used");
      continue;
    }
    if (auto pack = read_folder(folder, messages)) out.push_back(std::move(*pack));
    else if (messages) messages->push_back(id + ": no films, folder left out");
  }
  return out;
}

const VideoPack* select_video_pack(const std::vector<VideoPack>& packs, const std::string& setting) {
  if (setting == "off" || packs.empty()) return nullptr;
  for (const VideoPack& p : packs)
    if (p.id == setting) return &p;
  return &packs.front();
}

std::vector<VideoPack> video_packs_at(const fs::path& picked) {
  std::error_code ec;
  if (fs::is_regular_file(picked, ec)) return packs_in_zip(picked);
  fs::path folder = picked;
  if (!folder.has_filename()) folder = folder.parent_path();  // (picked with a separator at the end)
  if (usable_id(to_utf8(folder.filename())))
    if (auto pack = read_folder(folder, nullptr)) return {std::move(*pack)};
  return scan_video_packs(folder);
}

std::uint64_t video_pack_bytes(const std::vector<VideoPack>& packs) {
  std::uint64_t n = 0;
  for (const VideoPack& p : packs)
    for (const auto& f : p.files) n += f.size;
  return n;
}

InstalledVideos install_video_packs(const std::vector<VideoPack>& packs, const fs::path& root, CopyProgress& progress) {
  InstalledVideos out;
  std::error_code ec;
  if (packs.empty()) {
    out.message = "This folder holds no video pack.";
    return out;
  }
  fs::create_directories(root, ec);
  if (!fs::is_directory(root, ec)) {
    out.message = "The Videos folder cannot be written to.";
    return out;
  }
  for (const VideoPack& p : packs) {
    std::error_code same;
    if (p.archive.empty() && fs::equivalent(p.folder, root / from_utf8(p.id), same) && !same) {
      out.message = "This pack is already installed.";
      return out;
    }
  }
  const auto space = fs::space(root, ec);
  if (!ec && space.available < video_pack_bytes(packs) + (std::uint64_t(16) << 20)) {
    out.message = "There is not enough free space for the pack.";
    return out;
  }
  std::vector<fs::path> made;  // the copies, not yet under their names
  auto give_up = [&](const char* why) {
    for (const fs::path& m : made) {
      std::error_code e;
      fs::remove_all(m, e);
    }
    out.message = why;
    return out;
  };
  std::vector<char> block(std::size_t(1) << 20);
  // Why a file was not copied, or null. (Both files are closed again on return: Windows deletes no open ones.)
  auto copy = [&](const VideoPack& p, ZipReader& zip, const VideoPack::File& f, const fs::path& folder) -> const char* {
    const char* failed = "The pack could not be copied.";
    const char* cancelled = "Cancelled. Nothing was installed.";
    std::ofstream to(folder / from_utf8(f.name), std::ios::binary);
    if (!to) return failed;
    if (!p.archive.empty()) {
      const auto* m = find_member(zip, p.inside + f.name);
      if (!m) return failed;
      const char* why = "The ZIP file is damaged, or packed in a way OpenAFU cannot read.";
      if (!zip.read(*m, [&](const std::uint8_t* bytes, std::size_t n) {
            if (progress.cancel) why = cancelled;
            else if (!to.write(reinterpret_cast<const char*>(bytes), std::streamsize(n))) why = failed;
            else {
              progress.done += n;
              return true;
            }
            return false;
          }))
        return why;
      to.close();
      return to ? nullptr : failed;
    }
    std::ifstream in(p.folder / from_utf8(f.name), std::ios::binary);
    if (!in) return failed;
    while (in) {
      if (progress.cancel) return cancelled;
      in.read(block.data(), std::streamsize(block.size()));
      if (in.gcount() && !to.write(block.data(), in.gcount())) return failed;
      progress.done += std::uint64_t(in.gcount());
    }
    to.close();
    return in.bad() || !to ? failed : nullptr;
  };
  for (const VideoPack& p : packs) {
    const fs::path part = root / from_utf8(".installing-" + p.id);
    fs::remove_all(part, ec);  // (left by a copy that was cut off)
    if (!fs::create_directory(part, ec)) return give_up("The Videos folder cannot be written to.");
    made.push_back(part);
    ZipReader zip;
    if (!p.archive.empty() && !zip.open(p.archive)) return give_up("The pack could not be copied.");
    for (const auto& f : p.files)
      if (const char* why = copy(p, zip, f, part)) return give_up(why);
  }
  for (std::size_t i = 0; i < packs.size(); ++i) {
    const fs::path to = root / from_utf8(packs[i].id), old = root / from_utf8(".old-" + packs[i].id);
    fs::remove_all(old, ec);
    const bool replaces = fs::exists(to, ec);
    if (replaces) {
      fs::rename(to, old, ec);
      if (ec) return give_up("The installed pack of this name could not be replaced.");
    }
    fs::rename(made[i], to, ec);
    if (ec) {
      std::error_code back;
      if (replaces) fs::rename(old, to, back);
      return give_up("The pack could not be copied.");
    }
    fs::remove_all(old, ec);
    out.ids.push_back(packs[i].id);
  }
  return out;
}

}  // namespace afu::enhance
