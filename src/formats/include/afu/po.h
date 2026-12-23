// SPDX-License-Identifier: GPL-3.0-or-later
// Translation files in gettext's PO format (UTF-8), as Poedit and similar programs edit them.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace afu {

struct PoEntry {
  std::vector<std::string> translator;  // "# ..." lines
  std::vector<std::string> notes;       // "#. ..." lines: remarks for the translator
  std::vector<std::string> places;      // "#: ..." lines: where the text is in the game
  bool fuzzy = false;                   // to be looked at again; not used by the game
  std::string context, id, text;
};

struct PoFile {
  std::string header;  // the text of the entry with the empty id
  std::vector<PoEntry> entries;
};

// nullopt on a line that is not PO; *error then says which. Plural forms are not supported.
std::optional<PoFile> parse_po(std::string_view file, std::string* error = nullptr);
std::string write_po(const PoFile& po);

}  // namespace afu
