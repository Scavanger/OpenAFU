// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/le_image.h"

#include <cstring>
#include <stdexcept>
#include <string>

namespace afu {

namespace {

std::uint32_t u32(const std::vector<std::uint8_t>& d, std::size_t o) {
  if (o + 4 > d.size()) throw std::runtime_error("STTNG.OVL: truncated");
  std::uint32_t v;
  std::memcpy(&v, &d[o], 4);
  return v;
}
std::uint16_t u16(const std::vector<std::uint8_t>& d, std::size_t o) {
  if (o + 2 > d.size()) throw std::runtime_error("STTNG.OVL: truncated");
  return std::uint16_t(d[o] | d[o + 1] << 8);
}

// A bound DOS/4G program is "MZ stub (DOS/4G) + MZ stub (of the LE program) + LE".
// The LE header's data page offset counts from the second MZ header, whose word at
// 0x3C points to the LE header. Find that header.
std::size_t find_le(const std::vector<std::uint8_t>& d, std::size_t& mz) {
  for (std::size_t le = 0; le + 4 <= d.size(); le += 2) {
    if (d[le] != 'L' || d[le + 1] != 'E' || d[le + 2] != 0 || d[le + 3] != 0) continue;
    for (std::size_t m = 0; m < le; m += 2) {
      if (d[m] == 'M' && d[m + 1] == 'Z' && m + 0x40 <= d.size() && m + u32(d, m + 0x3c) == le) {
        mz = m;
        return le;
      }
    }
  }
  throw std::runtime_error("STTNG.OVL: no LE header found");
}

void put32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
  for (int k = 0; k < 4; ++k)
    if (at + std::size_t(k) < b.size()) b[at + std::size_t(k)] = std::uint8_t(v >> (8 * k));
}
void put16(std::vector<std::uint8_t>& b, std::size_t at, std::uint16_t v) {
  for (int k = 0; k < 2; ++k)
    if (at + std::size_t(k) < b.size()) b[at + std::size_t(k)] = std::uint8_t(v >> (8 * k));
}

}  // namespace

LeImage relocate_le(const std::vector<std::uint8_t>& d, std::uint32_t shift) {
  std::size_t mz = 0;
  const std::size_t le = find_le(d, mz);
  const std::uint32_t page_size = u32(d, le + 0x28);
  const std::uint32_t pages = u32(d, le + 0x14);
  const std::uint32_t last_page_bytes = u32(d, le + 0x2c);
  const std::uint32_t object_table = u32(d, le + 0x40);
  const std::uint32_t object_count = u32(d, le + 0x44);
  const std::uint32_t fixup_pages = u32(d, le + 0x68);
  const std::uint32_t fixup_records = u32(d, le + 0x6c);
  const std::size_t data_pages = mz + u32(d, le + 0x80);

  LeImage img;
  struct Obj { std::uint32_t flags, first_page, page_count; };
  std::vector<Obj> objs;
  for (std::uint32_t k = 0; k < object_count; ++k) {
    const std::size_t o = le + object_table + 24 * k;
    LeObject ob;
    ob.size = u32(d, o);
    ob.base = u32(d, o + 4) + shift;
    const Obj info{u32(d, o + 8), u32(d, o + 12), u32(d, o + 16)};
    ob.code = (info.flags & 4) != 0;
    // pages may run past the object's size: kept while fixing up, cut at the end
    ob.bytes.assign(std::max<std::size_t>(ob.size, std::size_t(info.page_count) * page_size), 0);
    for (std::uint32_t j = 0; j < info.page_count; ++j) {
      const std::uint32_t p = info.first_page + j;  // 1-based page number
      const std::size_t from = data_pages + std::size_t(p - 1) * page_size;
      const std::uint32_t n = p == pages ? last_page_bytes : page_size;
      if (from + n > d.size()) throw std::runtime_error("STTNG.OVL: page outside the file");
      std::memcpy(&ob.bytes[std::size_t(j) * page_size], &d[from], n);
    }
    objs.push_back(info);
    img.objects.push_back(std::move(ob));
  }

  // Fixups: for each page, a list of records "source type, flags, offset in page, target".
  for (std::size_t oi = 0; oi < objs.size(); ++oi) {
    const Obj& info = objs[oi];
    LeObject& ob = img.objects[oi];
    for (std::uint32_t j = 0; j < info.page_count; ++j) {
      const std::uint32_t p = info.first_page + j;
      std::size_t o = le + fixup_records + u32(d, le + fixup_pages + 4 * (p - 1));
      const std::size_t end = le + fixup_records + u32(d, le + fixup_pages + 4 * p);
      while (o < end) {
        const std::uint8_t src = d[o], flags = d[o + 1];
        o += 2;
        if (src & 0x20) throw std::runtime_error("STTNG.OVL: fixup source lists are not supported");
        if (flags & 3) throw std::runtime_error("STTNG.OVL: only internal fixups are supported");
        const std::int16_t src_off = std::int16_t(u16(d, o));
        o += 2;
        std::uint32_t target_obj;
        if (flags & 0x40) { target_obj = u16(d, o); o += 2; } else { target_obj = d[o]; o += 1; }
        if (target_obj == 0 || target_obj > objs.size()) throw std::runtime_error("STTNG.OVL: bad fixup target");
        const int type = src & 0x0f;
        if (type == 2) { ++img.fixups; continue; }  // 16-bit selector: nothing to patch in the flat model
        std::uint32_t target_off;
        if (flags & 0x10) { target_off = u32(d, o); o += 4; } else { target_off = u16(d, o); o += 2; }
        const std::uint32_t value = img.objects[target_obj - 1].base + target_off;
        const std::int64_t pos = std::int64_t(j) * page_size + src_off;  // may be negative: crosses into the previous page
        if (pos < 0 || std::uint64_t(pos) >= ob.size) continue;
        const std::size_t at = std::size_t(pos);
        switch (type) {
          case 7:  // 32-bit offset
            put32(ob.bytes, at, value);
            img.pointers.push_back({ob.base + std::uint32_t(at), value});
            break;
          case 8: put32(ob.bytes, at, value - (ob.base + std::uint32_t(at) + 4)); break;  // 32-bit self-relative
          case 5: put16(ob.bytes, at, std::uint16_t(value)); break;                        // 16-bit offset
          case 6:                                                                          // 16:32 pointer
            put32(ob.bytes, at, value);
            put16(ob.bytes, at + 4, img.objects[target_obj - 1].code ? 0x08 : 0x10);
            break;
          default: throw std::runtime_error("STTNG.OVL: unsupported fixup type " + std::to_string(type));
        }
        ++img.fixups;
      }
    }
  }
  for (LeObject& ob : img.objects) ob.bytes.resize(ob.size);

  const std::uint32_t eip_obj = u32(d, le + 0x18), eip = u32(d, le + 0x1c);
  const std::uint32_t esp_obj = u32(d, le + 0x20), esp = u32(d, le + 0x24);
  if (eip_obj == 0 || eip_obj > objs.size() || esp_obj == 0 || esp_obj > objs.size())
    throw std::runtime_error("STTNG.OVL: bad entry point");
  img.entry = img.objects[eip_obj - 1].base + eip;
  img.stack_top = img.objects[esp_obj - 1].base + esp;
  return img;
}

}  // namespace afu
