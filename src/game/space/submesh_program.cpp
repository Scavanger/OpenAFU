// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/submesh_program.h"

#include <cstdint>
#include <cstring>

namespace afu::space {

namespace {

constexpr std::uint32_t kIntVar = 2000, kFloatVar = 0x7d1, kInt = 0x834, kFloat = 0x835;

float as_float(std::uint32_t v) {
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
std::uint32_t bits(float f) {
  std::uint32_t v;
  std::memcpy(&v, &f, 4);
  return v;
}
// fld / fstp of a float on the x87: a signalling NaN comes back quiet.
std::uint32_t through_fpu(std::uint32_t v) {
  if ((v & 0x7f800000u) == 0x7f800000u && (v & 0x007fffffu) != 0) v |= 0x00400000u;
  return v;
}

struct Vm {
  Mem& m;
  std::uint32_t vars;
  std::uint32_t sp = 0;
  std::uint32_t slot(std::uint32_t i) { return m.g(0x260964) + 8 * i; }
  std::uint32_t type(std::uint32_t i) { return m.r32(slot(i)); }
  std::uint32_t value(std::uint32_t i) { return m.r32(slot(i) + 4); }
  void push(std::uint32_t t, std::uint32_t v) {
    m.w32(slot(sp), t);
    m.w32(slot(sp) + 4, v);
    ++sp;
  }
  std::uint32_t var(std::uint32_t i) { return m.r32(vars + 4 + 8 * i); }
  void set_var(std::uint32_t i, std::uint32_t v) { m.w32(vars + 4 + 8 * i, v); }
};

// The comparison of opcode 0x898.. on two ints / floats; true: skip the next instruction.
bool int_test(std::uint32_t op, std::int32_t x, std::int32_t y) {
  switch (op) {
    case 0x898: return x < y;
    case 0x899: return x <= y;
    case 0x89a: return x > y;
    case 0x89b: return x >= y;
    case 0x89c: return x == y;
    default: return x != y;
  }
}
bool float_test(std::uint32_t op, float x, float y) {
  const double a = x, b = y;
  switch (op) {
    case 0x898: return !(a >= b);  // jae over the skip: unordered skips
    case 0x899: return !(a > b);
    case 0x89a: return a > b;
    case 0x89b: return a >= b;
    case 0x89c: return a == b || a != a || b != b;  // ZF: equal or unordered
    default: return !(a == b || a != a || b != b);
  }
}
std::int32_t int_op(std::uint32_t op, std::int32_t x, std::int32_t y) {
  switch (op) {
    case 0x8fd: return std::int32_t(std::uint32_t(x) + std::uint32_t(y));
    case 0x8fe: return std::int32_t(std::uint32_t(x) - std::uint32_t(y));
    case 0x8ff: return std::int32_t(std::uint32_t(x) * std::uint32_t(y));
    default: return (y == 0 || (y == -1 && x == INT32_MIN)) ? x : x / y;  // the original faults there
  }
}
std::uint32_t float_op(std::uint32_t op, std::uint32_t x, std::uint32_t y) {
  const double a = as_float(x), b = as_float(y);
  switch (op) {
    case 0x8fd: return bits(float(a + b));
    case 0x8fe: return bits(float(a - b));
    case 0x8ff: return bits(float(a * b));
    default: return bits(float(a / b));
  }
}

}  // namespace

void run_submesh_program(Mem& m, std::uint32_t record, bool restore) {
  m.w32(m.g(0x260fa4), m.r32(record));
  m.w32(m.g(0x260fa8), m.r32(record + 4));
  m.w32(m.g(0x260fac), m.r32(record + 8));
  const std::uint32_t saved = m.g(0x1888a8);
  if (restore) {
    if (std::int32_t(m.r32(saved)) > 0) {
      std::uint32_t e = m.g(0x260644);
      for (;;) {
        const std::uint32_t n = m.r32(saved) - 1;
        m.w32(saved, n);
        if (n == 0xffffffffu) break;
        m.w32(m.r32(m.g(0x260fa8)) + 8 * m.r32(e) + 4, m.r32(e + 4));
        e += 8;
      }
    }
    m.w32(m.g(0x260fac), m.r32(record + 0xc));
  }
  Vm vm{m, m.r32(m.g(0x260fa8))};
  const std::uint32_t hidden = m.r32(m.g(0x260fa4));
  std::uint32_t pc = m.r32(m.g(0x260fac));
  if (m.r32(pc) != 0x904) {
    for (;;) {
      const std::uint32_t op = m.r32(pc), operand = m.r32(pc + 4);
      if (op == kIntVar || op == kFloatVar || op == kInt || op == kFloat) {
        vm.push(op, operand);
      } else if (op >= 0x898 && op <= 0x89d) {
        const std::uint32_t at = vm.type(vm.sp - 2), av = vm.value(vm.sp - 2);
        const std::uint32_t bt = vm.type(vm.sp - 1), bv = vm.value(vm.sp - 1);
        vm.sp -= 2;
        bool skip = false;
        if (at == kInt) {
          skip = int_test(op, std::int32_t(av), std::int32_t(bt == kIntVar ? vm.var(bv) : bv));
        } else if (at == kIntVar) {
          skip = int_test(op, std::int32_t(vm.var(av)), std::int32_t(bt == kIntVar ? vm.var(bv) : bv));
        } else if (at == kFloat) {
          skip = float_test(op, as_float(av), as_float(bt == kFloatVar ? vm.var(bv) : bv));
        } else if (at == kFloatVar) {
          skip = float_test(op, as_float(vm.var(av)), as_float(bt == kFloatVar ? vm.var(bv) : bv));
        }
        if (skip) pc += 8;
      } else if (op == 0x8fc) {
        const std::uint32_t t = vm.type(vm.sp - 1);
        std::uint32_t v = vm.value(vm.sp - 1);
        --vm.sp;
        if (t == kInt) v = 0u - v;
        else if (t == kFloat) v ^= 0x80000000u;
        else if (t == kIntVar) vm.set_var(v, 0u - vm.var(v));
        else if (t == kFloatVar) vm.set_var(v, through_fpu(vm.var(v) ^ 0x80000000u));
        vm.push(t, v);
      } else if (op >= 0x8fd && op <= 0x900) {
        const std::uint32_t at = vm.type(vm.sp - 2), av = vm.value(vm.sp - 2);
        const std::uint32_t bt = vm.type(vm.sp - 1), bv = vm.value(vm.sp - 1);
        vm.sp -= 2;
        if (at == kInt) {
          vm.push(at, std::uint32_t(int_op(op, std::int32_t(av), std::int32_t(bt == kIntVar ? vm.var(bv) : bv))));
        } else if (at == kIntVar) {
          vm.set_var(av, std::uint32_t(int_op(op, std::int32_t(vm.var(av)), std::int32_t(bt == kIntVar ? vm.var(bv) : bv))));
          vm.push(at, av);
        } else if (at == kFloat) {
          vm.push(at, float_op(op, av, bt == kFloatVar ? vm.var(bv) : bv));
        } else if (at == kFloatVar) {
          vm.set_var(av, float_op(op, vm.var(av), bt == kFloatVar ? vm.var(bv) : bv));
          vm.push(at, av);
        } else {
          vm.push(at, av);
        }
      } else if (op == 0x901) {
        const std::uint32_t at = vm.type(vm.sp - 2), av = vm.value(vm.sp - 2);
        const std::uint32_t bt = vm.type(vm.sp - 1), bv = vm.value(vm.sp - 1);
        vm.sp -= 2;
        if (at == kIntVar) vm.set_var(av, bt == kIntVar ? vm.var(bv) : bv);
        else if (at == kFloatVar) vm.set_var(av, bt == kFloatVar ? vm.var(bv) : bv);
      } else if (op == 0x902) {
        for (std::uint32_t n = operand; n-- > 0;) {
          m.w8(hidden + vm.value(vm.sp - 1), 1);
          --vm.sp;
        }
      } else if (op == 0x903) {
        pc += 8 * operand - 8;
      }
      const std::uint32_t next = m.r32(pc + 8);
      pc += 8;
      if (next == 0x904) break;
    }
  }
  m.w32(saved, 0);
  m.w32(m.g(0x1888a4), vm.sp);
}

}  // namespace afu::space
