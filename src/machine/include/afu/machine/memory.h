// SPDX-License-Identifier: GPL-3.0-or-later
// Guest memory for the x86 core: a flat 32-bit address space made of 4 KB pages.
// Only pages that were mapped exist; touching anything else is a page fault.
#pragma once

#include <cstdint>
#include <algorithm>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace afu::machine {

// Thrown when the guest touches memory that was never mapped.
struct PageFault {
  uint32_t address;
  bool write;
};

// Finding a routine's inputs: while set, every byte read before anything wrote it is noted with
// the value it held then (for listing what a part of the game takes from the rest).
struct ReadTracer {
  std::unordered_map<uint32_t, std::vector<uint8_t>> written;  // page → one flag per byte
  std::unordered_map<uint32_t, uint8_t> inputs;                // address → value at the first read
  void wrote(uint32_t a, size_t n) {
    for (size_t k = 0; k < n; ++k, ++a) {
      auto& w = written[a >> 12];
      if (w.empty()) w.resize(4096);
      w[a & 4095] = 1;
    }
  }
  template <typename Read>
  void read(uint32_t a, size_t n, Read byte) {
    for (size_t k = 0; k < n; ++k, ++a) {
      auto it = written.find(a >> 12);
      if (it != written.end() && it->second[a & 4095]) continue;
      inputs.try_emplace(a, byte(a));
    }
  }
};

class Memory {
 public:
  void set_tracer(ReadTracer* t) { tracer_ = t; }
  ReadTracer* tracer() const { return tracer_; }
  static constexpr uint32_t kPageBits = 12;
  static constexpr uint32_t kPageSize = 1u << kPageBits;

  Memory() : pages_(1u << (32 - kPageBits), nullptr) {}

  // Make [address, address+size) usable (zero-filled). Already mapped pages are kept.
  void map(uint32_t address, uint32_t size) {
    for (uint64_t a = address & ~(kPageSize - 1); a < uint64_t(address) + size; a += kPageSize) {
      auto& p = pages_[a >> kPageBits];
      if (!p) { owned_.push_back(std::make_unique<uint8_t[]>(kPageSize)); p = owned_.back().get(); }  // zero-filled
    }
  }
  bool mapped(uint32_t address) const { return pages_[address >> kPageBits] != nullptr; }

  // Make [address, address+size) show the same memory as [source, source+size), the way a
  // video card's 64 KB window shows one bank of its frame buffer. Both must be page aligned
  // and the source must be mapped.
  void alias(uint32_t address, uint32_t source, uint32_t size) {
    for (uint32_t k = 0; k < size; k += kPageSize) {
      uint8_t* src = pages_[(source + k) >> kPageBits];
      if (!src) throw PageFault{source + k, false};
      pages_[(address + k) >> kPageBits] = src;
    }
  }

  // Pointer to the byte at `address` and how many bytes follow on the same page
  // (nullptr if the page is not mapped). Used for fast instruction fetching.
  const uint8_t* direct(uint32_t address, uint32_t& left) const {
    const uint8_t* p = pages_[address >> kPageBits];
    if (!p) { left = 0; return nullptr; }
    left = kPageSize - (address & (kPageSize - 1));
    return p + (address & (kPageSize - 1));
  }

  // Visit every mapped page in address order (for snapshots).
  template <typename Fn>
  void for_each_page(Fn fn) const {
    for (size_t i = 0; i < pages_.size(); ++i)
      if (pages_[i]) fn(uint32_t(i << kPageBits), static_cast<const uint8_t*>(pages_[i]));
  }

  uint8_t read8(uint32_t a) const {
    if (tracer_) trace_read(a, 1);
    return *page(a, false);
  }
  uint16_t read16(uint32_t a) const {
    if (tracer_) trace_read(a, 2);
    if ((a & (kPageSize - 1)) <= kPageSize - 2) { uint16_t v; std::memcpy(&v, page(a, false), 2); return v; }
    return uint16_t(read8(a) | read8(a + 1) << 8);
  }
  uint32_t read32(uint32_t a) const {
    if (tracer_) trace_read(a, 4);
    if ((a & (kPageSize - 1)) <= kPageSize - 4) { uint32_t v; std::memcpy(&v, page(a, false), 4); return v; }
    return uint32_t(read16(a)) | uint32_t(read16(a + 2)) << 16;
  }
  uint64_t read64(uint32_t a) const { return uint64_t(read32(a)) | uint64_t(read32(a + 4)) << 32; }

  // Recording what changes (for checking native code against the original): while a journal is
  // set, the first write to each page keeps a copy of that page as it was before.
  using Journal = std::unordered_map<uint32_t, std::unique_ptr<uint8_t[]>>;  // page number -> old contents
  // Several can be recorded at once (calls being compared inside other calls being compared).
  void start_journal(Journal* j) { journals_.push_back(j); any_journal_ = true; }
  void stop_journal(Journal* j) {
    for (size_t i = 0; i < journals_.size(); ++i)
      if (journals_[i] == j) { journals_.erase(journals_.begin() + ptrdiff_t(i)); break; }
    any_journal_ = !journals_.empty() || journal2_ || journal3_;
  }
  bool journaling() const { return !journals_.empty(); }
  // A second, independent journal (used to find what an interrupt handler wrote during a call).
  void start_journal2(Journal* j) { journal2_ = j; any_journal_ = true; }
  void stop_journal2() { journal2_ = nullptr; any_journal_ = !journals_.empty() || journal3_; }
  // A third one (what a guest function called during a compared call wrote).
  void start_journal3(Journal* j) { journal3_ = j; any_journal_ = true; }
  void stop_journal3() { journal3_ = nullptr; any_journal_ = !journals_.empty() || journal2_; }

  void write8(uint32_t a, uint8_t v) {
    if (tracer_) tracer_->wrote(a, 1);
    *page(a, true) = v;
  }
  void write16(uint32_t a, uint16_t v) {
    if (tracer_) tracer_->wrote(a, 2);
    if ((a & (kPageSize - 1)) <= kPageSize - 2) { std::memcpy(page(a, true), &v, 2); return; }
    write8(a, uint8_t(v)); write8(a + 1, uint8_t(v >> 8));
  }
  void write32(uint32_t a, uint32_t v) {
    if (tracer_) tracer_->wrote(a, 4);
    if ((a & (kPageSize - 1)) <= kPageSize - 4) { std::memcpy(page(a, true), &v, 4); return; }
    write16(a, uint16_t(v)); write16(a + 2, uint16_t(v >> 16));
  }
  void write64(uint32_t a, uint64_t v) { write32(a, uint32_t(v)); write32(a + 4, uint32_t(v >> 32)); }

  // Bulk copies between host buffers and guest memory (may cross pages).
  void read(uint32_t a, void* dst, size_t n) const {
    if (tracer_) trace_read(a, n);
    auto* d = static_cast<uint8_t*>(dst);
    while (n) {
      size_t chunk = std::min<size_t>(n, kPageSize - (a & (kPageSize - 1)));
      std::memcpy(d, page(a, false), chunk); a += uint32_t(chunk); d += chunk; n -= chunk;
    }
  }
  void write(uint32_t a, const void* src, size_t n) {
    if (tracer_) tracer_->wrote(a, n);
    auto* s = static_cast<const uint8_t*>(src);
    while (n) {
      size_t chunk = std::min<size_t>(n, kPageSize - (a & (kPageSize - 1)));
      std::memcpy(page(a, true), s, chunk); a += uint32_t(chunk); s += chunk; n -= chunk;
    }
  }

 private:
  void trace_read(uint32_t a, size_t n) const {
    ReadTracer* t = tracer_;
    tracer_ = nullptr;  // the tracer reads the bytes itself
    t->read(a, n, [this](uint32_t x) { const uint8_t* p = pages_[x >> kPageBits]; return p ? p[x & (kPageSize - 1)] : uint8_t(0); });
    tracer_ = t;
  }
  mutable ReadTracer* tracer_ = nullptr;
  uint8_t* page(uint32_t a, bool write) const {
    uint8_t* p = pages_[a >> kPageBits];
    if (!p) throw PageFault{a, write};
    if (write && any_journal_) {
      for (Journal* j : journals_) note(*j, a >> kPageBits, p);
      if (journal2_) note(*journal2_, a >> kPageBits, p);
      if (journal3_) note(*journal3_, a >> kPageBits, p);
    }
    return p + (a & (kPageSize - 1));
  }
  static void note(Journal& j, uint32_t number, const uint8_t* p) {
    auto [it, added] = j.try_emplace(number);
    if (added) {
      it->second = std::make_unique<uint8_t[]>(kPageSize);
      std::memcpy(it->second.get(), p, kPageSize);
    }
  }
  std::vector<Journal*> journals_;
  Journal* journal2_ = nullptr;
  Journal* journal3_ = nullptr;
  bool any_journal_ = false;
  std::vector<uint8_t*> pages_;                    // page table: null = not mapped
  std::vector<std::unique_ptr<uint8_t[]>> owned_;  // the page storage
};

}  // namespace afu::machine
