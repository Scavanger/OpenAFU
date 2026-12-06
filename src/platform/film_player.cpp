// SPDX-License-Identifier: GPL-3.0-or-later
#include "film_player.h"

#include "afu/fvf.h"

namespace afu {

FilmResult play_film(SDL_Window* window, SDL_Renderer* renderer, SDL_AudioDeviceID device, std::vector<std::uint8_t> file,
                     const FilmOptions& options) {
  FilmResult result;
  FvfDecoder film;
  if (!film.open(std::move(file))) return result;
  result.played = true;
  SDL_Texture* picture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, 320, 200);
  if (!picture) return result;
  SDL_SetTextureScaleMode(picture, SDL_SCALEMODE_NEAREST);
  SDL_AudioStream* sound = nullptr;
  if (device) {
    const SDL_AudioSpec spec{SDL_AUDIO_U8, 1, 22050};
    sound = SDL_CreateAudioStream(&spec, nullptr);
    if (sound) {
      SDL_SetAudioStreamGain(sound, options.volume);
      SDL_BindAudioStream(device, sound);
    }
  }
  const Uint64 start = SDL_GetTicks();
  const double frame_ms = film.us_per_frame() / 1000.0;
  bool shown_any = false, more = true;
  while (more) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) { result.quit = true; more = false; }
      if (e.type == SDL_EVENT_KEY_DOWN) {
        if (e.key.key == SDLK_ESCAPE) { result.skipped = true; more = false; }  // 0x1a1c6: GetKeyAscii() == 0x1b
        if (e.key.key == SDLK_F11) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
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
    if (changed || !shown_any) {
      SDL_UpdateTexture(picture, nullptr, film.rgb().data(), 320 * 4);
      SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
      SDL_RenderClear(renderer);
      const SDL_FRect whole{0, 0, 640, 480};  // the 320x200 film filled the 4:3 monitor
      SDL_RenderTexture(renderer, picture, nullptr, &whole);
      SDL_RenderPresent(renderer);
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
      }
      if (result.quit || result.skipped) break;
      SDL_Delay(5);
    }
  }
  if (sound) SDL_DestroyAudioStream(sound);
  SDL_DestroyTexture(picture);
  result.ms = SDL_GetTicks() - start;
  return result;
}

}  // namespace afu
