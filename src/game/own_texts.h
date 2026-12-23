// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <span>

namespace afu::language {

struct OwnText {
  const char* context;
  const char* text;
  const char* german;  // Latin-1, as the fonts have it
};
std::span<const OwnText> own_ui_texts();  // the launcher's, combat's F1 menu's and the messages' (own_ui_texts.cpp)

}  // namespace afu::language
