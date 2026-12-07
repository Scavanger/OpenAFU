// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/lists.h"

namespace afu::space {

namespace {

constexpr std::uint32_t kFree = 0x52464545, kUsed = 0x53554445;

std::uint32_t current(Mem& m) { return m.r32(m.g(0x20fb8c)); }

void pool_new(Mem& m, Fallback& fallback) {  // 0x2ae75
  const std::uint32_t pool = fallback.call(0x276ec, {0x2020, m.g(0xf29b6), m.g(0xf29a5), 0xaa});  // AllocZeroed
  if (pool == 0) {
    fallback.call(0x27eac, {m.g(0xf29d8), m.g(0xf29bf)});
    fallback.call(0x27eac, {m.g(0xf29ed), m.g(0xf29dc), 0xad});
    const std::uint32_t r = fallback.call(0x12e60, {});
    fallback.call(0x1422c, {0, m.g(0xf2a11), r});  // FatalError "No memory for list pool."
  }
  if (current(m) != 0) {
    std::uint32_t last = current(m);
    while (m.r32(last + 0x2018) != 0) last = m.r32(last + 0x2018);
    m.w32(last + 0x2018, pool);
    m.w32(pool + 0x201c, last);
    m.w32(pool + 0x2018, 0);
    m.w32(last + 0x2008, 1);
  } else {
    m.w32(pool + 0x2018, 0);
    m.w32(pool + 0x201c, 0);
  }
  m.w32(pool + 0x2008, 0);
  m.w32(pool + 0x2004, 0x200);
  m.w32(pool + 0x2000, 0);
  m.w32(pool + 0x200c, m.r32(m.g(0x159554)));
  m.w32(pool + 0x2010, pool + 4);
  m.w32(pool + 0x2014, pool + 0x2004);
  for (std::uint32_t i = 0; i < 0x200; ++i) m.w32(pool + i * 0x10, kFree);
  m.w32(m.g(0x20fb8c), pool);
}

void pool_tidy(Mem& m, Fallback& fallback) {  // 0x2b318
  std::uint32_t p = 0;
  for (std::uint32_t q = current(m); q != 0; q = m.r32(q + 0x201c)) p = q;
  if (p == 0) {
    m.w32(current(m) + 0x2000, 0);
    return;
  }
  do {
    if (m.r32(p + 0x2004) == 0x200 && m.r32(p + 0x2008) != 0) {
      if (m.r32(p + 0x201c) != 0) m.w32(m.r32(p + 0x201c) + 0x2018, m.r32(p + 0x2018));
      if (m.r32(p + 0x2018) != 0) m.w32(m.r32(p + 0x2018) + 0x201c, m.r32(p + 0x201c));
      const std::uint32_t next = m.r32(p + 0x201c) != 0 ? m.r32(p + 0x201c) : m.r32(p + 0x2018);
      if (current(m) == p) m.w32(m.g(0x20fb8c), next);
      fallback.call(0x27714, {p, m.g(0xf2b8a), 0x174});  // Free
      p = next;
    } else {
      if (std::int32_t(m.r32(current(m) + 0x2004)) + 0x40 < std::int32_t(m.r32(p + 0x2004))) m.w32(m.g(0x20fb8c), p);
      p = m.r32(p + 0x2018);
    }
  } while (p != 0);
  if (current(m) == 0 || std::int32_t(m.r32(current(m) + 0x2004)) < 0x40) pool_new(m, fallback);
  m.w32(current(m) + 0x2000, 0);
}

}  // namespace

std::uint32_t list_node_alloc(Mem& m, Fallback& fallback) {
  if (current(m) == 0) pool_new(m, fallback);
  std::uint32_t cell;
  do {
    if (std::int32_t(m.r32(current(m) + 0x2004)) < 0x14 || std::int32_t(m.r32(current(m) + 0x2000)) > 0x1ec) pool_tidy(m, fallback);
    cell = current(m) + (m.r32(current(m) + 0x2000) << 4);
    m.w32(current(m) + 0x2000, m.r32(current(m) + 0x2000) + 1);
  } while (m.r32(cell) != kFree);
  m.w32(cell, kUsed);
  m.w32(current(m) + 0x200c, m.r32(m.g(0x159554)));
  m.w32(current(m) + 0x2004, m.r32(current(m) + 0x2004) - 1);
  return cell + 4;
}

void list_node_free(Mem& m, Fallback& fallback, std::uint32_t node) {
  std::uint32_t pool = 0;
  for (std::uint32_t q = current(m); q != 0; q = m.r32(q + 0x201c)) pool = q;
  if (pool == 0) {
    fallback.call(0x27eac, {m.g(0xf2ab4)});  // "Error freeing list structure.\n"
    return;
  }
  const std::uint32_t cell = node - 4;
  if (m.r32(cell) != kUsed) {
    fallback.call(0x27eac, {m.g(0xf2b17), m.g(0xf2ae4), m.g(0xf2ad3), 0x12a});
    return;
  }
  bool done = false;
  for (;;) {
    if (node >= m.r32(pool + 0x2010) && node < m.r32(pool + 0x2014)) {
      m.w32(pool + 0x2004, m.r32(pool + 0x2004) + 1);
      m.w32(cell, kFree);
      m.w32(cell + 4, 0);
      m.w32(cell + 8, 0);
      m.w32(cell + 0xc, 0);
      done = true;
      break;
    }
    pool = m.r32(pool + 0x2018);
    if (pool == 0) break;
  }
  if (!done) fallback.call(0x27eac, {m.g(0xf2b6d), m.g(0xf2b45), m.g(0xf2b34), 0x147});
}

std::uint32_t list_push_front(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t item) {
  const std::uint32_t n = list_node_alloc(m, fallback);
  m.w32(n, item);
  m.w32(n + 8, list);
  return n;
}

std::uint32_t list_push_back(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t item) {
  const std::uint32_t n = list_node_alloc(m, fallback);
  m.w32(n, item);
  m.w32(n + 8, 0);
  if (list == 0) return n;
  std::uint32_t last = list;
  while (m.r32(last + 8) != 0) last = m.r32(last + 8);
  m.w32(last + 8, n);
  return list;
}

void list_free_all(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t fn) {
  if (list == 0) return;
  std::uint32_t n = list;
  for (std::uint32_t next = m.r32(list + 8); next != 0; next = m.r32(next + 8)) {
    if (fn != 0) fallback.call(fn - m.shift, {m.r32(n)});
    m.w32(n + 8, 0);
    list_node_free(m, fallback, n);
    n = next;
  }
  if (fn != 0) fallback.call(fn - m.shift, {m.r32(n)});
  m.w32(n + 8, 0);
  list_node_free(m, fallback, n);
}

std::uint32_t list_remove(Mem& m, Fallback& fallback, std::uint32_t list, std::uint32_t item) {
  if (list == 0) return 0;
  std::uint32_t prev = 0, n = list;
  while (n != 0 && m.r32(n) != item) {
    prev = n;
    n = m.r32(n + 8);
  }
  if (n == 0) return list;
  if (prev == 0)
    list = m.r32(list + 8);
  else
    m.w32(prev + 8, m.r32(n + 8));
  m.w32(n + 8, 0);
  list_node_free(m, fallback, n);
  return list;
}

}  // namespace afu::space
