// SPDX-License-Identifier: GPL-3.0-or-later
// openafu-away: the away-team screen running in the native engine (no original program code), as it
// is being built. The panel's action buttons select look, use, talk, walk; clicking in the picture
// then walks there, or looks at / uses / talks to what is under the cursor, running the game's own
// scripts (lines are shown in a box; click to go on; choices are picked by clicking one).
// 1-9 select a member of the away team.
// away_save=<number, or path to savegame.N> in openafu.ini (or AFU_SAVE) starts from that save of the
// original (a number: save\\savegame\\savegame.N next to this program).
// F11: borderless full screen. Esc: quit.
//
// Game files: the "data=" folders of openafu.ini next to this program, or the folders given on the
// command line. Screen: "away=<world>,<screen>" in openafu.ini (default 5,9: the Gatekeeper).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "afu/away/load.h"
#include "afu/away/panel.h"
#include "afu/audio.h"
#include "afu/away/ambient.h"
#include "afu/away/savegame.h"
#include "afu/away/script_host.h"
#include "afu/away/speech.h"

namespace fs = std::filesystem;

namespace {

// The sprites' sounds (.mac/.vac files or sound data inside the sprite), each on its own stream.
class SdlSounds : public afu::away::SoundPlayer {
 public:
  SdlSounds(SDL_AudioDeviceID device, std::vector<fs::path> folders) : device_(device), folders_(std::move(folders)) {}
  ~SdlSounds() override {
    for (auto& [h, s] : sounds_) if (s.stream) SDL_DestroyAudioStream(s.stream);
    if (bed_stream_) SDL_DestroyAudioStream(bed_stream_);
  }
  std::uint32_t play_file(const std::string& name, int, int volume) override {
    auto f = afu::away::find_game_file(folders_, name);
    if (!f) return 0;
    const auto dot = name.rfind('.');
    auto clip = afu::decode_audio_by_extension(*f, dot == std::string::npos ? ".mac" : name.substr(dot));
    if (!clip) return 0;
    const std::uint32_t h = add(name, std::move(*clip));
    play(h, volume);
    return h;
  }
  std::uint32_t from_data(std::vector<std::uint8_t> block, const std::string& name) override {
    // 0x239d8: +8 volume in percent, +0x10 rate, ADPCM from +0x14 (length - 0x1c)
    if (block.size() < 0x1c) return 0;
    std::int32_t percent, rate, mode;
    std::memcpy(&percent, &block[8], 4);
    std::memcpy(&mode, &block[0xc], 4);
    std::memcpy(&rate, &block[0x10], 4);
    const std::size_t n = block.size() - 0x1c;
    afu::AudioClip clip = afu::decode_audio(std::span<const std::uint8_t>(block.data() + 0x14, n), 1);
    if (rate > 4000 && rate < 50000) clip.sample_rate = rate;
    const std::uint32_t h = add(name, std::move(clip));
    sounds_[h].percent = percent;
    sounds_[h].loop = mode != 0;  // 0x239d8: mode 6 (repeating) instead of 3
    return h;
  }
  void free(std::uint32_t h) override {
    auto it = sounds_.find(h);
    if (it == sounds_.end()) return;
    if (it->second.stream) SDL_DestroyAudioStream(it->second.stream);
    sounds_.erase(it);
  }
  std::string name(std::uint32_t h) override { auto it = sounds_.find(h); return it == sounds_.end() ? std::string() : it->second.name; }
  void rewind(std::uint32_t h) override {
    if (auto it = sounds_.find(h); it != sounds_.end() && it->second.stream) { SDL_ClearAudioStream(it->second.stream); it->second.started = false; }
  }
  void play(std::uint32_t h, int volume) override {
    auto it = sounds_.find(h);
    if (it == sounds_.end() || !it->second.stream) return;
    Sound& s = it->second;
    SDL_ClearAudioStream(s.stream);
    SDL_SetAudioStreamGain(s.stream, float(volume) / 32767.0f * float(s.percent) / 100.0f);
    SDL_PutAudioStreamData(s.stream, s.clip.samples.data(), int(s.clip.samples.size() * 2));
    s.started = true;
  }
  bool playing(std::uint32_t h) override {
    auto it = sounds_.find(h);
    return it != sounds_.end() && it->second.stream && SDL_GetAudioStreamQueued(it->second.stream) > 0;
  }

  // The sound bed (0x22828's single channel): mission music once, then the screen's ambient, looped.
  void set_bed(const std::string& file, int volume, bool loop) {
    if (file == bed_name_ && bed_playing()) return;
    bed_name_ = file;
    bed_loop_ = loop;
    bed_.samples.clear();
    if (!bed_stream_) {
      const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 22050};
      bed_stream_ = SDL_CreateAudioStream(&spec, nullptr);
      if (bed_stream_ && device_) SDL_BindAudioStream(device_, bed_stream_);
    }
    if (!bed_stream_) return;
    SDL_ClearAudioStream(bed_stream_);
    auto f = afu::away::find_game_file(folders_, file);
    if (!f) return;
    auto clip = afu::decode_audio_by_extension(*f, ".rac");
    if (!clip || clip->samples.empty()) return;
    bed_ = std::move(*clip);
    if (bed_.channels == 1) {  // the stream is stereo
      std::vector<std::int16_t> st;
      for (std::int16_t v : bed_.samples) { st.push_back(v); st.push_back(v); }
      bed_.samples = std::move(st);
      bed_.channels = 2;
    }
    SDL_SetAudioStreamGain(bed_stream_, float(volume) / 32767.0f);
    SDL_PutAudioStreamData(bed_stream_, bed_.samples.data(), int(bed_.samples.size() * 2));
  }
  bool bed_playing() const { return bed_stream_ && SDL_GetAudioStreamQueued(bed_stream_) > 0; }
  const std::string& bed_name() const { return bed_name_; }
  void service() {  // keeps the repeating sounds and a looping bed going
    for (auto& [h, snd] : sounds_)
      if (snd.loop && snd.started && snd.stream && !snd.clip.samples.empty() && SDL_GetAudioStreamQueued(snd.stream) < int(snd.clip.samples.size()))
        SDL_PutAudioStreamData(snd.stream, snd.clip.samples.data(), int(snd.clip.samples.size() * 2));
    if (bed_loop_ && bed_stream_ && !bed_.samples.empty() && SDL_GetAudioStreamQueued(bed_stream_) < int(bed_.samples.size()))
      SDL_PutAudioStreamData(bed_stream_, bed_.samples.data(), int(bed_.samples.size() * 2));
  }

 private:
  struct Sound { std::string name; afu::AudioClip clip; SDL_AudioStream* stream = nullptr; int percent = 100; bool loop = false; bool started = false; };
  std::uint32_t add(const std::string& name, afu::AudioClip clip) {
    const SDL_AudioSpec spec{SDL_AUDIO_S16, clip.channels, clip.sample_rate};
    Sound s{name, std::move(clip), SDL_CreateAudioStream(&spec, nullptr)};
    if (s.stream && device_) SDL_BindAudioStream(device_, s.stream);
    const std::uint32_t h = next_++;
    sounds_[h] = std::move(s);
    return h;
  }
  SDL_AudioDeviceID device_;
  std::vector<fs::path> folders_;
  SDL_AudioStream* bed_stream_ = nullptr;
  afu::AudioClip bed_;
  std::string bed_name_;
  bool bed_loop_ = false;
  std::map<std::uint32_t, Sound> sounds_;
  std::uint32_t next_ = 1;
};

}  // namespace

int main(int argc, char** argv) {
  std::vector<fs::path> folders;
  int world = 5, screen = 9;
  fs::path save_path;  // away_save= in openafu.ini, or AFU_SAVE: start from an original save
  const char* base_c = SDL_GetBasePath();
  const fs::path base = base_c ? fs::path(base_c) : fs::current_path();
  if (std::ifstream ini(base / "openafu.ini"); ini) {
    for (std::string line; std::getline(ini, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.rfind("data=", 0) == 0) folders.emplace_back(fs::u8path(line.substr(5)));
      if (line.rfind("away=", 0) == 0) std::sscanf(line.c_str() + 5, "%d,%d", &world, &screen);
      if (line.rfind("away_save=", 0) == 0) save_path = fs::u8path(line.substr(10));
    }
  }
  for (int i = 1; i < argc; ++i) folders.emplace_back(fs::u8path(argv[i]));

  using namespace afu::away;
  if (const char* sp = SDL_getenv("AFU_SAVE")) save_path = fs::u8path(sp);
  // "away_save=2": save number 2 in the save\savegame folder next to this program
  if (const std::string n = save_path.string(); !n.empty() && n.find_first_not_of("0123456789") == std::string::npos)
    save_path = base / "save" / "savegame" / ("savegame." + n);
  std::optional<SaveGame> save;
  std::vector<CrewSpot> crew = {{kRiker, 203, 265}, {kData, 553, 109}, {kTroi, 569, 109}, {kLaForge, 583, 107}};
  if (!save_path.empty()) {
    std::ifstream in(save_path, std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    save = parse_savegame(bytes);
    if (save && save->sector >= 0 && save->sector < 0x10) {
      world = save->sector;
      screen = save->screen;
      crew.clear();
      for (const auto& rec : save->objects[0]) {
        std::int32_t id, x, y;
        std::memcpy(&id, &rec[0], 4);
        std::memcpy(&x, &rec[0x1c], 4);
        std::memcpy(&y, &rec[0x20], 4);
        crew.push_back({id, x, y});
      }
    } else {
      save.reset();  // not an away mission save
    }
  }
  auto loaded = load_room(folders, world, screen, crew, {}, false);
  if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
  // voices: the game's .vac files, 22050 Hz mono 16-bit
  SDL_AudioStream* voice = nullptr;
  if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, 22050};
    voice = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (voice) SDL_ResumeAudioStreamDevice(voice);
  }
  bool voice_playing = false;
  SDL_AudioDeviceID sound_device = voice ? SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr) : 0;
  std::unique_ptr<SdlSounds> sounds = sound_device ? std::make_unique<SdlSounds>(sound_device, folders) : nullptr;
  if (!loaded) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU away screen",
                             "Could not find the game files. Put this program next to openafu.ini (with data= lines).", nullptr);
    return 1;
  }
  LoadedRoom& r = *loaded;
  r.room.sounds = sounds.get();
  bool music_pending = !save;
  std::vector<std::uint32_t> oneshots;  // a mission start (not a loaded save) begins with the world's music
  ScriptHost host(r, world, screen);
  if (save) host.load_save(*save);
  host.setup_screen();
  std::optional<SpeechArt> art = load_speech_art(r);
  std::int32_t line_shown_at = -1;          // clock when the current line appeared
  std::optional<Actor> head;                // the speaker's head in the speech box
  std::vector<std::string> line_text;
  std::vector<std::array<int, 4>> menu_boxes;
  std::optional<Panel> panel = load_panel(r);
  // the away team (1-9 select) and what they carry
  std::vector<int> crew_ids;
  for (const CrewSpot& c : crew) crew_ids.push_back(c.who);
  int selected = 0;
  if (save)
    for (std::size_t k = 0; k < crew_ids.size(); ++k)
      if (crew_ids[k] == save->current) selected = int(k);
  host.select(crew_ids[std::size_t(selected)]);
  if (save) host.set_phaser_slot(save->phaser_slot);
  std::vector<std::int32_t> item_ids;  // the objects shown in the panel's slots
  std::int32_t held = -1;              // the item picked up from the panel (used on the next click)
  std::int32_t using_item = -1;        // the item being used while its script runs
  std::string status;                  // the status line (bottom left)
  int phaser_slot = save ? save->phaser_slot : 0;
  int item_offset = -1;                // first carried item shown (the arrows scroll); -1: the last six
  auto fill_panel = [&] {  // portrait and carried items (again after a screen change: new sprite bank)
    if (!panel) return;
    panel->items.clear();
    item_ids.clear();
    set_portrait(*panel, r, crew_ids[std::size_t(selected)]);
    if (save || !host.list_objects(0x80).empty()) {
      std::vector<std::int32_t> all;
      for (afu::script::Object* o : host.list_objects(0x80)) {  // 0x3986f, not for the communicator
        std::int32_t id;
        std::memcpy(&id, &o->m[0], 4);
        if (id != 0x7002) all.push_back(id);
      }
      if (item_offset < 0 && !all.empty()) item_offset = int(all.size()) - 6;  // 0x3986f: the last items show
      item_offset = std::clamp(item_offset, 0, std::max(0, int(all.size()) - 6));
      for (std::size_t k = std::size_t(item_offset); k < all.size() && item_ids.size() < 6; ++k) {
        add_item(*panel, r, icon_file(r, all[k]));
        item_ids.push_back(all[k]);
      }
      panel->can_scroll = all.size() > 6;
      panel->left_lit = item_offset > 0;
      panel->right_lit = item_offset + 6 < int(all.size());
      panel->has_phaser = std::find(all.begin(), all.end(), 0x7003) != all.end();
    } else {
      add_item(*panel, r, "TRICRDR.SPR");
      add_item(*panel, r, "PHASER2.SPR");
      add_item(*panel, r, "MEDKIT.SPR");
    }
  };
  fill_panel();
  if (const char* g = SDL_getenv("AFU_GOTO")) {  // tests: change to that screen of the world at the start
    host.change_screen(std::atoi(g), 0);
    host.screen_changed = false;
    fill_panel();
  }
  auto title = [&] {
    return "OpenAFU - native away-team screen (" + host.object_name(crew_ids[std::size_t(selected)]) + ")";
  };

  SDL_Window* window = SDL_CreateWindow(title().c_str(), 1280, 960, SDL_WINDOW_RESIZABLE);
  SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
  SDL_SetRenderLogicalPresentation(renderer, 640, 480, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 480);
  SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

  afu::sprite::Canvas canvas;
  std::vector<std::uint32_t> rgb(640 * 480);
  const Uint64 start = SDL_GetTicks();
  long ticks_done = 0;
  bool running = true;
  // what a click in the picture does
  auto picture_click = [&](int x, int y) {
    if (host.runner.line()) {  // a click ends the line (and its voice)
      host.runner.answer(0);
      line_shown_at = -1;
      if (voice) SDL_ClearAudioStream(voice);
      voice_playing = false;
      return;
    }
    if (host.runner.menu()) {
      for (std::size_t k = 0; k < menu_boxes.size(); ++k)
        if (x >= menu_boxes[k][0] && x < menu_boxes[k][2] && y >= menu_boxes[k][1] && y < menu_boxes[k][3]) host.runner.answer(int(k));
      return;
    }
    const int who = crew_ids[std::size_t(selected)];
    const Mode mode = panel ? panel->mode : Mode::Walk;
    const std::int32_t id = host.object_at(x - 1, y - 1);  // at the cursor's hot spot
    if (held >= 0 && id < 0) { held = -1; return; }
    // walking onto something walks to it (or to its transition square, which is then used)
    if (mode == Mode::Walk) { host.click(afu::script::kWalk, id, who, x - 1, y - 1); return; }  // the cursor's hot spot
    if (id < 0) return;
    if (held >= 0) {  // use the held item on it
      status = "Use " + host.object_name(held) + " on " + host.object_name(id);
      host.click(afu::script::kUse, id, who, x, y, held);
      using_item = held;
      held = -1;
      return;
    }
    const std::uint8_t ev = mode == Mode::Look ? afu::script::kLook : mode == Mode::Use ? afu::script::kUse : afu::script::kTalk;
    host.click(ev, id, who, x, y);
  };
  // the item slots of the panel (x 242, 296, 350, 474, 528, 582; y 427; 52x48)
  auto slot_at = [&](int x, int y) {
    static const int kX[] = {242, 296, 350, 474, 528, 582};
    for (int k = 0; k < 6; ++k)
      if (x >= kX[k] && x < kX[k] + 52 && y >= 427 && y < 475) return k < int(item_ids.size()) ? k : -1;
    return -1;
  };
  auto any_click = [&](int x, int y) {
    if (y >= 400) {
      if (!panel || host.runner.busy()) return;
      if (const int slot = slot_at(x, y); slot >= 0) {
        const std::int32_t item = item_ids[std::size_t(slot)];
        const int who = crew_ids[std::size_t(selected)];
        if (held >= 0 && held != item) { host.click(afu::script::kUse, item, who, -1, -1, held); held = -1; }  // item on item
        else if (panel->mode == Mode::Look) host.click(afu::script::kLook, item, who, -1, -1);
        else if (panel->mode == Mode::Use && held < 0) held = item;                   // picked up: used on the next click
        else held = -1;
        return;
      }
      held = -1;
      if (const int slot = phaser_slot_at(x, y); slot >= 0 && panel->has_phaser) {  // 0x38a00
        phaser_slot = slot;
        host.set_phaser_slot(slot);
        return;
      }
      if (panel->can_scroll && y >= 427 && y < 475 && x >= 413 && x < 463) {  // inventory arrows
        item_offset = std::max(0, item_offset + (x < 438 ? -1 : 1));
        fill_panel();
        return;
      }
      click(*panel, x, y);
    }
    else if (x >= 0 && x < 640 && y >= 0) picture_click(x, y);
  };
  int mouse_x = -1, mouse_y = -1;
  // for automatic checks: AFU_CLICK="ms,x,y;ms,x,y;..." clicks there after ms; AFU_SHOT="ms,file.bmp" saves the picture and quits
  struct Planned { int ms, x, y; };
  std::vector<Planned> planned;
  if (const char* c = SDL_getenv("AFU_CLICK"))
    for (const char* p = c; p && *p;) {
      Planned pl{};
      if (std::sscanf(p, "%d,%d,%d", &pl.ms, &pl.x, &pl.y) == 3) planned.push_back(pl);
      p = std::strchr(p, ';');
      if (p) ++p;
    }
  int shot_ms = -1;
  char shot_file[256] = {};
  if (const char* c = SDL_getenv("AFU_SHOT")) std::sscanf(c, "%d,%255s", &shot_ms, shot_file);
  // for checking effects against the original: AFU_FX="ms,phaser,shooter,target" or
  // "ms,beamin|beamout,id/id/..." runs the effect at ms; AFU_FXDUMP=prefix saves every changed
  // picture for 3 s after it as prefix_<game clock since the start>.bmp
  int fx_ms = -1;
  char fx_kind[16] = {}, fx_args[128] = {};
  if (const char* c = SDL_getenv("AFU_FX")) std::sscanf(c, "%d,%15[^,],%127s", &fx_ms, fx_kind, fx_args);
  const char* fx_dump = SDL_getenv("AFU_FXDUMP");
  std::int32_t fx_clock = -1;
  std::vector<std::uint32_t> last_dump;
  while (running) {
    const int now_ms = int(SDL_GetTicks() - start);
    if (fx_ms >= 0 && now_ms >= fx_ms && !host.runner.busy()) {
      fx_ms = -1;
      fx_clock = r.room.clock;
      std::vector<std::int32_t> ids;
      for (const char* p = fx_args; *p;) {
        ids.push_back(std::int32_t(std::strtol(p, nullptr, 16)));
        p = std::strpbrk(p, ",/");
        if (!p) break;
        ++p;
      }
      const std::string kind = fx_kind;
      host.runner.post([&host, kind, ids] {
        if (kind == "phaser" && ids.size() >= 2) {
          auto* a = host.object_find(ids[0]);
          auto* b = host.object_find(ids[1]);
          if (a && b) host.fab55e(a, *b);
        } else {
          std::vector<std::uint32_t> sprites;
          for (std::int32_t id : ids)
            if (auto* o = host.object_find(id)) { std::uint32_t h; std::memcpy(&h, &o->m[0xe8], 4); sprites.push_back(h); }
          host.f62be4(sprites, kind == "beamout", 0);
        }
      });
    }
    if (fx_dump && fx_clock >= 0) {
      if (r.room.clock - fx_clock > 3 * 291) running = false;
      else if (rgb != last_dump) {
        last_dump = rgb;
        SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb.data(), 640 * 4);
        SDL_SaveBMP(surf, (std::string(fx_dump) + "_" + std::to_string(r.room.clock - fx_clock) + ".bmp").c_str());
        SDL_DestroySurface(surf);
      }
    }
    for (auto& pl : planned)
      if (pl.ms >= 0 && now_ms >= pl.ms) { mouse_x = pl.x; mouse_y = pl.y; any_click(pl.x, pl.y); pl.ms = -1; }
    if (shot_ms >= 0 && now_ms >= shot_ms) {
      SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb.data(), 640 * 4);
      SDL_SaveBMP(surf, shot_file);
      SDL_DestroySurface(surf);
      running = false;
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_KEY_DOWN:
          if (e.key.key == SDLK_ESCAPE) running = false;
          if (e.key.key == SDLK_F11) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
          if (e.key.key >= SDLK_1 && e.key.key <= SDLK_9 && int(e.key.key - SDLK_1) < int(crew_ids.size()) && !host.runner.busy()) {
            selected = int(e.key.key - SDLK_1);
            if (panel) set_portrait(*panel, r, crew_ids[std::size_t(selected)]);
            host.select(crew_ids[std::size_t(selected)]);
            SDL_SetWindowTitle(window, title().c_str());
          }
          break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if (e.button.button == SDL_BUTTON_RIGHT) held = -1;
          if (e.button.button == SDL_BUTTON_LEFT) {
            float x = e.button.x, y = e.button.y;
            SDL_RenderCoordinatesFromWindow(renderer, e.button.x, e.button.y, &x, &y);
            any_click(int(x), int(y));
          }
          break;
        case SDL_EVENT_MOUSE_MOTION: {
          float x = e.motion.x, y = e.motion.y;
          SDL_RenderCoordinatesFromWindow(renderer, e.motion.x, e.motion.y, &x, &y);
          mouse_x = int(x);
          mouse_y = int(y);
          break;
        }
        default: break;
      }
    }
    // the game's timer: 72.8 ticks per second, the clock goes up 4 per tick
    const long due = long(double(SDL_GetTicks() - start) * 72.8 / 1000.0);
    for (int n = 0; ticks_done < due && n < 20; ++n, ++ticks_done) {
      r.room.clock += 4;
      update(r.room, *r.bank);
      host.tick();
      if (panel) update(*panel, r);
      if (head) {  // the head animates like the panel's portrait
        Room scratch;
        scratch.clock = r.room.clock;
        scratch.rand_state = r.room.rand_state;
        scratch.actors.push_back(std::move(*head));
        update(scratch, *r.bank);
        head = std::move(scratch.actors[0]);
      }
    }
    if (ticks_done < due) ticks_done = due;  // never fall behind more than 20 ticks
    host.runner.frame();                       // the script goes on until it waits again
    if (sounds) {  // the sound bed: the mission music, then the screen's ambient (0x3bc19 / 0x3b486)
      sounds->service();
      if (music_pending) {
        const SoundBed m = mission_music(host.current_sector(), unsigned(SDL_GetTicks()));
        if (!m.file.empty()) sounds->set_bed(m.file, m.volume, false);
        music_pending = false;
      } else {
        afu::script::Object* probe = host.object_find_loaded(0x40603);
        const SoundBed a = ambient_sound(host.current_sector(), host.current_screen(), probe && (probe->m[4] & 0x20));
        const bool music_on = sounds->bed_playing() && sounds->bed_name().find("int") != std::string::npos;
        if (!a.file.empty() && !music_on && a.file != sounds->bed_name()) sounds->set_bed(a.file, a.volume, true);
        else if (!a.file.empty() && !sounds->bed_playing()) sounds->set_bed(a.file, a.volume, true);
      }
    }
    if (host.panel_changed && !host.screen_changed) {
      host.panel_changed = false;
      for (std::size_t k = 0; k < crew_ids.size(); ++k)  // the current member may have changed (0x36f51)
        if (crew_ids[k] == host.selected_crew() && int(k) != selected) { selected = int(k); SDL_SetWindowTitle(window, title().c_str()); }
      fill_panel();
    }
    if (sounds) {  // phaser and transporter sounds, freed when done
      for (const std::string& name : host.sounds_to_play)
        if (const std::uint32_t h = sounds->play_file(name, 0, 0x7fff)) oneshots.push_back(h);
      std::erase_if(oneshots, [&](std::uint32_t h) { if (sounds->playing(h)) return false; sounds->free(h); return true; });
    }
    host.sounds_to_play.clear();
    if (host.screen_changed) {
      host.screen_changed = false;
      host.panel_changed = false;
      fill_panel();
      head.reset();
      line_shown_at = -1;
    }
    if (const Speech* line = host.runner.line()) {
      if (line_shown_at < 0) {  // a new line
        line_shown_at = r.room.clock;
        head = make_portrait(r, line->speaker, kSpeechHeadX, kSpeechHeadY);
        if (head) start_animation(*r.bank, *head, 2);  // 0x1e3d0: the head talks
        if (art) line_text = speech_lines(*art, line->text);
        voice_playing = false;
        if (voice) SDL_ClearAudioStream(voice);
        if (voice && !line->voice_file.empty())
          if (auto f = find_game_file(folders, line->voice_file))
            if (auto clip = afu::decode_audio_by_extension(*f, ".vac"); clip && !clip->samples.empty()) {
              SDL_PutAudioStreamData(voice, clip->samples.data(), int(clip->samples.size() * 2));
              voice_playing = true;
            }
      }
      // the line goes when its voice has been spoken, or after its time when it has none (0x1e3d0)
      const bool spoken = voice_playing ? SDL_GetAudioStreamQueued(voice) == 0 : r.room.clock - line_shown_at >= speech_time(line->text);
      if (spoken) { host.runner.answer(0); line_shown_at = -1; voice_playing = false; }
    } else {
      line_shown_at = -1;
    }
    draw(r.room, *r.bank, canvas);
    if (!host.runner.busy()) using_item = -1;
    if (panel) {  // health of the selected crew member, phaser marker (blinks every 0x32 ticks)
      panel->show_health = false;
      if (afu::script::Object* o = host.object_find_loaded(crew_ids[std::size_t(selected)]); o && o->phaser) {
        const auto& ph = *o->phaser;
        const int full = std::int8_t(ph[6]) > 0 ? std::int8_t(ph[6]) : 1;
        panel->health = std::max(0, int(std::int8_t(ph[7]))) * 100 / full;
        panel->stun = int(std::int8_t(ph[9])) * 100 / full;
        panel->show_health = true;
      }
      panel->phaser_slot = phaser_slot;
      panel->blink = (r.room.clock / 0x32) % 3;
    }
    if (panel) {  // the item in hand (or being used) is not in its slot
      const std::int32_t hidden = held >= 0 ? held : using_item;
      std::vector<std::uint8_t> keep;
      for (std::size_t k = 0; k < panel->items.size(); ++k) {
        keep.push_back(panel->items[k].s[afu::sprite::spr::kFlags]);
        if (k < item_ids.size() && item_ids[k] == hidden) panel->items[k].s[afu::sprite::spr::kFlags] &= std::uint8_t(~1);
      }
      draw(*panel, r, canvas);
      for (std::size_t k = 0; k < panel->items.size(); ++k) panel->items[k].s[afu::sprite::spr::kFlags] = keep[k];
    }
    menu_boxes.clear();
    if (art) {
      // the status line follows the cursor while nothing runs, and stays while a script runs
      if (!host.runner.busy() && panel) {
        status.clear();
        if (panel->has_phaser && phaser_slot_at(mouse_x, mouse_y) >= 0) {
          const int ps = phaser_slot;
          status = ps < 4 ? "Phaser on stun" : ps < 8 ? "Phaser on low setting" : ps < 12 ? "Phaser on medium setting" : "Phaser on high setting";
        }
        if (mouse_y >= 0 && mouse_y < 400) {
          const std::int32_t id = host.object_at(mouse_x - 1, mouse_y - 1);
          std::string name = id >= 0 ? host.object_name(id) : std::string();
          if (!name.empty() && name[0] == '[') name.clear();
          if (held >= 0) {
            status = "Use " + host.object_name(held) + (name.empty() ? std::string() : " on " + name);
          } else {
            const char* verb = panel->mode == Mode::Look ? "Look at " : panel->mode == Mode::Use ? "Use " : panel->mode == Mode::Talk ? "Talk to " : "Walk to ";
            if (!name.empty() || panel->mode == Mode::Walk) status = verb + name;
          }
        }
      }
      if (!status.empty()) draw_status(canvas, *art, status);
      if (host.runner.line()) {
        draw_speech(canvas, *art, line_text, head ? &*head : nullptr, *r.bank);
      } else if (const auto* menu = host.runner.menu()) {
        menu_boxes = draw_choices(canvas, *art, *menu);
      }
    }
    for (std::size_t i = 0; i < rgb.size(); ++i) {
      const afu::Rgb& c = r.palette[canvas.pixels[i]];
      rgb[i] = std::uint32_t(c.r) << 16 | std::uint32_t(c.g) << 8 | c.b;
    }
    SDL_UpdateTexture(texture, nullptr, rgb.data(), 640 * 4);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, texture, nullptr, nullptr);
    SDL_RenderPresent(renderer);
    SDL_Delay(5);
  }
  if (SDL_getenv("AFU_TRACE")) {
    for (const auto& l : host.runner.said) std::fprintf(stderr, "said [%s] %s\n", host.object_name(l.speaker).c_str(), l.text.c_str());
    for (const auto& u : host.unhandled) std::fprintf(stderr, "not connected: %s\n", u.c_str());
  }
  r.room.sounds = nullptr;
  sounds.reset();
  if (sound_device) SDL_CloseAudioDevice(sound_device);
  if (voice) SDL_DestroyAudioStream(voice);
  SDL_DestroyTexture(texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
