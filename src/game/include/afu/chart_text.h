// SPDX-License-Identifier: GPL-3.0-or-later
// The star charts' texts in the language pack's language. The game puts most of them together from parts
// ("It possesses 3 planets, none of which ..."), in an order that does not suit other languages. So the finished
// English text is recognised sentence by sentence, and a pack translates whole sentences with placeholders.
#pragma once
#include <span>
#include <string>

namespace afu::language {

// The sentences, as a pack has them under the context "chart".
std::span<const char* const> chart_sentences();

// A chart text or name as it is shown; without a translation, as it is. Only for display: the ship's state and the
// sensor records (both saved) keep the original.
std::string chart(const std::string& text);

}  // namespace afu::language
