// SPDX-License-Identifier: GPL-3.0-or-later
#include "combat_screen.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <deque>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "afu/away/load.h"
#include "afu/engineering/screen.h"
#include "afu/script/condition.h"
#include "afu/script/results.h"
#include "afu/space/setup.h"

namespace fs = std::filesystem;

namespace {

struct WindowClosed {};

// The PC keyboard's scan codes (set 1, as the BIOS gives them) for SDL's key positions.
std::uint8_t scan_code(SDL_Scancode s) {
  static const std::uint8_t kLetters[26] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                            0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c};
  if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) return kLetters[s - SDL_SCANCODE_A];
  if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_0) return std::uint8_t(0x02 + (s - SDL_SCANCODE_1));
  if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F10) return std::uint8_t(0x3b + (s - SDL_SCANCODE_F1));
  switch (s) {
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 0x1c;
    case SDL_SCANCODE_ESCAPE: return 0x01;
    case SDL_SCANCODE_BACKSPACE: return 0x0e;
    case SDL_SCANCODE_TAB: return 0x0f;
    case SDL_SCANCODE_SPACE: return 0x39;
    case SDL_SCANCODE_MINUS: return 0x0c;
    case SDL_SCANCODE_EQUALS: return 0x0d;
    case SDL_SCANCODE_LEFTBRACKET: return 0x1a;
    case SDL_SCANCODE_RIGHTBRACKET: return 0x1b;
    case SDL_SCANCODE_BACKSLASH: return 0x2b;
    case SDL_SCANCODE_SEMICOLON: return 0x27;
    case SDL_SCANCODE_APOSTROPHE: return 0x28;
    case SDL_SCANCODE_GRAVE: return 0x29;
    case SDL_SCANCODE_COMMA: return 0x33;
    case SDL_SCANCODE_PERIOD: return 0x34;
    case SDL_SCANCODE_SLASH: case SDL_SCANCODE_KP_DIVIDE: return 0x35;
    case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
    case SDL_SCANCODE_F11: return 0x57;
    case SDL_SCANCODE_F12: return 0x58;
    case SDL_SCANCODE_INSERT: case SDL_SCANCODE_KP_0: return 0x52;
    case SDL_SCANCODE_HOME: case SDL_SCANCODE_KP_7: return 0x47;
    case SDL_SCANCODE_PAGEUP: case SDL_SCANCODE_KP_9: return 0x49;
    case SDL_SCANCODE_DELETE: case SDL_SCANCODE_KP_PERIOD: return 0x53;
    case SDL_SCANCODE_END: case SDL_SCANCODE_KP_1: return 0x4f;
    case SDL_SCANCODE_PAGEDOWN: case SDL_SCANCODE_KP_3: return 0x51;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_KP_6: return 0x4d;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_KP_4: return 0x4b;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_KP_2: return 0x50;
    case SDL_SCANCODE_UP: case SDL_SCANCODE_KP_8: return 0x48;
    case SDL_SCANCODE_KP_5: return 0x4c;
    case SDL_SCANCODE_KP_MINUS: return 0x4a;
    case SDL_SCANCODE_KP_PLUS: return 0x4e;
    default: return 0;
  }
}

// The character the BIOS gives with a key (0 for keys without one).
std::uint8_t key_char(const SDL_KeyboardEvent& k) {
  const SDL_Scancode s = k.scancode;
  const bool numpad_digit = s >= SDL_SCANCODE_KP_1 && s <= SDL_SCANCODE_KP_PERIOD;
  if (numpad_digit && !(k.mod & SDL_KMOD_NUM)) return 0;  // without Num Lock the keypad moves
  switch (s) {
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 0x0d;
    case SDL_SCANCODE_ESCAPE: return 0x1b;
    case SDL_SCANCODE_BACKSPACE: return 0x08;
    case SDL_SCANCODE_TAB: return 0x09;
    default: break;
  }
  const SDL_Keycode c = SDL_GetKeyFromScancode(s, k.mod, false);
  if (c >= 0x20 && c < 0x7f) {
    if ((k.mod & SDL_KMOD_CTRL) && std::isalpha(int(c))) return std::uint8_t(std::tolower(int(c)) - 'a' + 1);
    if (k.mod & SDL_KMOD_ALT) return 0;
    return std::uint8_t(c);
  }
  return 0;
}

class CombatScreen final : public afu::space::CombatServices {
 public:
  CombatScreen(CombatScreenIo& io, afu::space::CombatState& state) : io_(io), state_(state), start_(io.ticks()) {
    // tests: AFU_COMBATCLICK="ms,x,y;..." clicks at those times of the battle; AFU_COMBATSHOTS="prefix:ms,..."
    // saves prefix_<ms>.bmp then
    if (const char* c = SDL_getenv("AFU_COMBATCLICK"))
      for (const char* p = c; *p;) {
        int ms = 0, x = 0, y = 0;
        if (std::sscanf(p, "%d,%d,%d", &ms, &x, &y) == 3) clicks_.push_back({ms, x, y});
        const char* q = std::strchr(p, ';');
        if (!q) break;
        p = q + 1;
      }
    if (const char* c = SDL_getenv("AFU_COMBATSHOTS")) {
      std::string v = c;
      const auto colon = v.find(':');
      shots_prefix_ = v.substr(0, colon);
      for (const char* p = c + colon + 1; colon != std::string::npos && *p;) {
        shots_.push_back(std::atoi(p));
        const char* q = std::strchr(p, ',');
        if (!q) break;
        p = q + 1;
      }
    }
  }
  // the arena and the host (for the engineering room)
  afu::space::ArenaMem* arena = nullptr;
  afu::space::Fallback* fallback = nullptr;

  std::optional<std::vector<std::uint8_t>> game_file(const std::string& name) override {
    std::string base = name;
    if (auto k = base.find_last_of("\\/"); k != std::string::npos) base = base.substr(k + 1);
    auto f = afu::away::find_game_file(io_.folders, base);
    if (!f && io_.log) io_.log("combat: no game file " + name);
    return f;
  }
  std::optional<std::vector<std::uint8_t>> save_file(const std::string& name) override {
    std::string rel = name;
    if (rel.rfind(".\\", 0) == 0) rel = rel.substr(2);
    std::replace(rel.begin(), rel.end(), '\\', '/');
    std::ifstream in(io_.save_root / fs::u8path(rel), std::ios::binary);
    if (!in) return std::nullopt;
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
  }
  void present(const std::uint8_t* pixels, const std::uint8_t* palette) override {
    pump();
    frame_.assign(pixels, pixels + 640 * 480);
    draw_pointer(0x8f, 0x80);  // the game's own pointer (colours 0x8f / 0x80 of the standard palette)
    rgb_.resize(640 * 480);
    auto full = [](int v) { return std::uint32_t(v * 4 + v / 16); };  // the DAC's 6-bit levels at full range
    for (std::size_t i = 0; i < rgb_.size(); ++i) {
      const std::uint8_t* c = palette + frame_[i] * 3;
      rgb_[i] = full(c[0] & 63) << 16 | full(c[1] & 63) << 8 | full(c[2] & 63);
    }
    show();
  }
  // the original's debug lines (its monochrome screen): in the log only when AFU_MONO is set
  void mono(const std::string& text) override {
    static const bool on = SDL_getenv("AFU_MONO") != nullptr;
    if (on && io_.log) io_.log("combat: " + text);
  }
  std::uint32_t milliseconds() override { return std::uint32_t(io_.ticks() - start_); }

  afu::space::MouseState mouse() override {
    pump();
    afu::space::MouseState ms = mouse_;
    mouse_.left_downs = mouse_.right_downs = mouse_.left_ups = mouse_.right_ups = 0;
    return ms;
  }
  std::uint32_t key() override {
    pump();
    if (keys_.empty()) return 0;
    const std::uint32_t k = keys_.front();
    keys_.pop_front();
    return k;
  }

  afu::script::Object* object(std::int32_t id) override { return io_.host->object_find(id); }
  std::uint32_t evaluate(const afu::script::ConditionContext& ctx, afu::RecordImage& condition) override {
    return afu::script::evaluate_condition(*io_.host, ctx, condition);
  }
  std::uint32_t run_results(const afu::script::ConditionContext& ctx, std::vector<afu::Result>& results) override {
    return afu::script::run_results(ctx, results, [&](const afu::script::ConditionContext& c, afu::Result& r) {
      return afu::script::execute_result(*io_.host, c, r);
    });
  }
  std::uint32_t run_entries(const afu::script::ConditionContext& ctx, std::vector<afu::script::Entry>& entries) override {
    return afu::script::run_entries(*io_.host, ctx, entries, [&](const afu::script::ConditionContext& c, afu::Result& r) {
      return afu::script::execute_result(*io_.host, c, r);
    });
  }
  std::uint32_t execute(afu::script::Object* self, std::uint8_t event, std::int32_t who, std::int32_t other, std::int32_t x,
                        std::int32_t y) override {
    return io_.host->execute_event(self, event, who, other, x, y);
  }
  std::uint8_t* comm_globals() override { return io_.host->comm_globals().data(); }
  std::span<std::uint8_t> world() override { return io_.host->world_bytes(); }

  // 0x6abeb: the engineering room (the engine's own), combat waiting meanwhile
  std::uint32_t engineering() override {
    afu::engineering::ShipSystems& sh = *state_.ship;
    afu::space::read_ship(*arena, sh);
    auto pic = afu::away::find_game_file(io_.folders, "eng00a.pic");
    auto mrg = afu::away::find_game_file(io_.folders, "eng01b.mrg");
    auto f0 = afu::away::find_game_file(io_.folders, "font0.fon");
    auto f2 = afu::away::find_game_file(io_.folders, "font2.fon");
    if (io_.eng_difficulty && state_.difficulty != *io_.eng_difficulty) {  // 0x6abeb: the delegate follows the difficulty
      sh.delegate = state_.difficulty == 2 ? 0 : 1;
      *io_.eng_difficulty = state_.difficulty;
    }
    afu::engineering::Screen eng;
    if (!pic || !mrg || !afu::engineering::open_screen(eng, *pic, *mrg, f0 ? &*f0 : nullptr, f2 ? &*f2 : nullptr, sh)) {
      if (io_.log) io_.log("combat: the engineering room's files are missing");
      return 7;
    }
    if (sh.delegate)
      if (auto lv = afu::away::find_game_file(io_.folders, "level" + std::to_string(sh.d5c) + ".dat"))
        afu::engineering::apply_level(sh, *lv, sh.d5c);
    sh.offline = state_.difficulty == 0 && sh.dc0 != 0;
    std::uint8_t white = 0xff;
    for (int k = 0, best = -1; k < 256; ++k) {
      const int v = eng.palette[std::size_t(k)].r + eng.palette[std::size_t(k)].g + eng.palette[std::size_t(k)].b;
      if (v > best) { best = v; white = std::uint8_t(k); }
    }
    const std::uint32_t clock0 = arena->r32(arena->g(0x159554));
    const std::uint64_t t0 = io_.ticks();
    std::uint32_t result = 0xffffffff;
    while (result == 0xffffffff) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        SDL_ConvertEventToRenderCoordinates(io_.renderer, &e);
        if (e.type == SDL_EVENT_QUIT) throw WindowClosed{};
        if (e.type == SDL_EVENT_MOUSE_MOTION) {
          mouse_.x = std::clamp(int(e.motion.x), 0, 639);
          mouse_.y = std::clamp(int(e.motion.y), 0, 479);
        } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
          afu::engineering::mouse_down(eng, std::clamp(int(e.button.x), 0, 639), std::clamp(int(e.button.y), 0, 479));
        } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
          const int a = afu::engineering::mouse_up(eng, std::clamp(int(e.button.x), 0, 639), std::clamp(int(e.button.y), 0, 479));
          if (a == 1) result = 0;  // BRIDGE
          if (a == 2) result = 7;  // TACTICAL: back to combat
        } else if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11) {
          SDL_SetWindowFullscreen(io_.window, !(SDL_GetWindowFlags(io_.window) & SDL_WINDOW_FULLSCREEN));
        }
      }
      const std::int32_t clock = std::int32_t(clock0 + std::uint32_t((io_.ticks() - t0) * 728 / 10000) * 4);
      afu::engineering::mouse_move(eng, mouse_.x, mouse_.y);
      afu::engineering::step(eng, clock);
      sh.voices.clear();
      if (sh.game_over) result = 0x1fe;
      frame_ = eng.canvas.pixels;
      frame_.resize(640 * 480);
      draw_pointer(white, 0);
      rgb_.resize(640 * 480);
      auto full = [](int v) { return std::uint32_t(v | v >> 6); };
      for (std::size_t i = 0; i < rgb_.size(); ++i) {
        const afu::Rgb& c = eng.palette[frame_[i]];
        rgb_[i] = full(c.r) << 16 | full(c.g) << 8 | full(c.b);
      }
      show();
    }
    mouse_.buttons = 0;
    mouse_.left_downs = mouse_.right_downs = mouse_.left_ups = mouse_.right_ups = 0;
    afu::space::write_ship(*arena, *fallback, sh);
    return result;
  }

 private:
  void draw_pointer(std::uint8_t white, std::uint8_t black) {
    static const char* kArrow[16] = {"WW", "WBW", "WBBW", "WBBBW", "WBBBBW", "WBBBBBW", "WBBBBBBW", "WBBBBBBBW",
                                     "WBBBBBBBBW", "WBBBBBWWWWW", "WBBWBBW", "WBW.WBBW", "WW..WBBW", ".....WBBW",
                                     ".....WBBW", "......WWW"};
    for (int y = 0; y < 16; ++y)
      for (int x = 0; kArrow[y][x]; ++x) {
        const int px = mouse_.x + x, py = mouse_.y + y;
        if (kArrow[y][x] == '.' || px < 0 || py < 0 || px >= 640 || py >= 480) continue;
        frame_[std::size_t(py * 640 + px)] = kArrow[y][x] == 'W' ? white : black;
      }
  }
  void show() {
    const int now = int(io_.ticks() - start_);
    for (auto it = shots_.begin(); it != shots_.end();)
      if (*it <= now) {
        if (SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb_.data(), 640 * 4)) {
          SDL_SaveBMP(surf, (shots_prefix_ + "_" + std::to_string(*it) + ".bmp").c_str());
          SDL_DestroySurface(surf);
        }
        it = shots_.erase(it);
      } else {
        ++it;
      }
    SDL_UpdateTexture(io_.texture, nullptr, rgb_.data(), 640 * 4);
    SDL_SetRenderDrawColor(io_.renderer, 0, 0, 0, 255);
    SDL_RenderClear(io_.renderer);
    SDL_RenderTexture(io_.renderer, io_.texture, nullptr, nullptr);
    SDL_RenderPresent(io_.renderer);
  }
  void pump() {
    const int now = int(io_.ticks() - start_);
    for (auto& c : clicks_) {
      if (c[0] < 0 || now < c[0]) continue;
      SDL_Event e{};
      e.type = SDL_EVENT_MOUSE_MOTION;
      mouse_.x = c[1];
      mouse_.y = c[2];
      SDL_Event d{};
      d.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
      d.button.button = SDL_BUTTON_LEFT;
      d.button.down = true;
      SDL_Event u = d;
      u.type = SDL_EVENT_MOUSE_BUTTON_UP;
      u.button.down = false;
      // pushed as window events: positions in window pixels
      float wx = 0, wy = 0;
      SDL_RenderCoordinatesToWindow(io_.renderer, float(c[1]), float(c[2]), &wx, &wy);
      d.button.x = u.button.x = wx;
      d.button.y = u.button.y = wy;
      d.button.windowID = u.button.windowID = SDL_GetWindowID(io_.window);
      SDL_PushEvent(&d);
      pending_up_ = u;
      up_at_ = now + 100;
      c[0] = -1;
    }
    if (up_at_ >= 0 && now >= up_at_) {
      SDL_PushEvent(&pending_up_);
      up_at_ = -1;
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      SDL_ConvertEventToRenderCoordinates(io_.renderer, &e);
      switch (e.type) {
        case SDL_EVENT_QUIT: throw WindowClosed{};
        case SDL_EVENT_MOUSE_MOTION:
          mouse_.x = std::clamp(int(e.motion.x), 0, 639);
          mouse_.y = std::clamp(int(e.motion.y), 0, 479);
          break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
          const bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
          mouse_.x = std::clamp(int(e.button.x), 0, 639);
          mouse_.y = std::clamp(int(e.button.y), 0, 479);
          const std::uint32_t bit = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 0;
          if (!bit) break;
          if (down) {
            mouse_.buttons |= bit;
            (bit == 1 ? mouse_.left_downs : mouse_.right_downs)++;
            mouse_.down_x = mouse_.x;
            mouse_.down_y = mouse_.y;
          } else {
            mouse_.buttons &= ~bit;
            (bit == 1 ? mouse_.left_ups : mouse_.right_ups)++;
          }
          break;
        }
        case SDL_EVENT_KEY_DOWN: {
          if (e.key.key == SDLK_F11) {  // borderless full screen, as everywhere in the program
            SDL_SetWindowFullscreen(io_.window, !(SDL_GetWindowFlags(io_.window) & SDL_WINDOW_FULLSCREEN));
            break;
          }
          const std::uint8_t scan = scan_code(e.key.scancode);
          if (scan == 0) break;
          std::uint32_t shift = 0;
          if (e.key.mod & SDL_KMOD_RSHIFT) shift |= 1;
          if (e.key.mod & SDL_KMOD_LSHIFT) shift |= 2;
          if (e.key.mod & SDL_KMOD_CTRL) shift |= 4;
          if (e.key.mod & SDL_KMOD_ALT) shift |= 8;
          if (keys_.size() < 16) keys_.push_back((std::uint32_t(scan) << 8 | key_char(e.key)) << 16 | shift);
          break;
        }
        default: break;
      }
    }
  }

  CombatScreenIo& io_;
  afu::space::CombatState& state_;
  std::uint64_t start_;
  afu::space::MouseState mouse_;
  std::deque<std::uint32_t> keys_;
  std::vector<std::uint8_t> frame_;
  std::vector<std::uint32_t> rgb_;
  std::vector<std::array<int, 3>> clicks_;
  SDL_Event pending_up_{};
  int up_at_ = -1;
  std::vector<int> shots_;
  std::string shots_prefix_;
};

}  // namespace

int run_combat(CombatScreenIo& io, afu::space::CombatState& state, const std::vector<std::uint8_t>& program) {
  if (program.empty()) throw std::runtime_error("STTNG.OVL was not found among the game's files");
  CombatScreen screen(io, state);
  afu::space::ArenaMem m;
  afu::space::CombatHost host(m, screen);
  screen.arena = &m;
  screen.fallback = &host;
  host.on_missing = [&](std::uint32_t a, const std::vector<std::uint32_t>&) {
    if (io.log) {
      char t[64];
      std::snprintf(t, sizeof t, "combat: routine %x not supplied", a);
      io.log(t);
    }
  };
  SDL_SetRenderVSync(io.renderer, 1);
  int room = -1;
  try {
    afu::space::build_arena(m, host, program, state);
    room = int(afu::space::combat_room(m, host, afu::space::kCombatEsp));
    host.finish();
    afu::space::read_back(m, state);
  } catch (WindowClosed&) {
    host.finish();
    room = -1;
  } catch (afu::space::ArenaFault& f) {
    host.finish();
    SDL_SetRenderVSync(io.renderer, 0);
    char t[96];
    std::snprintf(t, sizeof t, "combat stopped: memory %08x outside the arena (%s)", f.address, f.write ? "write" : "read");
    throw std::runtime_error(t);
  } catch (...) {
    SDL_SetRenderVSync(io.renderer, 0);
    throw;
  }
  SDL_SetRenderVSync(io.renderer, 0);
  return room;
}
