// SPDX-License-Identifier: GPL-3.0-or-later
// Video packs: new pictures for the game's films (docs/formats/video-packs.md). A pack is a folder in
// Enhancements/Videos beside openafu.exe with, for each film, a video and a small .toml that says which film it
// belongs to. OpenAFU comes with none: they are made from the game's own films. Also what the launcher's
// INSTALL VIDEO PACK does.
#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace afu::enhance {

struct PackFilm {
  std::string name;                 // "teaser"
  std::uint32_t source_crc = 0;     // CRC-32 of the game's .FVF file
  int source_frames = 0;            // frames of that file
  int per_source = 1;               // pictures for each of them (2: with one in between)
  int width = 0, height = 0;
  std::filesystem::path entry, video;  // the .toml and the video it names
};

struct VideoPack {
  std::string id;                   // the folder's name (UTF-8), kept in openafu.ini
  std::string name;                 // as shown (UTF-8): pack.toml's name, else the folder's
  std::filesystem::path folder;     // where it is (empty for one still in a ZIP file)
  std::vector<PackFilm> films;
  struct File {
    std::string name;
    std::uint64_t size = 0;
  };
  std::vector<File> files;          // what belongs to it and is copied when it is installed
  std::filesystem::path archive;    // for a pack in a ZIP file: that file,
  std::string inside;               // and the pack's place in it ("" or "folder/")
  // The pictures for a film of the game; null if the pack has none for exactly this file.
  const PackFilm* find(std::uint32_t crc, int frames) const;
};

// before: the CRC of what came before these bytes, for doing it in parts.
std::uint32_t crc32(std::span<const std::uint8_t> bytes, std::uint32_t before = 0);

// One film's .toml; nullopt (and why) if it cannot be used. The video must be a plain file name.
std::optional<PackFilm> parse_pack_film(std::string_view toml, const std::filesystem::path& folder, std::string& why);

// The packs in `root` (Enhancements/Videos), by folder name; messages gets what was left out and why.
std::vector<VideoPack> scan_video_packs(const std::filesystem::path& root, std::vector<std::string>* messages = nullptr);

// The pack that hdvideos= means: "off" none; a folder's name that pack; nothing or a pack that is gone the first.
const VideoPack* select_video_pack(const std::vector<VideoPack>& packs, const std::string& setting);

// ---- installing

// The packs in what the player picked: a folder that is one, those directly inside it, or those in a ZIP file (at
// its top, named after the file, or in folders).
std::vector<VideoPack> video_packs_at(const std::filesystem::path& picked);
// What copying them takes (bytes).
std::uint64_t video_pack_bytes(const std::vector<VideoPack>& packs);

struct CopyProgress {
  std::atomic<std::uint64_t> done{0};
  std::atomic<bool> cancel{false};
};
struct InstalledVideos {
  std::vector<std::string> ids;     // the packs' folders, as now installed
  std::string message;              // why it was not done (empty: it was)
};
// Copies the packs into root. Each is first copied into a folder of its own and only then given its name, so a
// copy that fails or is cancelled leaves nothing behind and an installed pack of that name as it was; one that
// succeeds replaces it. Only the packs' own files are copied: videos, .toml, .txt and .md. From a ZIP file they are
// unpacked, and checked against its checksums.
InstalledVideos install_video_packs(const std::vector<VideoPack>& packs, const std::filesystem::path& root, CopyProgress& progress);

}  // namespace afu::enhance
