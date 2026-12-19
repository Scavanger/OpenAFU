// SPDX-License-Identifier: GPL-3.0-or-later
// afu-asset-check [path ...]: checks enhancement assets and prints a report (exit 1 on errors).
// With "--make-test-assets <folder>" writes the procedural test ship and scene into <folder>.
#include <cstdio>
#include <cstring>

#include "afu/enhance/asset_check.h"
#include "afu/enhance/test_ship.h"

int main(int argc, char** argv) {
  if (argc >= 3 && std::strcmp(argv[1], "--make-test-assets") == 0) {
    std::string err;
    if (!afu::enhance::write_test_enhancements(argv[2], err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    std::printf("test ship and scene written to %s\n", argv[2]);
    return 0;
  }
  if (argc < 2) {
    std::fprintf(stderr, "usage: afu-asset-check <Enhancements folder | ship folder | model.glb | ship.json | scene.json> ...\n"
                         "       afu-asset-check --make-test-assets <Enhancements folder>\n");
    return 2;
  }
  int errors = 0;
  for (int i = 1; i < argc; ++i) {
    afu::enhance::CheckReport r;
    afu::enhance::check_path(argv[i], r);
    std::fputs(r.text().c_str(), stdout);
    errors += r.errors;
  }
  return errors ? 1 : 0;
}
