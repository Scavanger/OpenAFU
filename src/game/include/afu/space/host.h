// SPDX-License-Identifier: GPL-3.0-or-later
// The native combat host: the ported combat (room 7, 0x80e90) works on an arena laid out like the
// original's memory (space::Mem) and calls the original's platform layer by address (Fallback).
// Here both are supplied natively: ArenaMem holds the program's globals at their addresses (plus
// the load shift), a heap and a stack; CombatHost answers the platform calls (memory, files,
// text, screen, input, sound, the script layer) with the services the engine around it gives.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// An access outside the arena's mapped pages.
struct ArenaFault {
  std::uint32_t address;
  bool write;
};

class ArenaMem final : public Mem {
 public:
  static constexpr std::uint32_t kPage = 4096;
  ArenaMem();
  void map(std::uint32_t address, std::uint32_t size);
  bool mapped(std::uint32_t address) const { return table_[address >> 12] != nullptr; }
  std::uint8_t r8(std::uint32_t a) override { return *at(a, false); }
  void w8(std::uint32_t a, std::uint8_t v) override { *at(a, true) = v; }
  std::uint32_t r32(std::uint32_t a) override;
  void w32(std::uint32_t a, std::uint32_t v) override;
  void read(std::uint32_t a, void* out, std::size_t n);
  void write(std::uint32_t a, const void* in, std::size_t n);
  void fill(std::uint32_t a, std::uint8_t v, std::size_t n);

 private:
  std::uint8_t* at(std::uint32_t a, bool write) {
    std::uint8_t* p = table_[a >> 12];
    if (!p) throw ArenaFault{a, write};
    return p + (a & (kPage - 1));
  }
  std::vector<std::uint8_t*> table_;
  std::vector<std::unique_ptr<std::uint8_t[]>> pages_;
};

// What the engine around combat supplies.
class CombatServices {
 public:
  virtual ~CombatServices() = default;
  // A game file by its DOS name ("OBJECT\\ENTPRISE.3DV", any case); nullopt if there is none.
  virtual std::optional<std::vector<std::uint8_t>> game_file(const std::string& name) = 0;
  // A file in the player's save folder ("savegame\\options.dat"); nullopt if there is none.
  virtual std::optional<std::vector<std::uint8_t>> save_file(const std::string& name) = 0;
  // A finished frame: 640×480 palette indices and the 256-colour palette (6-bit VGA values).
  virtual void present(const std::uint8_t* pixels, const std::uint8_t* palette) = 0;
  // Debug text the original printed on its monochrome screen.
  virtual void mono(const std::string& text) { (void)text; }
};

// Watcom printf over the arena: `fmt` and the arguments as the original pushed them (a double
// takes two). Returns the text.
std::string guest_format(Mem& m, std::uint32_t fmt, const std::uint32_t* args, std::size_t count);

class CombatHost final : public Fallback {
 public:
  CombatHost(ArenaMem& m, CombatServices& services);
  std::uint32_t call(std::uint32_t original, std::initializer_list<std::uint32_t> args) override;

  // The heap the host allocates from (zero-filled, never reused within a battle).
  std::uint32_t alloc(std::uint32_t size);
  void free(std::uint32_t p);
  // Routines the host does not supply yet are reported here (address, arguments); the result is 0.
  std::function<void(std::uint32_t, const std::vector<std::uint32_t>&)> on_missing;

 private:
  std::string text(std::uint32_t p);  // a NUL-terminated string in the arena
  ArenaMem& m_;
  CombatServices& services_;
  std::uint32_t heap_ = 0x30000000, heap_end_ = 0x30000000;
  // The 3D library's one open file (0x9a7ed): its bytes and position.
  std::vector<std::uint8_t> file_;
  std::size_t file_pos_ = 0;
  bool file_open_ = false;
  // stdio files (0xb0d1e): handle → bytes and position.
  struct Stream { std::vector<std::uint8_t> bytes; std::size_t pos = 0; };
  std::vector<Stream> streams_;
};

}  // namespace afu::space
