// SPDX-License-Identifier: GPL-3.0-or-later
// A procedural test ship written as a real .glb (original geometry and textures made by code, no
// third-party art), used to validate the loader, the renderer and the tools until the production
// Enterprise-D models exist. It follows the asset contract: metres, +Y up, +Z forward, LOD0..LOD2,
// "EM_" emission groups, "AP_" attachment points, a transform animation, mask and blend materials.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace afu::enhance {

struct TestShipOptions {
  int detail = 48;              // segments around LOD0's round parts
  int texture_size = 256;
  bool lods = true;             // LOD0, LOD1, LOD2 (else one LOD, no LOD nodes)
  bool attachments = true;
  bool animation = true;
  bool tangents = false;        // write TANGENT (else the loader works them out)
};

std::vector<std::uint8_t> make_test_ship_glb(const TestShipOptions& options = {});
// A matching ship.json and a demonstration scene for the test ship (folder name "Test-Ship").
std::string test_ship_config_json();
std::string test_cinematic_json();
// Writes Enhancements/Models/Test-Ship/{ship.json,tactical.glb,cinematic.glb} and
// Enhancements/Cinematics/test_flyby.json under root. False with a reason on failure.
bool write_test_enhancements(const std::string& root, std::string& error);

}  // namespace afu::enhance
