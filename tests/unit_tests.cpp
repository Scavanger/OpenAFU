// SPDX-License-Identifier: GPL-3.0-or-later
// Tests that need no game files.
#include <cstdio>
#include <vector>

#include "afu/audio.h"
#include "afu/away/script_host.h"
#include "afu/background.h"
#include "afu/game.h"
#include "afu/palette.h"
#include "afu/script/condition.h"
#include "afu/script/layout.h"
#include "sha256.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main() {
  // SHA-256 of "abc"
  const std::uint8_t abc[3] = {'a', 'b', 'c'};
  CHECK(sha::sha256_hex(abc, 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  afu::Game g;
  g.tick();
  CHECK(g.ticks() == 1);

  // Palette: 6-bit values scale by 4.
  std::vector<std::uint8_t> pal(384, 0);
  pal[0] = 63; pal[1] = 1; pal[2] = 0;
  auto p = afu::parse_half_palette(pal);
  CHECK(p && (*p)[0].r == 252 && (*p)[0].g == 4 && (*p)[0].b == 0);
  CHECK(!afu::parse_half_palette(std::span<const std::uint8_t>(pal.data(), 383)));

  // Audio: a zero byte decodes to two samples; the first is the low nibble.
  const std::uint8_t one[1] = {0x00};
  auto a = afu::decode_audio(one, 1);
  CHECK(a.samples.size() == 2);
  // nibble 0 from state (0, step 7): diff = 7>>3 = 0 -> sample 0
  CHECK(a.samples[0] == 0);
  CHECK(!afu::decode_audio_by_extension(one, ".wav"));
  CHECK(afu::decode_audio_by_extension(one, ".RAC")->channels == 2);

  // Background: unsupported size is rejected.
  std::vector<std::uint8_t> small(100, 0);
  afu::HalfPalette gp{};
  CHECK(!afu::parse_background(small, gp));

  // B3: evaluate_condition HowClose passes full ConditionContext to walk_to, and ScriptHost::walk_to queues the action.
  {
    afu::away::LoadedRoom lr;
    lr.room.background.assign(640 * 480, 1);
    afu::away::ScriptHost sh(lr, 4, 10);
    sh.runner.auto_answer = true;

    afu::script::Object target, actor;
    std::int32_t tid = 0x40101, aid = 5, tx = 400, ty = 200, ax = 100, ay = 200;
    std::memcpy(&target.m[afu::script::obj::kId], &tid, 4);
    std::memcpy(&target.m[afu::script::obj::kWorldX], &tx, 4);
    std::memcpy(&target.m[afu::script::obj::kWorldY], &ty, 4);
    std::memcpy(&actor.m[afu::script::obj::kId], &aid, 4);
    std::memcpy(&actor.m[afu::script::obj::kWorldX], &ax, 4);
    std::memcpy(&actor.m[afu::script::obj::kWorldY], &ay, 4);

    afu::script::ConditionContext ctx;
    ctx.self = &target;
    ctx.event = afu::script::kUse;
    ctx.who = aid;
    ctx.other = 0x7001;
    ctx.x = tx;
    ctx.y = ty;
    sh.walk_to(ctx, tx, ty);
    CHECK(sh.events().queue0.size() == 1);
    if (!sh.events().queue0.empty()) {
      const auto& q = sh.events().queue0.front().ctx;
      CHECK(q.self == &target && q.event == afu::script::kUse && q.who == aid && q.other == 0x7001);
    }

    // B2: ^n console text must not open a speech dialog box.
    sh.talk(4, target, 5, "^0", -1, -1, -1);
    CHECK(sh.runner.said.empty());

    // Mask sprite (kWinFlags2 & 2) must be ignored by object_at (0x37607).
    afu::away::Actor mask_actor;
    mask_actor.s[afu::sprite::spr::kFlags] = afu::sprite::spr::kVisible;
    mask_actor.s[afu::sprite::spr::kWinFlags2] = 2;  // SETF 0x20: non-clickable mask
    std::int16_t mx = 100, my = 100, mw = 60, mh = 60;
    std::memcpy(&mask_actor.s[afu::sprite::spr::kX], &mx, 2);
    std::memcpy(&mask_actor.s[afu::sprite::spr::kY], &my, 2);
    std::memcpy(&mask_actor.s[afu::sprite::spr::kShownW], &mw, 2);
    std::memcpy(&mask_actor.s[afu::sprite::spr::kShownH], &mh, 2);
    lr.room.actors.push_back(mask_actor);
    const std::uint32_t mhnd = afu::away::ScriptHost::sprite_handle(lr.room.actors.size() - 1);
    afu::script::Object mask_obj;
    std::int32_t mid = 0x40210, sk = 1, neg1 = -1;
    std::memcpy(&mask_obj.m[afu::script::obj::kId], &mid, 4);
    mask_obj.m[afu::script::obj::kScreen] = 10;
    std::memcpy(&mask_obj.m[0x1c], &neg1, 4);
    std::memcpy(&mask_obj.m[0x20], &neg1, 4);
    std::memcpy(&mask_obj.m[0x3e], &mw, 2);
    std::memcpy(&mask_obj.m[0x40], &mh, 2);
    std::memcpy(&mask_obj.m[0xe8], &mhnd, 4);
    std::memcpy(&mask_obj.m[0xec], &sk, 4);
    sh.list_append(0x90, mask_obj);
    CHECK(sh.object_at(100, 80) == -1);
    lr.room.actors.back().s[afu::sprite::spr::kWinFlags2] = 0;
    CHECK(sh.object_at(100, 80) == mid);
    // Non-sprite shooter (e.g. Chodak probe 'gun port', 0x4060d): fab55e (0xab55e / 0x41b53)
    // must still fire the beam and play c_phaser.mac rather than returning early when sprite == 0.
    struct MockSounds final : afu::away::SoundPlayer {
      std::vector<std::string> played;
      std::uint32_t play_file(const std::string& name, int, int) override {
        played.push_back(name);
        return std::uint32_t(played.size());
      }
      std::uint32_t from_data(std::vector<std::uint8_t>, const std::string&) override { return 0; }
      void free(std::uint32_t) override {}
      std::string name(std::uint32_t) override { return {}; }
      void rewind(std::uint32_t) override {}
      void play(std::uint32_t, int) override {}
      bool playing(std::uint32_t) override { return false; }
    } mock_sounds;
    lr.room.sounds = &mock_sounds;

    afu::script::Object gun_port;
    std::int32_t gid = 0x4060d, gx = 150, gy = 186, zero = 0;
    std::int16_t neg1_16 = -1;
    std::memcpy(&gun_port.m[afu::script::obj::kId], &gid, 4);
    std::memcpy(&gun_port.m[afu::script::obj::kWorldX], &gx, 4);
    std::memcpy(&gun_port.m[afu::script::obj::kWorldY], &gy, 4);
    std::memcpy(&gun_port.m[0x1c], &neg1, 4);
    std::memcpy(&gun_port.m[0x20], &neg1, 4);
    std::memcpy(&gun_port.m[0x3e], &neg1_16, 2);
    std::memcpy(&gun_port.m[0x40], &neg1_16, 2);
    std::memcpy(&gun_port.m[0xe8], &zero, 4);
    std::memcpy(&gun_port.m[0xec], &zero, 4);

    sh.runner.auto_answer = false;
    bool beam_seen = false;
    int max_stage = -1;
    sh.runner.post([&] { sh.fab55e(&gun_port, actor); });
    for (int step = 0; step < 300 && sh.runner.busy(); ++step) {
      lr.room.clock += 4;
      sh.runner.frame();
      if (sh.phaser.on) {
        beam_seen = true;
        if (sh.phaser.stage > max_stage) max_stage = sh.phaser.stage;
      }
    }
    CHECK(!sh.runner.busy());
    CHECK(beam_seen && max_stage == 15);
    CHECK(sh.phaser.x1 == gx && sh.phaser.y1 == gy);
    CHECK(sh.phaser.x0 == ax && sh.phaser.y0 == ay);
    CHECK(mock_sounds.played.size() == 1 && mock_sounds.played[0] == "c_phaser.mac");
    lr.room.sounds = nullptr;
  }

  if (failures) return 1;
  std::puts("ok");
  return 0;
}
