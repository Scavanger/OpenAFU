// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "afu/dos/game_files.h"

namespace afu::language {
bool export_catalogue(const dos::GameFiles& game, const std::filesystem::path& output);
}
