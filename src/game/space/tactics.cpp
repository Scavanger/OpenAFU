// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/tactics.h"

#include "afu/space/lists.h"
#include "afu/space/stars.h"

namespace afu::space {

namespace {

struct T {
  Mem& m;
  Fallback& fb;
  std::uint32_t ctx;
  std::uint32_t r(std::uint32_t o) { return m.r32(ctx + o); }
  void w(std::uint32_t o, std::uint32_t v) { m.w32(ctx + o, v); }
  bool debug() { return m.r32(m.g(0x210d90)) != 0; }
  std::uint32_t name() { return m.r32(m.g(0x210da4)); }
  void print(std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); }  // MonoPrint
  std::uint32_t queue_slot() { return ctx + 0x2c + r(0x54) * 4; }
  std::uint32_t queue() { return m.r32(queue_slot()); }
  // The token after `t`: t + 0xc + its length.
  std::uint32_t after(std::uint32_t t) { return t + m.r32(t + 8) + 0xc; }
  // Through the command table: (*[0x166374 + 4·sub])(token + 0xc).
  void command(std::uint32_t t) { fb.call(m.r32(m.g(kTacticCommands) + m.r32(t + 4) * 4) - m.shift, {t + 0xc}); }
  bool condition(std::uint32_t t) {
    return std::uint8_t(fb.call(m.r32(m.g(kTacticConditions) + m.r32(t + 4) * 4) - m.shift, {t + 0xc})) != 0;
  }
  void pop_return(std::uint32_t text) {  // the return stack's top becomes the token at hand
    const std::uint32_t v = m.r32(r(0x6c));
    w(0x6c, list_remove(m, fb, r(0x6c), v));  // 0x2b76f
    w(0xc, v);
    if (debug()) print({m.g(text), r(0xc), name()});
  }
};

void push_return(T& t) {  // 0x7e0de: the token after the one at hand onto the return stack
  const std::uint32_t c = t.r(0xc);
  const std::uint32_t next = c + 0xc + t.m.r32(c + 8);
  t.w(0x6c, list_push_front(t.m, t.fb, t.r(0x6c), next));  // 0x2b4c5
  if (t.debug()) t.print({t.m.g(0xfa076), next, t.name()});
}

void next_page(T& t) {  // 0x7e5d1
  if (t.debug()) t.print({t.m.g(0xfa242), t.name()});
  t.w(0x54, t.r(0x54) + 1);
  if (t.r(0x54) >= 9) {
    t.print({t.m.g(0xfa25e), t.name()});
    t.w(0x54, 9);
  }
  if (t.queue() != 0) list_free_all(t.m, t.fb, t.queue(), 0);
  t.m.w32(t.queue_slot(), 0);
}

void previous_page(T& t) {  // 0x7e719
  if (t.debug()) t.print({t.m.g(0xfa2ef)});
  if (t.r(0x54) > 9) {
    t.print({t.m.g(0xfa314), t.m.g(0xfa306)});
    t.print({t.m.g(0xfa32d), t.m.g(0xfa318), 0x63a});
    const std::uint32_t r = t.fb.call(0x12e60, {});
    t.fb.call(0x1422c, {0, t.m.g(0xfa351), r});
  }
  if (t.queue() != 0) list_free_all(t.m, t.fb, t.queue(), 0);
  t.m.w32(t.queue_slot(), 0);
  if (t.r(0x54) == 0)
    t.print({t.m.g(0xfa35f), t.name()});
  else
    t.w(0x54, t.r(0x54) - 1);
}

void clear_events(T& t) {  // 0x7e28e
  const std::uint32_t a = t.r(0xc) + 0xc;
  const std::uint32_t k = t.m.r32(a);
  if (k == 1) {
    if (t.debug()) t.print({t.m.g(0xfa0c3)});
    if (t.m.r32(t.m.g(0x210dac)) != 0) list_free_all(t.m, t.fb, t.m.r32(t.m.g(0x210dac)), 0);
    t.m.w32(t.m.g(0x210dac), 0);
  } else if (k == 0x15) {
    if (t.debug()) t.print({t.m.g(0xfa0a6), t.name()});
    if (t.queue() != 0) list_free_all(t.m, t.fb, t.queue(), 0);
    t.m.w32(t.queue_slot(), 0);
  } else {
    t.print({t.m.g(0xfa0dd), t.m.g(0x165b54) + t.m.r32(a) * 0x18});
    std::uint32_t list = t.queue();
    for (std::uint32_t n = list; n != 0; n = t.m.r32(n + 8)) {
      const std::uint32_t ev = t.m.r32(n);
      if (t.m.r32(ev + 4) == t.m.r32(a)) {
        n = t.m.r32(n + 8);
        list = list_remove(t.m, t.fb, list, n);  // as the original: by the next node, not the event
      }
    }
    t.m.w32(t.queue_slot(), list);
  }
}

void stand_down(T& t) {  // 0x7e409
  if (t.debug()) t.print({t.m.g(0xfa0fd), t.name()});
  t.m.w8(t.m.r32(t.m.g(0x210d9c)) + 0x1c4, 0);
}

void return_or_restart(T& t) {  // 0x7e66a
  if (t.r(0x6c) != 0) {
    const std::uint32_t v = t.m.r32(t.r(0x6c));
    t.w(0x6c, list_remove(t.m, t.fb, t.r(0x6c), v));
    t.w(0xc, v);
    t.print({t.m.g(0xfa29a), t.r(0xc), t.name()});
  } else if (t.r(0x10) != 0) {
    t.w(0xc, t.r(0x10));
    t.print({t.m.g(0xfa2c2), t.r(0xc), t.name()});
  } else if (t.debug()) {
    t.w(0xc, t.r(4) + 0x6b);
  }
}

void call_label(T& t) {  // 0x7e443
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfa11e), t.name()});
    t.print({t.m.g(0xfa13b), t.m.r32(a)});
    t.print({t.m.g(0xfa155), t.m.r32(a + 4)});
  }
  if (t.m.r32(a + 4) == 0) t.print({t.m.g(0xfa195), t.m.g(0xfa184), t.m.g(0xfa16f), 0x5c7});
  const std::uint32_t target = t.r(4) + t.m.r32(a + 4);
  // 0x2b4fa ListPushBack
  const std::uint32_t node = list_node_alloc(t.m, t.fb);
  t.m.w32(node, target);
  t.m.w32(node + 8, 0);
  std::uint32_t list = t.r(0x6c);
  if (list == 0) {
    list = node;
  } else {
    std::uint32_t last = list;
    while (t.m.r32(last + 8) != 0) last = t.m.r32(last + 8);
    t.m.w32(last + 8, node);
  }
  t.w(0x6c, list);
  t.w(0x10, target);
}

void debug_note(T& t) {  // 0x7e837: only a debug line
  if (t.debug()) t.print({t.m.g(0xfa3e2)});
}

void choose_branch(T& t) {  // 0x7f70c
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfa882)});
    t.print({t.m.g(0xfa893), t.m.r32(a)});
    t.print({t.m.g(0xfa8ad), t.m.r32(a + 4)});
    t.print({t.m.g(0xfa8c7), t.m.r32(a + 0xc)});
    for (std::int32_t i = 0; i < std::int32_t(t.m.r32(a + 0xc)); ++i) {
      t.print({t.m.g(0xfa8e1), std::uint32_t(i), t.m.r32(a + 0x10 + 4 * std::uint32_t(i))});
      t.print({t.m.g(0xfa8fd), std::uint32_t(i), t.m.r32(a + 0x38 + 4 * std::uint32_t(i))});
    }
  }
  std::int32_t i = 0;
  if (t.m.r32(a) == 0x1e) i = std::int32_t(t.m.r32(t.m.g(0x18955c)));
  if (t.m.r32(a) == 0x16) i = std::int32_t(random_below(t.m, t.m.r32(a + 0xc) - 1));  // 0x281dd
  if (i < 0 || i >= std::int32_t(t.m.r32(a + 0xc))) {
    t.print({t.m.g(0xfa933), t.m.g(0xfa918)});
    t.print({t.m.g(0xfa94c), t.m.g(0xfa937), 0x905});
    const std::uint32_t r = t.fb.call(0x12e60, {});
    t.fb.call(0x1422c, {0, t.m.g(0xfa970), r});
  }
  if (t.m.r32(a + 8) == 0x21) push_return(t);
  t.w(0xc, t.r(4) + t.m.r32(a + 0x10 + 4 * std::uint32_t(i)));
}

void system_switch(T& t) {  // 0x7f8a7
  const std::uint32_t c = t.r(0xc);
  if (t.m.r32(t.m.g(0x210d9c)) != t.m.r32(t.m.r32(t.m.g(0x211380)) + 0xc)) {
    t.w(0xc, t.after(c));
    return;
  }
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfa98b)});
    t.print({t.m.g(0xfa99b), a + 0x10});
    t.print({t.m.g(0xfa9b1), t.m.r32(a + 8)});
    t.print({t.m.g(0xfa9c7), t.m.r32(a + 4)});
  }
  t.fb.call(t.m.r32(a + 0xc) != 0 ? 0x96eea : 0x96f8d, {a});
  t.w(0xc, t.after(c));
}

void jump(T& t) {  // 0x7facd
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfaa3e)});
    t.print({t.m.g(0xfaa4f), t.m.r32(a)});
    t.print({t.m.g(0xfaa65), t.m.r32(a + 4)});
    t.print({t.m.g(0xfaa7b), t.m.r32(a + 8)});
  }
  if (t.m.r32(a + 8) == 0xfffffffeu) {
    if (t.r(0x10) != 0)
      t.w(0xc, t.r(0x10));
    else
      t.print({t.m.g(0xfaa91), t.name()});
  } else {
    t.w(0xc, t.r(4) + t.m.r32(a + 4));
  }
}

void gosub(T& t) {  // 0x7fb86
  push_return(t);
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfaab3)});
    t.print({t.m.g(0xfaac8), t.m.r32(a)});
    t.print({t.m.g(0xfaade), t.m.r32(a + 4)});
    t.print({t.m.g(0xfaaf4), t.m.r32(a + 8)});
    t.print({t.m.g(0xfab0a), t.m.r32(a + 0xc)});
  }
  t.w(0xc, t.r(4) + t.m.r32(a + 4));
}

// A command token (type 1) `c`; `advance`: the table's commands move to the next token (the
// buffer and event paths do, the queue path does not).
void run_command(T& t, std::uint32_t c, bool step_in_buffer, bool advance_table) {
  const std::uint32_t sub = t.m.r32(c + 4);
  if (sub == 2) {
    next_page(t);
    if (step_in_buffer) t.w(0xc, c + 0xc);
  } else if (sub == 3) {
    previous_page(t);
    if (step_in_buffer) t.w(0xc, c + 0xc);
  } else if (sub == 10) {
    clear_events(t);
    if (step_in_buffer) t.w(0xc, c + 0xc + t.m.r32(c + 8));
  } else if (sub == 0x24) {
    stand_down(t);
    if (step_in_buffer) t.w(0xc, c + 0xc);
  } else if (sub == 0x2a) {
    return_or_restart(t);
  } else {
    t.command(c);
    if (advance_table) t.w(0xc, t.after(c));
  }
}

enum class BranchSet { Step, Queue, Event };

// A branch token (type 2) `c`; the three callers know slightly different sets.
bool run_branch(T& t, std::uint32_t c, std::uint32_t ev, BranchSet set) {
  const std::uint32_t sub = t.m.r32(c + 4);
  auto remove_event = [&] { t.m.w32(t.queue_slot(), list_remove(t.m, t.fb, t.queue(), ev)); };
  switch (sub) {
    case 1: system_switch(t); return true;
    case 4: jump(t); return true;
    case 5:
      if (set != BranchSet::Step) remove_event();
      jump(t);
      return true;
    case 6: choose_branch(t); return true;
    case 0x16:
      if (set == BranchSet::Event) return false;
      choose_branch(t);
      return true;
    case 0x1e: choose_branch(t); return true;
    case 0x21: gosub(t); return true;
    case 0x22:
      if (set != BranchSet::Step) remove_event();
      gosub(t);
      return true;
    case 0x2b:
      call_label(t);
      if (set == BranchSet::Step) t.w(0xc, t.after(c));
      return true;
    case 0x2d:
      debug_note(t);
      if (set == BranchSet::Step) t.w(0xc, t.after(c));
      return true;
    default: return false;
  }
}

}  // namespace

void tactics_event(Mem& m, Fallback& fallback, std::uint32_t context) {
  T t{m, fallback, context};
  const std::uint32_t ev = t.r(0xc);
  const std::uint32_t act = t.r(0xc) + 0xc + m.r32(ev + 8);
  m.w32(t.queue_slot(), list_push_front(m, fallback, t.queue(), ev));  // 0x2b4c5
  if (!t.condition(ev)) {
    t.w(0xc, t.after(act));
    return;
  }
  switch (m.r32(act)) {
    case 1: run_command(t, act, false, true); break;
    case 2:
      t.w(0xc, act);
      if (!run_branch(t, act, ev, BranchSet::Event)) t.print({m.g(0xfa00e), t.name()});
      break;
    default:
      t.print({m.g(0xfa039), m.r32(act)});
      t.w(0xc, t.after(act));
  }
}

void tactics_step(Mem& m, Fallback& fallback, std::uint32_t context) {
  T t{m, fallback, context};
  const std::uint32_t c = t.r(0xc);
  if (t.r(0xc) >= t.r(8)) {
    if (t.r(0x6c) != 0) {
      t.pop_return(0xf9e4c);
    } else {
      t.w(0x58, 0);
      if (t.queue() == 0) {
        t.print({m.g(0xf9e74), t.name()});
        t.w(0xc, t.r(4) + 0x6b);
      }
    }
    return;
  }
  switch (m.r32(c)) {
    case 0: tactics_event(m, fallback, context); break;
    case 1: run_command(t, c, true, true); break;
    case 2:
      if (!run_branch(t, c, 0, BranchSet::Step)) t.print({m.g(0xf9e8f), t.name()});
      break;
    case 3:
      t.w(0xc, t.after(c));
      t.w(0x58, 0);
      if (t.r(0x6c) != 0) {
        t.pop_return(0xf9eba);
      } else if (t.queue() == 0) {
        t.print({m.g(0xf9ee2), t.name()});
      }
      break;
    default:
      t.print({m.g(0xf9f28), m.r32(c), t.name()});
      t.w(0xc, t.after(c));
  }
}

void tactics_events(Mem& m, Fallback& fallback, std::uint32_t context) {
  T t{m, fallback, context};
  if (t.queue() == 0) {
    t.w(0x58, 1);
    return;
  }
  for (std::uint32_t n = t.queue(); n != 0; n = m.r32(n + 8)) {
    const std::uint32_t ev = m.r32(n);
    const std::uint32_t act = ev + m.r32(ev + 8) + 0xc;
    const std::uint32_t k = m.r32(ev + 4);
    if (k > 0x32) {
      t.print({m.g(0xf9f56), t.name()});
      return;
    }
    if (!t.condition(ev)) continue;
    switch (m.r32(act)) {
      case 2:
        t.w(0xc, act);
        if (!run_branch(t, act, ev, BranchSet::Queue)) t.print({m.g(0xf9fb8), t.name()});
        t.w(0x58, 1);
        break;
      case 1: run_command(t, act, false, false); break;
      default: t.print({m.g(0xf9fe3), t.name()});
    }
  }
}

void run_tactics(Mem& m, Fallback& fallback, std::uint32_t context) {
  T t{m, fallback, context};
  m.w32(m.g(0x210d90), t.r(0x1c));
  m.w32(m.g(0x210d9c), t.r(0x24));
  m.w32(m.g(0x210da0), m.r32(m.r32(m.g(0x210d9c)) + 0x548));
  if ((std::int32_t(m.r32(m.r32(m.g(0x210d9c)) + 0x15)) >> 24) == 2 && m.r8(m.g(0x210d95)) == 0) m.w8(m.g(0x210d94), 1);
  m.w32(m.g(0x210da4), m.r32(m.g(0x210d9c)));
  if (t.r(0x58) == 0 && t.queue() != 0) {
    if (t.debug()) t.print({m.g(0xf9de2)});  // "TACTIC> Source is queue.\n"
    t.w(0x58, 0);
    tactics_events(m, fallback, context);
  } else {
    if (t.debug()) t.print({m.g(0xf9dfc)});  // "TACTIC> Source is buffer.\n"
    do {
      t.w(0x58, 1);
      tactics_step(m, fallback, context);
    } while (m.r8(m.g(0x210d94)) != 0);
  }
  t.w(0x1c, m.r32(m.g(0x210d90)));
  if (m.r32(m.g(0x210d90)) != 0) t.print({m.g(0xf9e17)});
}

}  // namespace afu::space
