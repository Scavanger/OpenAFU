// SPDX-License-Identifier: GPL-3.0-or-later
#include "loading_screen.h"

#include <cstring>

#include "afu/ui_text.h"
#include "lcars.h"

namespace afu::platform {

using namespace lcars;

std::vector<std::uint32_t> loading_picture(int w, int h, const std::string& title, const std::string& detail) {
  std::vector<std::uint32_t> out;
  SDL_Surface* surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_XRGB8888);
  if (!surface) return out;
  SDL_Renderer* r = SDL_CreateSoftwareRenderer(surface);
  if (!r) {
    SDL_DestroySurface(surface);
    return out;
  }
  {
    const float k = float(h) / 960.0f;  // (laid out for 1280 x 960)
    Font big, small;
    const bool fonts = big.init(r, 64 * k) && small.init(r, 30 * k);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderClear(r);
    Painter p(r);
    // a frame piece above and below the words, with a short bar of segments at its end
    const float x = 160 * k, y = 360 * k, fw = float(w) - 320 * k;
    p.elbow(x, y - 40 * k, fw * 0.55f, 120 * k, 60 * k, 22 * k, 40 * k, 18 * k, kOrange, false);
    p.pill(x + fw * 0.55f + 10 * k, y - 40 * k, fw * 0.2f, 22 * k, kLilac, false, false);
    p.pill(x + fw * 0.75f + 20 * k, y - 40 * k, fw * 0.25f - 20 * k, 22 * k, kPeach, false, true);
    p.elbow(x, y + 160 * k, fw * 0.55f, 120 * k, 60 * k, 22 * k, 40 * k, 18 * k, kBlue, true);
    p.pill(x + fw * 0.55f + 10 * k, y + 258 * k, fw * 0.45f - 10 * k, 22 * k, kTan, false, true);
    if (fonts) {
      big.draw(r, afu::language::ui(title), x + 100 * k, y + 110 * k, kPeach);
      small.draw(r, afu::language::ui(detail), x + 100 * k, y + 170 * k, kLilac);
    }
  }
  SDL_RenderPresent(r);
  SDL_DestroyRenderer(r);
  out.resize(std::size_t(w) * std::size_t(h));
  for (int row = 0; row < h; ++row)
    std::memcpy(&out[std::size_t(row) * std::size_t(w)], static_cast<const std::uint8_t*>(surface->pixels) + std::size_t(row) * std::size_t(surface->pitch),
                std::size_t(w) * 4);
  for (std::uint32_t& px : out) px &= 0x00ffffffu;
  SDL_DestroySurface(surface);
  return out;
}

}  // namespace afu::platform
