// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D renderer's steps joined natively: an object goes from render_object down to the pixels
// without the original, except for the steps not native yet, which go to a Fallback.
#pragma once
#include <string>
#include <cstdint>
#include <initializer_list>

#include "afu/space/raster.h"
#include "afu/space/render3d.h"

namespace afu::space {

class Fallback {
 public:
  virtual ~Fallback() = default;
  // An original routine not native yet (program address, cdecl arguments); returns EAX.
  virtual std::uint32_t call(std::uint32_t original, std::initializer_list<std::uint32_t> args) = 0;
  // A line for openafu.log about what the battle's computer decided (why a ship left, ...).
  virtual void note(const std::string& text) { (void)text; }
};

class NativePipeline final : public RenderHost, public RasterHost {
 public:
  NativePipeline(Mem& m, Fallback& fallback) : m_(m), fallback_(fallback) {}
  std::uint32_t shade_colour(std::uint32_t normal, bool negated, const float* negated_normal, std::uint32_t colour) override;
  std::uint32_t fog_colour(std::int32_t fog, std::uint32_t colour) override;
  std::uint32_t clip(std::uint32_t style, std::int32_t& count) override;
  void prepare(std::uint32_t list, std::int32_t count) override;
  void draw(bool two_pass, std::uint32_t list, std::uint32_t colour, std::uint32_t style, std::int32_t count,
            std::uint32_t texture) override;
  void order_submeshes(std::uint32_t program) override;
  void spans(bool two_pass, std::int32_t rows) override;
  void filler(std::uint32_t original) override;

 private:
  Mem& m_;
  Fallback& fallback_;
};

}  // namespace afu::space
