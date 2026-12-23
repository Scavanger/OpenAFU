// SPDX-License-Identifier: GPL-3.0-or-later
#include "film_player.h"
#include "hd_film.h"
#include "window_state.h"

#include "afu/fvf.h"

#include <algorithm>

namespace afu {

FilmResult play_film(SDL_Window* window, const ShowPicture& show, SDL_AudioDeviceID device, std::vector<std::uint8_t> file,
                     const FilmOptions& options) {
  FilmResult result;
  FvfDecoder film;
  if (!film.open(std::move(file))) return result;
  result.played = true;
  SDL_AudioStream* sound = nullptr;
  if (device) {
    const SDL_AudioSpec spec{SDL_AUDIO_U8, 1, 22050};
    sound = SDL_CreateAudioStream(&spec, nullptr);
    if (sound) {
      SDL_SetAudioStreamGain(sound, options.volume);
      SDL_BindAudioStream(device, sound);
    }
  }
  HdFilm* hd = options.hd;
  int hd_shown = -1;
  if (hd) hd->wait_first(500);  // (so that the film does not begin with a picture of the old kind)
  const Uint64 start = SDL_GetTicks();
  const double frame_ms = film.us_per_frame() / 1000.0;
  bool shown_any = false, more = true;
  while (more) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) { result.quit = true; more = false; }
      if (e.type == SDL_EVENT_KEY_DOWN) {
        if (e.key.key == SDLK_ESCAPE) { result.skipped = true; more = false; }  // 0x1a1c6: GetKeyAscii() == 0x1b
        if (e.key.key == SDLK_F11) afu::platform::toggle_borderless(window, e.key.repeat);
      }
    }
    if (options.skip_now && options.skip_now()) { result.skipped = true; more = false; }
    if (!more) break;
    // decode up to the frame due now (its sound goes out as it is decoded)
    const double elapsed = double(SDL_GetTicks() - start);
    bool changed = false;
    while (more && (film.frame() + 1) * frame_ms <= elapsed + frame_ms) {
      if (!film.next()) { more = false; break; }
      if (sound && !film.audio().empty()) SDL_PutAudioStreamData(sound, film.audio().data(), int(film.audio().size()));
      changed |= film.picture_changed();
    }
    const bool overlay = options.overlay_changed && options.overlay_changed(std::uint64_t(elapsed));
    changed |= overlay;
    // A video pack's picture for this moment. The film itself is decoded all the same: its sound, its length and
    // Esc are the original's, and its pictures take over should the pack's fail.
    const HdFilm::Picture* better = nullptr;
    if (hd) {
      better = hd->picture(std::min(int(elapsed * hd->per_source() / frame_ms), hd->pictures() - 1));
      if (better) {
        changed = overlay || better->index != hd_shown;
        hd_shown = better->index;
      } else if (hd_shown >= 0 || !hd->error().empty()) {
        if (options.hd_failed) options.hd_failed();
        hd = nullptr;
        changed = true;
      }
    }
    if (changed || !shown_any) {
      if (better) show(better->rgb.data(), better->width, better->height);
      else show(film.rgb().data(), 320, 200);  // the 320x200 film filled the 4:3 monitor
      shown_any = true;
      if (options.each_frame) options.each_frame();
    }
    SDL_Delay(2);
  }
  // let the last sound play out unless skipped
  if (sound && !result.skipped && !result.quit) {
    SDL_FlushAudioStream(sound);
    const Uint64 until = SDL_GetTicks() + Uint64(SDL_GetAudioStreamQueued(sound)) * 1000 / 22050 + 200;
    while (SDL_GetAudioStreamQueued(sound) > 0 && SDL_GetTicks() < until) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) result.quit = true;
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) result.skipped = true;
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11) afu::platform::toggle_borderless(window, e.key.repeat);
      }
      if (result.quit || result.skipped) break;
      SDL_Delay(5);
    }
  }
  if (sound) SDL_DestroyAudioStream(sound);
  result.ms = SDL_GetTicks() - start;
  return result;
}

}  // namespace afu
