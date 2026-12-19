// SPDX-License-Identifier: GPL-3.0-or-later
// glTF 2.0 loading with cgltf (MIT, src/third_party/cgltf.h) and image decoding with stb_image
// (public domain / MIT, src/third_party/stb_image.h).
#include "afu/enhance/model_asset.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>

#include "afu/enhance/image_io.h"
#include "afu/enhance/json.h"

#define CGLTF_IMPLEMENTATION
#include "../third_party/cgltf.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_PSD
#define STBI_NO_GIF
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_NO_TGA
#define STBI_NO_BMP
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "../third_party/stb_image.h"
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

namespace afu::enhance {

namespace {

// Blender names duplicates "Name.001": the suffix is ignored when names are matched.
std::string base_name(const std::string& n) {
  const std::size_t dot = n.rfind('.');
  if (dot != std::string::npos && dot + 4 == n.size() && std::isdigit(static_cast<unsigned char>(n[dot + 1])) &&
      std::isdigit(static_cast<unsigned char>(n[dot + 2])) && std::isdigit(static_cast<unsigned char>(n[dot + 3])))
    return n.substr(0, dot);
  return n;
}

bool starts_with(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

int lod_number(const std::string& name) {
  const std::string b = base_name(name);
  if (b.size() < 4 || b.size() > 5) return -1;
  if (std::toupper(static_cast<unsigned char>(b[0])) != 'L' || std::toupper(static_cast<unsigned char>(b[1])) != 'O' ||
      std::toupper(static_cast<unsigned char>(b[2])) != 'D')
    return -1;
  int n = 0;
  for (std::size_t k = 3; k < b.size(); ++k) {
    if (!std::isdigit(static_cast<unsigned char>(b[k]))) return -1;
    n = n * 10 + (b[k] - '0');
  }
  return n;
}

std::string group_from(const std::string& name) {
  const std::string b = base_name(name);
  return starts_with(b, "EM_") ? b.substr(3) : std::string();
}

void halve(std::vector<std::uint8_t>& px, int& w, int& h) {
  const int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
  std::vector<std::uint8_t> out(std::size_t(nw) * nh * 4);
  for (int y = 0; y < nh; ++y)
    for (int x = 0; x < nw; ++x)
      for (int c = 0; c < 4; ++c) {
        int sum = 0, n = 0;
        for (int dy = 0; dy < 2; ++dy)
          for (int dx = 0; dx < 2; ++dx) {
            const int sx = std::min(w - 1, x * 2 + dx), sy = std::min(h - 1, y * 2 + dy);
            sum += px[(std::size_t(sy) * w + sx) * 4 + c];
            ++n;
          }
        out[(std::size_t(y) * nw + x) * 4 + c] = std::uint8_t((sum + n / 2) / n);
      }
  px.swap(out);
  w = nw;
  h = nh;
}

Vec3 v3(const float* p) { return {p[0], p[1], p[2]}; }

void generate_flat_normals(Primitive& p) {
  // glTF: no normals means flat shading. Each triangle gets its own corners.
  Primitive q;
  q.material = p.material;
  const std::size_t tris = p.indices.size() / 3;
  auto copy = [&](const std::vector<float>& from, std::vector<float>& to, int n) {
    if (from.empty()) return;
    to.reserve(tris * 3 * n);
    for (std::uint32_t i : p.indices)
      for (int k = 0; k < n; ++k) to.push_back(from[std::size_t(i) * n + k]);
  };
  copy(p.positions, q.positions, 3);
  copy(p.uv0, q.uv0, 2);
  copy(p.uv1, q.uv1, 2);
  copy(p.colours, q.colours, 4);
  copy(p.tangents, q.tangents, 4);
  q.normals.resize(q.positions.size());
  for (std::size_t t = 0; t < tris; ++t) {
    const Vec3 a = v3(&q.positions[t * 9]), b = v3(&q.positions[t * 9 + 3]), c = v3(&q.positions[t * 9 + 6]);
    const Vec3 n = normalized(cross(b - a, c - a));
    for (int k = 0; k < 3; ++k) {
      q.normals[t * 9 + k * 3] = n.x;
      q.normals[t * 9 + k * 3 + 1] = n.y;
      q.normals[t * 9 + k * 3 + 2] = n.z;
    }
  }
  q.indices.resize(tris * 3);
  for (std::size_t i = 0; i < q.indices.size(); ++i) q.indices[i] = std::uint32_t(i);
  q.min = p.min;
  q.max = p.max;
  q.generated_normals = true;
  p = std::move(q);
}

// Per-vertex tangents from the texture coordinates (Lengyel's method, Gram-Schmidt, handedness in w).
// Exporting tangents from Blender (MikkTSpace) is preferred; this is the fallback.
void generate_tangents(Primitive& p, const std::vector<float>& uv) {
  const std::size_t n = p.vertex_count();
  std::vector<Vec3> tan(n), bit(n);
  for (std::size_t t = 0; t + 2 < p.indices.size(); t += 3) {
    const std::uint32_t i0 = p.indices[t], i1 = p.indices[t + 1], i2 = p.indices[t + 2];
    const Vec3 p0 = v3(&p.positions[i0 * 3]), p1 = v3(&p.positions[i1 * 3]), p2 = v3(&p.positions[i2 * 3]);
    const float u0 = uv[i0 * 2], v0 = uv[i0 * 2 + 1], u1 = uv[i1 * 2], v1 = uv[i1 * 2 + 1], u2 = uv[i2 * 2], v2 = uv[i2 * 2 + 1];
    const Vec3 e1 = p1 - p0, e2 = p2 - p0;
    const float du1 = u1 - u0, dv1 = v1 - v0, du2 = u2 - u0, dv2 = v2 - v0;
    const float det = du1 * dv2 - du2 * dv1;
    if (std::fabs(det) < 1e-20f) continue;
    const float r = 1.0f / det;
    const Vec3 sdir = (e1 * dv2 - e2 * dv1) * r, tdir = (e2 * du1 - e1 * du2) * r;
    for (std::uint32_t i : {i0, i1, i2}) { tan[i] += sdir; bit[i] += tdir; }
  }
  p.tangents.resize(n * 4);
  for (std::size_t i = 0; i < n; ++i) {
    const Vec3 nn = v3(&p.normals[i * 3]);
    Vec3 t = normalized(tan[i] - nn * dot(nn, tan[i]));
    if (length(t) < 0.5f) {  // no usable texture direction: any perpendicular
      t = normalized(cross(nn, std::fabs(nn.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
    }
    const float w = dot(cross(nn, t), bit[i]) < 0 ? -1.0f : 1.0f;
    p.tangents[i * 4] = t.x;
    p.tangents[i * 4 + 1] = t.y;
    p.tangents[i * 4 + 2] = t.z;
    p.tangents[i * 4 + 3] = w;
  }
  p.generated_tangents = true;
}

int wrap_of(cgltf_wrap_mode w) { return int(w) == 0 ? 10497 : int(w); }

struct Loader {
  const cgltf_data* data;
  ModelAsset& out;
  const LoadOptions& opt;
  std::string base_dir;
  std::string error;
  std::vector<std::string> tangents_made;  // meshes whose tangents were worked out (one warning for all)

  int index_of(const cgltf_image* img) const { return img ? int(img - data->images) : -1; }

  TextureRef texture(const cgltf_texture_view& tv, bool colour, const std::string& what, const std::string& material) {
    TextureRef r;
    if (!tv.texture) return r;
    const cgltf_image* img = tv.texture->image;
    if (!img) {
      out.warnings.push_back("material \"" + material + "\": " + what + " texture has no image this loader can read (KTX2/Basis are not supported)");
      return r;
    }
    r.image = index_of(img);
    r.uv = tv.texcoord;
    r.scale = tv.scale;
    if (tv.has_transform)
      out.warnings.push_back("material \"" + material + "\": " + what + " uses KHR_texture_transform, which is ignored (apply it in Blender before exporting)");
    if (const cgltf_sampler* s = tv.texture->sampler) {
      r.wrap_s = wrap_of(s->wrap_s);
      r.wrap_t = wrap_of(s->wrap_t);
      r.nearest = int(s->mag_filter) == 9728;
    }
    Image& im = out.images[std::size_t(r.image)];
    (colour ? im.used_as_colour : im.used_as_data) = true;
    return r;
  }

  bool images() {
    out.images.resize(data->images_count);
    for (cgltf_size i = 0; i < data->images_count; ++i) {
      const cgltf_image& src = data->images[i];
      Image& im = out.images[i];
      im.name = src.name ? src.name : (src.uri && std::strncmp(src.uri, "data:", 5) != 0 ? src.uri : "image " + std::to_string(i));
      if (!opt.decode_images) continue;
      const std::uint8_t* bytes = nullptr;
      std::size_t size = 0;
      std::vector<std::uint8_t> file;
      void* decoded64 = nullptr;
      if (src.buffer_view) {
        bytes = cgltf_buffer_view_data(src.buffer_view);
        size = src.buffer_view->size;
      } else if (src.uri && std::strncmp(src.uri, "data:", 5) == 0) {
        const char* comma = std::strchr(src.uri, ',');
        if (comma && std::strstr(src.uri, ";base64") && std::strstr(src.uri, ";base64") < comma) {
          const std::size_t len = std::strlen(comma + 1);
          std::size_t pad = 0;
          for (std::size_t k = len; k > 0 && comma[k] == '='; --k) ++pad;
          const std::size_t dec = len / 4 * 3 - std::min<std::size_t>(pad, 2);
          cgltf_options o{};
          if (cgltf_load_buffer_base64(&o, dec, comma + 1, &decoded64) == cgltf_result_success) {
            bytes = static_cast<const std::uint8_t*>(decoded64);
            size = dec;
          }
        }
      } else if (src.uri) {
        std::string uri = src.uri;
        std::vector<char> tmp(uri.begin(), uri.end());
        tmp.push_back(0);
        cgltf_decode_uri(tmp.data());
        if (read_binary_file(base_dir + tmp.data(), file)) { bytes = file.data(); size = file.size(); }
      }
      if (!bytes || size == 0) {
        out.warnings.push_back("image \"" + im.name + "\" could not be read; it is shown as plain white");
        if (decoded64) std::free(decoded64);
        continue;
      }
      int w = 0, h = 0, comp = 0;
      stbi_uc* px = stbi_load_from_memory(bytes, int(size), &w, &h, &comp, 4);
      if (decoded64) std::free(decoded64);
      if (!px) {
        out.warnings.push_back("image \"" + im.name + "\" is not a PNG or JPEG this loader can decode (" +
                               std::string(stbi_failure_reason() ? stbi_failure_reason() : "?") + "); shown as plain white");
        continue;
      }
      im.rgba.assign(px, px + std::size_t(w) * h * 4);
      stbi_image_free(px);
      im.width = w;
      im.height = h;
      if ((w & (w - 1)) || (h & (h - 1)))
        out.warnings.push_back("image \"" + im.name + "\" is " + std::to_string(w) + "x" + std::to_string(h) +
                               ": sizes that are powers of two (1024, 2048, 4096) filter best");
      while (opt.max_texture_size > 0 && (im.width > opt.max_texture_size || im.height > opt.max_texture_size))
        halve(im.rgba, im.width, im.height);
    }
    return true;
  }

  void materials() {
    out.materials.resize(data->materials_count);
    for (cgltf_size i = 0; i < data->materials_count; ++i) {
      const cgltf_material& src = data->materials[i];
      Material& m = out.materials[i];
      m.name = src.name ? src.name : "material " + std::to_string(i);
      if (src.has_pbr_metallic_roughness) {
        const auto& pbr = src.pbr_metallic_roughness;
        std::memcpy(m.base_colour, pbr.base_color_factor, sizeof m.base_colour);
        m.metallic = pbr.metallic_factor;
        m.roughness = pbr.roughness_factor;
        m.base = texture(pbr.base_color_texture, true, "base colour", m.name);
        m.metal_rough = texture(pbr.metallic_roughness_texture, false, "metallic-roughness", m.name);
      } else if (src.has_pbr_specular_glossiness) {
        out.warnings.push_back("material \"" + m.name + "\" uses the old specular-glossiness workflow; use metallic-roughness (Principled BSDF)");
      }
      m.normal = texture(src.normal_texture, false, "normal", m.name);
      m.occlusion = texture(src.occlusion_texture, false, "occlusion", m.name);
      m.emission = texture(src.emissive_texture, true, "emission", m.name);
      std::memcpy(m.emissive, src.emissive_factor, sizeof m.emissive);
      if (src.has_emissive_strength) m.emissive_strength = src.emissive_strength.emissive_strength;
      m.alpha = src.alpha_mode == cgltf_alpha_mode_mask ? AlphaMode::Mask : src.alpha_mode == cgltf_alpha_mode_blend ? AlphaMode::Blend : AlphaMode::Opaque;
      m.alpha_cutoff = src.alpha_cutoff;
      m.double_sided = src.double_sided;
      m.unlit = src.unlit;
      m.emission_group = group_from(m.name);
      if (src.extras.data) {
        Json j;
        std::string e;
        if (Json::parse(src.extras.data, j, e) && j["afu_emission"].is_string()) m.emission_group = j["afu_emission"].as_string();
      }
      if (!m.emission_group.empty()) out.emission_groups.insert(m.emission_group);
      if (!m.emission_group.empty() && m.emissive[0] == 0 && m.emissive[1] == 0 && m.emissive[2] == 0 && !m.emission.valid())
        out.warnings.push_back("material \"" + m.name + "\" is in emission group \"" + m.emission_group +
                               "\" but has no emission colour or texture, so it can never glow");
    }
  }

  bool primitive(const cgltf_primitive& src, Primitive& p, const std::string& mesh_name) {
    if (src.type != cgltf_primitive_type_triangles) {
      out.warnings.push_back("mesh \"" + mesh_name + "\": a part drawn as points or lines is skipped (only triangles are drawn)");
      return false;
    }
    if (src.has_draco_mesh_compression) {
      error = "mesh \"" + mesh_name + "\" uses Draco compression, which is not supported (untick Compression in Blender's export)";
      return false;
    }
    if (src.targets_count)
      out.warnings.push_back("mesh \"" + mesh_name + "\": shape keys (morph targets) are ignored");
    const cgltf_accessor* pos = nullptr;
    for (cgltf_size a = 0; a < src.attributes_count; ++a) {
      const cgltf_attribute& at = src.attributes[a];
      const cgltf_accessor* acc = at.data;
      auto unpack = [&](std::vector<float>& to, int n) {
        to.resize(acc->count * std::size_t(n));
        cgltf_accessor_unpack_floats(acc, to.data(), to.size());
      };
      switch (at.type) {
        case cgltf_attribute_type_position: pos = acc; unpack(p.positions, 3); break;
        case cgltf_attribute_type_normal: unpack(p.normals, 3); break;
        case cgltf_attribute_type_tangent: unpack(p.tangents, 4); break;
        case cgltf_attribute_type_texcoord:
          if (at.index == 0) unpack(p.uv0, 2);
          else if (at.index == 1) unpack(p.uv1, 2);
          break;
        case cgltf_attribute_type_color:
          if (at.index == 0) {
            const int n = int(cgltf_num_components(acc->type));
            std::vector<float> c;
            unpack(c, n);
            p.colours.resize(acc->count * 4);
            for (std::size_t v = 0; v < acc->count; ++v)
              for (int k = 0; k < 4; ++k) p.colours[v * 4 + k] = k < n ? c[v * n + k] : 1.0f;
          }
          break;
        case cgltf_attribute_type_joints:
        case cgltf_attribute_type_weights:
          break;
        default: break;
      }
    }
    if (!pos || p.positions.empty()) {
      out.warnings.push_back("mesh \"" + mesh_name + "\": a part without positions is skipped");
      return false;
    }
    const std::size_t n = p.vertex_count();
    auto check = [&](std::vector<float>& v, std::size_t per, const char* what) {
      if (!v.empty() && v.size() != n * per) {
        out.warnings.push_back("mesh \"" + mesh_name + "\": " + what + " count does not match the positions; ignored");
        v.clear();
      }
    };
    check(p.normals, 3, "normal");
    check(p.tangents, 4, "tangent");
    check(p.uv0, 2, "UV map 0");
    check(p.uv1, 2, "UV map 1");
    if (src.indices) {
      p.indices.resize(src.indices->count);
      cgltf_accessor_unpack_indices(src.indices, p.indices.data(), sizeof(std::uint32_t), p.indices.size());
    } else {
      p.indices.resize(n);
      for (std::size_t i = 0; i < n; ++i) p.indices[i] = std::uint32_t(i);
    }
    if (p.indices.size() % 3) {
      out.warnings.push_back("mesh \"" + mesh_name + "\": index count is not a multiple of three; the remainder is dropped");
      p.indices.resize(p.indices.size() / 3 * 3);
    }
    for (std::uint32_t i : p.indices)
      if (i >= n) {
        error = "mesh \"" + mesh_name + "\" has an index past its vertices (a damaged file)";
        return false;
      }
    p.material = src.material ? int(src.material - data->materials) : -1;
    p.min = {1e30f, 1e30f, 1e30f};
    p.max = {-1e30f, -1e30f, -1e30f};
    for (std::size_t v = 0; v < n; ++v) {
      const Vec3 q = v3(&p.positions[v * 3]);
      if (!std::isfinite(q.x) || !std::isfinite(q.y) || !std::isfinite(q.z)) {
        error = "mesh \"" + mesh_name + "\" has a vertex position that is not a number (a damaged file)";
        return false;
      }
      p.min = vmin(p.min, q);
      p.max = vmax(p.max, q);
    }
    if (p.normals.empty()) {
      generate_flat_normals(p);
      out.warnings.push_back("mesh \"" + mesh_name + "\" has no normals: drawn flat (export with Normals ticked)");
    }
    const Material* mat = p.material >= 0 ? &out.materials[std::size_t(p.material)] : nullptr;
    if (mat && mat->normal.valid() && p.tangents.empty() && opt.generate_tangents) {
      const std::vector<float>& uv = mat->normal.uv == 1 ? p.uv1 : p.uv0;
      if (!uv.empty()) {
        generate_tangents(p, uv);
        tangents_made.push_back(mesh_name);
      }
    }
    return true;
  }

  bool meshes() {
    out.meshes.resize(data->meshes_count);
    for (cgltf_size i = 0; i < data->meshes_count; ++i) {
      const cgltf_mesh& src = data->meshes[i];
      Mesh& m = out.meshes[i];
      m.name = src.name ? src.name : "mesh " + std::to_string(i);
      for (cgltf_size k = 0; k < src.primitives_count; ++k) {
        Primitive p;
        if (primitive(src.primitives[k], p, m.name)) m.primitives.push_back(std::move(p));
        else if (!error.empty()) return false;
      }
    }
    return true;
  }

  void nodes() {
    out.nodes.resize(data->nodes_count);
    for (cgltf_size i = 0; i < data->nodes_count; ++i) {
      const cgltf_node& src = data->nodes[i];
      Node& n = out.nodes[i];
      n.name = src.name ? src.name : "node " + std::to_string(i);
      n.parent = src.parent ? int(src.parent - data->nodes) : -1;
      for (cgltf_size c = 0; c < src.children_count; ++c) n.children.push_back(int(src.children[c] - data->nodes));
      n.mesh = src.mesh ? int(src.mesh - data->meshes) : -1;
      if (src.has_matrix) {
        Mat4 m;
        std::memcpy(m.m, src.matrix, sizeof m.m);
        decompose(m, n.translation, n.rotation, n.scale);
      } else {
        if (src.has_translation) n.translation = v3(src.translation);
        if (src.has_rotation) n.rotation = normalized(Quat{src.rotation[0], src.rotation[1], src.rotation[2], src.rotation[3]});
        if (src.has_scale) n.scale = v3(src.scale);
      }
      if (src.skin) out.warnings.push_back("node \"" + n.name + "\" is skinned (armature): bones are ignored");
    }
    const cgltf_scene* scene = data->scene ? data->scene : data->scenes_count ? &data->scenes[0] : nullptr;
    if (scene)
      for (cgltf_size k = 0; k < scene->nodes_count; ++k) out.roots.push_back(int(scene->nodes[k] - data->nodes));
    else
      for (std::size_t k = 0; k < out.nodes.size(); ++k)
        if (out.nodes[k].parent < 0) out.roots.push_back(int(k));
  }

  void animations() {
    for (cgltf_size i = 0; i < data->animations_count; ++i) {
      const cgltf_animation& src = data->animations[i];
      Animation a;
      a.name = src.name ? src.name : "animation " + std::to_string(i);
      for (cgltf_size c = 0; c < src.channels_count; ++c) {
        const cgltf_animation_channel& ch = src.channels[c];
        if (!ch.target_node || !ch.sampler) continue;
        AnimationChannel o;
        o.node = int(ch.target_node - data->nodes);
        switch (ch.target_path) {
          case cgltf_animation_path_type_translation: o.path = AnimationChannel::Path::Translation; break;
          case cgltf_animation_path_type_rotation: o.path = AnimationChannel::Path::Rotation; break;
          case cgltf_animation_path_type_scale: o.path = AnimationChannel::Path::Scale; break;
          default:
            out.warnings.push_back("animation \"" + a.name + "\": shape-key (weights) channels are ignored");
            continue;
        }
        o.interp = ch.sampler->interpolation == cgltf_interpolation_type_step ? AnimationChannel::Interp::Step
                 : ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline ? AnimationChannel::Interp::Cubic
                                                                                       : AnimationChannel::Interp::Linear;
        o.times.resize(ch.sampler->input->count);
        cgltf_accessor_unpack_floats(ch.sampler->input, o.times.data(), o.times.size());
        const int per = o.path == AnimationChannel::Path::Rotation ? 4 : 3;
        const std::size_t want = o.times.size() * std::size_t(per) * (o.interp == AnimationChannel::Interp::Cubic ? 3 : 1);
        o.values.resize(ch.sampler->output->count * cgltf_num_components(ch.sampler->output->type));
        cgltf_accessor_unpack_floats(ch.sampler->output, o.values.data(), o.values.size());
        if (o.times.empty() || o.values.size() != want) {
          out.warnings.push_back("animation \"" + a.name + "\": a channel with mismatched keys is ignored");
          continue;
        }
        a.duration = std::max(a.duration, o.times.back());
        a.channels.push_back(std::move(o));
      }
      out.animations.push_back(std::move(a));
    }
  }
};

void sample(const AnimationChannel& c, float t, float* out) {
  const int per = c.path == AnimationChannel::Path::Rotation ? 4 : 3;
  const std::size_t n = c.times.size();
  const bool cubic = c.interp == AnimationChannel::Interp::Cubic;
  auto value = [&](std::size_t k) { return &c.values[(cubic ? k * 3 + 1 : k) * std::size_t(per)]; };
  if (t <= c.times.front() || n == 1) { std::memcpy(out, value(0), sizeof(float) * per); return; }
  if (t >= c.times.back()) { std::memcpy(out, value(n - 1), sizeof(float) * per); return; }
  std::size_t k = std::size_t(std::upper_bound(c.times.begin(), c.times.end(), t) - c.times.begin()) - 1;
  const float t0 = c.times[k], t1 = c.times[k + 1], dt = t1 - t0;
  const float u = dt > 0 ? (t - t0) / dt : 0;
  if (c.interp == AnimationChannel::Interp::Step) { std::memcpy(out, value(k), sizeof(float) * per); return; }
  if (cubic) {
    const float* p0 = value(k);
    const float* m0 = &c.values[(k * 3 + 2) * std::size_t(per)];
    const float* p1 = value(k + 1);
    const float* m1 = &c.values[((k + 1) * 3) * std::size_t(per)];
    const float u2 = u * u, u3 = u2 * u;
    for (int i = 0; i < per; ++i)
      out[i] = (2 * u3 - 3 * u2 + 1) * p0[i] + (u3 - 2 * u2 + u) * dt * m0[i] + (-2 * u3 + 3 * u2) * p1[i] + (u3 - u2) * dt * m1[i];
    if (per == 4) {
      const Quat q = normalized(Quat{out[0], out[1], out[2], out[3]});
      out[0] = q.x, out[1] = q.y, out[2] = q.z, out[3] = q.w;
    }
    return;
  }
  const float* a = value(k);
  const float* b = value(k + 1);
  if (per == 4) {
    const Quat q = slerp({a[0], a[1], a[2], a[3]}, {b[0], b[1], b[2], b[3]}, u);
    out[0] = q.x, out[1] = q.y, out[2] = q.z, out[3] = q.w;
  } else {
    for (int i = 0; i < 3; ++i) out[i] = a[i] + (b[i] - a[i]) * u;
  }
}

void finish(ModelAsset& out) {
  // Rest-pose world matrices, LOD membership, emission groups by node, attachments.
  std::function<void(int, const Mat4&, int, const std::string&)> walk = [&](int i, const Mat4& parent, int lod, const std::string& group) {
    Node& n = out.nodes[std::size_t(i)];
    n.rest_world = parent * Mat4::trs(n.translation, n.rotation, n.scale);
    const int l = lod_number(n.name);
    if (l >= 0) lod = l;
    n.lod = lod;
    std::string g = group;
    if (!group_from(n.name).empty()) g = group_from(n.name);
    n.emission_group = g;
    if (!g.empty()) out.emission_groups.insert(g);
    if (starts_with(base_name(n.name), "AP_")) {
      n.attachment = true;
      if (lod >= 0) out.warnings.push_back("attachment \"" + n.name + "\" is inside LOD" + std::to_string(lod) + ": put attachment points outside the LOD groups so every LOD shares them");
    }
    for (int c : n.children) walk(c, n.rest_world, lod, g);
  };
  for (int r : out.roots) walk(r, Mat4{}, -1, std::string());

  std::map<int, int> lod_root;
  for (std::size_t i = 0; i < out.nodes.size(); ++i) {
    const int l = lod_number(out.nodes[i].name);
    if (l >= 0 && !lod_root.count(l)) lod_root[l] = int(i);
  }
  if (lod_root.empty()) out.lods.push_back({"LOD0", -1, 0});
  else {
    int expect = 0;
    for (const auto& [l, node] : lod_root) {
      if (l != expect) out.warnings.push_back("LOD numbers should run 0, 1, 2 ... without gaps (LOD" + std::to_string(expect) + " is missing)");
      expect = l + 1;
      out.lods.push_back({"LOD" + std::to_string(l), node, 0});
    }
    if (lod_root.begin()->first != 0) out.warnings.push_back("there is no LOD0: the most detailed LOD is used for close views");
  }

  out.min = {1e30f, 1e30f, 1e30f};
  out.max = {-1e30f, -1e30f, -1e30f};
  const int lod0 = lod_root.empty() ? -1 : lod_root.begin()->first;
  for (const Node& n : out.nodes) {
    if (n.mesh < 0 || n.attachment) continue;
    const Mesh& m = out.meshes[std::size_t(n.mesh)];
    std::size_t tris = 0;
    for (const Primitive& p : m.primitives) tris += p.triangle_count();
    for (std::size_t k = 0; k < out.lods.size(); ++k) {
      const int ln = out.lods[k].root < 0 ? -1 : lod_number(out.nodes[std::size_t(out.lods[k].root)].name);
      if (n.lod < 0 || n.lod == ln) out.lods[k].triangles += tris;
    }
    if (n.lod >= 0 && n.lod != lod0) continue;
    for (const Primitive& p : m.primitives)
      for (int c = 0; c < 8; ++c) {
        const Vec3 corner{c & 1 ? p.max.x : p.min.x, c & 2 ? p.max.y : p.min.y, c & 4 ? p.max.z : p.min.z};
        const Vec3 w = n.rest_world.point(corner);
        out.min = vmin(out.min, w);
        out.max = vmax(out.max, w);
      }
    out.stats.draw_calls_lod0 += m.primitives.size();
  }
  if (out.min.x > out.max.x) out.min = out.max = {};

  for (std::size_t i = 0; i < out.nodes.size(); ++i) {
    const Node& n = out.nodes[i];
    if (!n.attachment) continue;
    Attachment a;
    a.name = n.name;
    const std::string b = base_name(n.name).substr(3);
    const std::size_t us = b.find('_');
    a.kind = us == std::string::npos ? b : b.substr(0, us);
    a.label = us == std::string::npos ? std::string() : b.substr(us + 1);
    a.node = int(i);
    a.position = n.rest_world.point({0, 0, 0});
    a.direction = normalized(n.rest_world.direction({0, 1, 0}));
    a.up = normalized(n.rest_world.direction({0, 0, -1}));
    static const char* known[] = {"Phaser", "Torpedo", "Tractor", "Engine", "Shield", "Damage", "Shuttle", "Camera", "Light"};
    if (std::find_if(std::begin(known), std::end(known), [&](const char* k) { return a.kind == k; }) == std::end(known))
      out.warnings.push_back("attachment \"" + n.name + "\" has the kind \"" + a.kind + "\", which the engine does not use yet (known: Phaser, Torpedo, Tractor, Engine, Shield, Damage, Shuttle, Camera, Light)");
    out.attachments.push_back(a);
  }

  std::set<std::string> seen;
  for (const Attachment& a : out.attachments)
    if (!seen.insert(base_name(a.name)).second) out.warnings.push_back("attachment name \"" + a.name + "\" is used twice");

  for (Image& im : out.images) {
    if (im.used_as_colour && im.used_as_data)
      out.warnings.push_back("image \"" + im.name + "\" is used both as colour and as data (normal / roughness / occlusion): colour spaces differ, use separate images");
    im.srgb = im.used_as_colour && !im.used_as_data;
    out.stats.texture_bytes += im.gpu_bytes();
  }
  for (const Mesh& m : out.meshes)
    for (const Primitive& p : m.primitives) {
      out.stats.primitives++;
      out.stats.vertices += p.vertex_count();
      out.stats.triangles += p.triangle_count();
      out.stats.geometry_bytes += p.vertex_count() * (3 + 3 + 4 + 2 + 2 + 4) * 4 + p.indices.size() * 4;
    }
}

bool load(cgltf_data* data, const std::string& path, ModelAsset& out, const LoadOptions& options, std::string& error) {
  out = ModelAsset{};
  out.path = path;
  if (data->asset.version && std::strcmp(data->asset.version, "2.0") != 0) {
    error = std::string("glTF version ") + data->asset.version + " (2.0 is required)";
    return false;
  }
  if (data->asset.generator) out.generator = data->asset.generator;
  for (cgltf_size i = 0; i < data->extensions_used_count; ++i) out.extensions_used.push_back(data->extensions_used[i]);
  for (cgltf_size i = 0; i < data->extensions_required_count; ++i) out.extensions_required.push_back(data->extensions_required[i]);
  const auto& ok = supported_extensions();
  for (const std::string& e : out.extensions_required)
    if (std::find(ok.begin(), ok.end(), e) == ok.end()) {
      error = "the file requires the glTF extension " + e + ", which OpenAFU does not support";
      return false;
    }
  for (const std::string& e : out.extensions_used)
    if (std::find(ok.begin(), ok.end(), e) == ok.end()) out.warnings.push_back("glTF extension " + e + " is not supported and is ignored");
  Loader L{data, out, options, {}, {}, {}};
  const std::size_t slash = path.find_last_of("/\\");
  if (slash != std::string::npos) L.base_dir = path.substr(0, slash + 1);
  L.images();
  L.materials();
  if (!L.meshes()) { error = L.error; return false; }
  if (!L.tangents_made.empty()) {
    std::string list;
    for (std::size_t k = 0; k < L.tangents_made.size() && k < 4; ++k) list += (k ? ", " : "") + L.tangents_made[k];
    if (L.tangents_made.size() > 4) list += " and " + std::to_string(L.tangents_made.size() - 4) + " more";
    out.warnings.push_back(std::to_string(L.tangents_made.size()) + " mesh(es) with a normal map but no tangents (" + list +
                           "): worked out on loading; tick Tangents in Blender's export for an exact match");
  }
  L.nodes();
  L.animations();
  finish(out);
  if (out.stats.triangles == 0) {
    error = "the file has no triangles to draw";
    return false;
  }
  return true;
}

}  // namespace

bool decode_image(const std::vector<std::uint8_t>& bytes, int& width, int& height, std::vector<std::uint8_t>& rgba) {
  int comp = 0;
  stbi_uc* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), int(bytes.size()), &width, &height, &comp, 4);
  if (!px) return false;
  rgba.assign(px, px + std::size_t(width) * height * 4);
  stbi_image_free(px);
  return true;
}

std::size_t Image::gpu_bytes() const { return std::size_t(width) * height * 4 * 4 / 3; }

const std::vector<std::string>& supported_extensions() {
  static const std::vector<std::string> list = {"KHR_materials_emissive_strength", "KHR_materials_unlit", "KHR_mesh_quantization",
                                                "KHR_texture_transform" /* read, warned and ignored */};
  return list;
}

bool name_matches(const std::string& pattern, const std::string& name) {
  std::size_t p = 0, n = 0, star = std::string::npos, mark = 0;
  while (n < name.size()) {
    if (p < pattern.size() && (pattern[p] == name[n] || pattern[p] == '?')) { ++p; ++n; }
    else if (p < pattern.size() && pattern[p] == '*') { star = p++; mark = n; }
    else if (star != std::string::npos) { p = star + 1; n = ++mark; }
    else return false;
  }
  while (p < pattern.size() && pattern[p] == '*') ++p;
  return p == pattern.size();
}

int ModelAsset::find_node(const std::string& name) const {
  for (std::size_t i = 0; i < nodes.size(); ++i)
    if (nodes[i].name == name || base_name(nodes[i].name) == name) return int(i);
  return -1;
}

const Attachment* ModelAsset::find_attachment(const std::string& name) const {
  for (const Attachment& a : attachments)
    if (a.name == name || base_name(a.name) == name) return &a;
  return nullptr;
}

void ModelAsset::pose(std::vector<Mat4>& world, int anim, float time) const {
  std::vector<Vec3> t(nodes.size()), s(nodes.size());
  std::vector<Quat> r(nodes.size());
  for (std::size_t i = 0; i < nodes.size(); ++i) { t[i] = nodes[i].translation; r[i] = nodes[i].rotation; s[i] = nodes[i].scale; }
  if (anim >= 0 && anim < int(animations.size())) {
    for (const AnimationChannel& c : animations[std::size_t(anim)].channels) {
      float v[4];
      sample(c, time, v);
      const std::size_t i = std::size_t(c.node);
      if (c.path == AnimationChannel::Path::Translation) t[i] = {v[0], v[1], v[2]};
      else if (c.path == AnimationChannel::Path::Scale) s[i] = {v[0], v[1], v[2]};
      else r[i] = {v[0], v[1], v[2], v[3]};
    }
  }
  world.assign(nodes.size(), Mat4{});
  std::function<void(int, const Mat4&)> walk = [&](int i, const Mat4& parent) {
    const std::size_t k = std::size_t(i);
    world[k] = parent * Mat4::trs(t[k], r[k], s[k]);
    for (int c : nodes[k].children) walk(c, world[k]);
  };
  for (int root : roots) walk(root, Mat4{});
}

void ModelAsset::release_pixels() {
  for (Image& im : images) { im.rgba.clear(); im.rgba.shrink_to_fit(); }
}

bool load_model_memory(const std::vector<std::uint8_t>& bytes, const std::string& name, ModelAsset& out,
                       const LoadOptions& options, std::string& error) {
  cgltf_options o{};
  cgltf_data* data = nullptr;
  if (bytes.empty()) { error = name + ": the file is empty"; return false; }
  cgltf_result r = cgltf_parse(&o, bytes.data(), bytes.size(), &data);
  if (r != cgltf_result_success) {
    error = name + ": not a readable glTF/GLB file (cgltf error " + std::to_string(int(r)) + ")";
    return false;
  }
  for (cgltf_size i = 0; i < data->extensions_required_count; ++i) {
    const auto& ok = supported_extensions();
    if (std::find(ok.begin(), ok.end(), std::string(data->extensions_required[i])) == ok.end()) {
      error = name + ": the file requires the glTF extension " + data->extensions_required[i] + ", which OpenAFU does not support";
      cgltf_free(data);
      return false;
    }
  }
  r = cgltf_load_buffers(&o, data, name.c_str());
  if (r == cgltf_result_success) r = cgltf_validate(data);
  bool ok = false;
  if (r != cgltf_result_success) error = name + ": the file's data is incomplete or damaged (cgltf error " + std::to_string(int(r)) + ")";
  else {
    ok = load(data, name, out, options, error);
    if (!ok) error = name + ": " + error;
  }
  cgltf_free(data);
  return ok;
}

bool load_model(const std::string& path, ModelAsset& out, const LoadOptions& options, std::string& error) {
  std::vector<std::uint8_t> bytes;
  if (!read_binary_file(path, bytes)) { error = path + ": cannot be read"; return false; }
  return load_model_memory(bytes, path, out, options, error);
}

}  // namespace afu::enhance
