// SPDX-License-Identifier: GPL-3.0-or-later
// External 3D models (glTF 2.0, preferably binary .glb) loaded into memory for the enhanced renderer.
// No graphics-card code here: ModelAsset is plain data that the renderer uploads (src/platform/
// model_renderer.*) and that tools validate. Conventions (names, axes, units) are the asset contract:
// docs/agent-notes/enhanced-models-asset-contract.md.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "afu/enhance/math.h"

namespace afu::enhance {

enum class AlphaMode { Opaque, Mask, Blend };

struct TextureRef {
  int image = -1;          // into ModelAsset::images (-1: none)
  int uv = 0;              // TEXCOORD_n
  float scale = 1;         // normalTexture.scale / occlusionTexture.strength
  int wrap_s = 10497, wrap_t = 10497;  // GL enums (REPEAT, CLAMP_TO_EDGE 33071, MIRRORED_REPEAT 33648)
  bool nearest = false;    // sampler asks for nearest filtering
  bool valid() const { return image >= 0; }
};

struct Material {
  std::string name;
  float base_colour[4] = {1, 1, 1, 1};
  float metallic = 1, roughness = 1;
  float emissive[3] = {0, 0, 0};
  float emissive_strength = 1;  // KHR_materials_emissive_strength
  AlphaMode alpha = AlphaMode::Opaque;
  float alpha_cutoff = 0.5f;
  bool double_sided = false;
  bool unlit = false;           // KHR_materials_unlit
  TextureRef base, metal_rough, normal, occlusion, emission;
  // Emission group (asset contract: material named "EM_<Group>" or extras "afu_emission"); empty: none.
  std::string emission_group;
};

struct Image {
  std::string name;
  int width = 0, height = 0;
  std::vector<std::uint8_t> rgba;  // decoded, 8 bits per channel, top row first (empty once released)
  bool srgb = true;                // used as colour (base, emissive) rather than data
  bool used_as_colour = false, used_as_data = false;
  std::size_t gpu_bytes() const;   // with a full mip chain
};

struct Primitive {
  int material = -1;  // -1: the default material
  std::vector<float> positions, normals, tangents, uv0, uv1, colours;  // 3, 3, 4, 2, 2, 4 floats per vertex
  std::vector<std::uint32_t> indices;  // triangles
  Vec3 min, max;                       // positions' bounds (mesh space)
  bool generated_normals = false, generated_tangents = false;
  std::size_t vertex_count() const { return positions.size() / 3; }
  std::size_t triangle_count() const { return indices.size() / 3; }
};

struct Mesh {
  std::string name;
  std::vector<Primitive> primitives;
};

struct Node {
  std::string name;
  int parent = -1;
  std::vector<int> children;
  int mesh = -1;
  Vec3 translation;
  Quat rotation;
  Vec3 scale{1, 1, 1};
  Mat4 rest_world;               // world matrix in the rest pose (no animation)
  int lod = -1;                  // the LOD this node belongs to (-1: every LOD)
  std::string emission_group;    // node-level emission group ("EM_<Group>" node or ancestor), overrides materials
  bool attachment = false;       // an "AP_" node (no geometry is drawn from it)
};

struct AnimationChannel {
  int node = -1;
  enum class Path { Translation, Rotation, Scale } path = Path::Translation;
  enum class Interp { Linear, Step, Cubic } interp = Interp::Linear;
  std::vector<float> times;
  std::vector<float> values;  // 3 or 4 per key (cubic: in-tangent, value, out-tangent per key)
};

struct Animation {
  std::string name;
  std::vector<AnimationChannel> channels;
  float duration = 0;
};

// A named point on the ship (asset contract: node "AP_<Kind>_<Name>").
struct Attachment {
  std::string name;   // the whole node name
  std::string kind;   // Phaser, Torpedo, Tractor, Engine, Shield, Damage, Shuttle or another word
  std::string label;  // the rest of the name
  int node = -1;
  Vec3 position;      // model space, rest pose
  Vec3 direction;     // the node's local +Y (the Blender empty's +Z arrow)
  Vec3 up;            // the node's local -Z (Blender +Y)
};

struct Lod {
  std::string name;   // "LOD0", ...
  int root = -1;      // the LOD node (-1: the whole scene, when the file has no LOD nodes)
  std::size_t triangles = 0;
};

struct ModelStats {
  std::size_t triangles = 0, vertices = 0, primitives = 0, draw_calls_lod0 = 0;
  std::size_t texture_bytes = 0, geometry_bytes = 0;  // estimated graphics-card memory
};

struct LoadOptions {
  bool decode_images = true;
  int max_texture_size = 0;   // >0: larger images are halved until they fit (texture quality)
  bool generate_tangents = true;
};

struct ModelAsset {
  std::string path;
  std::vector<Mesh> meshes;
  std::vector<Material> materials;
  std::vector<Image> images;
  std::vector<Node> nodes;
  std::vector<int> roots;
  std::vector<Animation> animations;
  std::vector<Attachment> attachments;
  std::vector<Lod> lods;              // at least one after a successful load
  std::set<std::string> emission_groups;
  Vec3 min, max;                      // LOD0's bounds in the rest pose (model space)
  ModelStats stats;
  std::vector<std::string> extensions_used, extensions_required;
  std::vector<std::string> warnings;  // problems that do not stop the model from being shown
  std::string generator;              // asset.generator (e.g. "Khronos glTF Blender I/O v4.2")

  int find_node(const std::string& name) const;
  const Attachment* find_attachment(const std::string& name) const;
  // Node world matrices for an animation time (anim < 0 or out of range: rest pose).
  void pose(std::vector<Mat4>& world, int anim, float time) const;
  // Frees decoded image pixels (after the renderer uploaded them).
  void release_pixels();
};

// Loads a .glb (or .gltf with its files beside it). False with a reason when it cannot be used;
// warnings go into the asset.
bool load_model(const std::string& path, ModelAsset& out, const LoadOptions& options, std::string& error);
bool load_model_memory(const std::vector<std::uint8_t>& bytes, const std::string& name, ModelAsset& out,
                       const LoadOptions& options, std::string& error);

// Which emission groups a pattern names: '*' matches any run of characters ("Nacelle_*").
bool name_matches(const std::string& pattern, const std::string& name);

// glTF extensions the loader understands (others used: a warning; others required: the model is refused).
const std::vector<std::string>& supported_extensions();

}  // namespace afu::enhance
