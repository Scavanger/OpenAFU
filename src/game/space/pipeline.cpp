// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/pipeline.h"

#include "afu/space/clip.h"
#include "afu/space/emit.h"
#include "afu/space/submesh_program.h"

namespace afu::space {

std::uint32_t NativePipeline::shade_colour(std::uint32_t normal, bool negated, const float* nn, std::uint32_t colour) {
  float n[3];
  if (negated) {
    n[0] = nn[0];
    n[1] = nn[1];
    n[2] = nn[2];
  } else {
    m_.rfv(normal, n, 3);
  }
  return space::shade_colour(m_, n, colour);
}
std::uint32_t NativePipeline::fog_colour(std::int32_t fog, std::uint32_t colour) { return space::fog_colour(m_, fog, colour); }
std::uint32_t NativePipeline::clip(std::uint32_t style, std::int32_t& count) { return clip_polygon(m_, style, count); }
void NativePipeline::prepare(std::uint32_t list, std::int32_t count) { grow_screen_box(m_, list, count); }
void NativePipeline::draw(bool two_pass, std::uint32_t list, std::uint32_t colour, std::uint32_t style, std::int32_t count,
                          std::uint32_t texture) {
  draw_polygon(m_, *this, two_pass, list, colour, style, count, std::int32_t(texture));
}
void NativePipeline::order_submeshes(std::uint32_t program) { run_submesh_program(m_, program, true); }  // 0xc7d84
void NativePipeline::spans(bool two_pass, std::int32_t rows) {
  if (two_pass) fill_triangle_no_depth(m_, *this, rows);  // 0xbe0ac
  else fill_triangle(m_, *this, rows);
}
void NativePipeline::filler(std::uint32_t original) { fallback_.call(original, {}); }

}  // namespace afu::space
