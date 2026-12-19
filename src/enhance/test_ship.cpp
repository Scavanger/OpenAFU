// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/enhance/test_ship.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

#include "afu/enhance/image_io.h"
#include "afu/enhance/json.h"
#include "afu/enhance/math.h"

namespace afu::enhance {

namespace {

constexpr float kPi = 3.14159265358979f;

struct Geo {
  std::vector<float> pos, nrm, uv, tan;
  std::vector<std::uint32_t> idx;
  void vertex(Vec3 p, Vec3 n, float u, float v) {
    pos.insert(pos.end(), {p.x, p.y, p.z});
    nrm.insert(nrm.end(), {n.x, n.y, n.z});
    uv.insert(uv.end(), {u, v});
  }
  std::uint32_t count() const { return std::uint32_t(pos.size() / 3); }
};

// An ellipsoid centred at c with radii r (UV sphere).
void ellipsoid(Geo& g, Vec3 c, Vec3 r, int seg, int rings, float u0 = 0, float u1 = 1) {
  const std::uint32_t base = g.count();
  for (int y = 0; y <= rings; ++y) {
    const float th = kPi * float(y) / float(rings);
    for (int x = 0; x <= seg; ++x) {
      const float ph = 2 * kPi * float(x) / float(seg);
      const Vec3 s{std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph)};
      const Vec3 p{c.x + s.x * r.x, c.y + s.y * r.y, c.z + s.z * r.z};
      const Vec3 n = normalized(Vec3{s.x / r.x, s.y / r.y, s.z / r.z});
      g.vertex(p, n, u0 + (u1 - u0) * float(x) / float(seg), float(y) / float(rings));
    }
  }
  for (int y = 0; y < rings; ++y)
    for (int x = 0; x < seg; ++x) {
      const std::uint32_t a = base + std::uint32_t(y * (seg + 1) + x), b = a + 1, cc = a + std::uint32_t(seg + 1), d = cc + 1;
      g.idx.insert(g.idx.end(), {a, cc, b, b, cc, d});
    }
}

// A cylinder along +Z from z0 to z1, radius r, centred at (x, y), with flat caps.
void cylinder(Geo& g, float x, float y, float z0, float z1, float r, int seg, bool caps = true) {
  const std::uint32_t base = g.count();
  for (int k = 0; k <= seg; ++k) {
    const float a = 2 * kPi * float(k) / float(seg);
    const Vec3 n{std::cos(a), std::sin(a), 0};
    g.vertex({x + n.x * r, y + n.y * r, z0}, n, float(k) / float(seg), 0);
    g.vertex({x + n.x * r, y + n.y * r, z1}, n, float(k) / float(seg), 1);
  }
  for (int k = 0; k < seg; ++k) {
    const std::uint32_t a = base + std::uint32_t(k * 2);
    g.idx.insert(g.idx.end(), {a, a + 2, a + 1, a + 1, a + 2, a + 3});
  }
  if (!caps) return;
  for (int side = 0; side < 2; ++side) {
    const float z = side ? z1 : z0;
    const Vec3 n{0, 0, side ? 1.0f : -1.0f};
    const std::uint32_t c = g.count();
    g.vertex({x, y, z}, n, 0.5f, 0.5f);
    for (int k = 0; k <= seg; ++k) {
      const float a = 2 * kPi * float(k) / float(seg);
      g.vertex({x + std::cos(a) * r, y + std::sin(a) * r, z}, n, 0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a));
    }
    for (int k = 0; k < seg; ++k) {
      const std::uint32_t a = c + 1 + std::uint32_t(k);
      if (side) g.idx.insert(g.idx.end(), {c, a, a + 1});
      else g.idx.insert(g.idx.end(), {c, a + 1, a});
    }
  }
}

void box(Geo& g, Vec3 lo, Vec3 hi) {
  const Vec3 n[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  for (int f = 0; f < 6; ++f) {
    const Vec3 N = n[f];
    const Vec3 U = std::fabs(N.y) > 0.5f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    const Vec3 V = cross(N, U);
    const Vec3 c{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2};
    const Vec3 h{(hi.x - lo.x) / 2, (hi.y - lo.y) / 2, (hi.z - lo.z) / 2};
    auto corner = [&](float a, float b) {
      const Vec3 d = N + U * a + V * b;
      return Vec3{c.x + d.x * h.x, c.y + d.y * h.y, c.z + d.z * h.z};
    };
    const std::uint32_t base = g.count();
    g.vertex(corner(-1, -1), N, 0, 0);
    g.vertex(corner(1, -1), N, 1, 0);
    g.vertex(corner(1, 1), N, 1, 1);
    g.vertex(corner(-1, 1), N, 0, 1);
    // winding counter-clockwise seen from outside
    const Vec3 e1 = corner(1, -1) - corner(-1, -1), e2 = corner(1, 1) - corner(-1, -1);
    if (dot(cross(e1, e2), N) > 0) g.idx.insert(g.idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    else g.idx.insert(g.idx.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
  }
}

// ---- textures (all made here) ----
std::vector<std::uint8_t> hull_height(int n) {
  std::vector<std::uint8_t> h(std::size_t(n) * n);
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x) {
      const int px = x % (n / 8), py = y % (n / 16);
      const bool groove = px == 0 || py == 0;
      const int panel = ((x / (n / 8)) * 7 + (y / (n / 16)) * 13) % 5;
      h[std::size_t(y) * n + x] = std::uint8_t(groove ? 40 : 200 + panel * 8);
    }
  return h;
}
std::vector<std::uint8_t> hull_colour(int n) {
  const auto h = hull_height(n);
  std::vector<std::uint8_t> c(std::size_t(n) * n * 4);
  for (std::size_t i = 0; i < h.size(); ++i) {
    const int v = h[i] > 100 ? 150 + (h[i] - 200) : 90;
    c[i * 4] = std::uint8_t(v), c[i * 4 + 1] = std::uint8_t(v + 4), c[i * 4 + 2] = std::uint8_t(v + 12), c[i * 4 + 3] = 255;
  }
  return c;
}
std::vector<std::uint8_t> hull_orm(int n) {  // R occlusion, G roughness, B metallic
  const auto h = hull_height(n);
  std::vector<std::uint8_t> c(std::size_t(n) * n * 4);
  for (std::size_t i = 0; i < h.size(); ++i) {
    c[i * 4] = h[i] > 100 ? 255 : 120;
    c[i * 4 + 1] = std::uint8_t(h[i] > 100 ? 90 + (h[i] - 200) * 4 : 200);
    c[i * 4 + 2] = std::uint8_t(h[i] > 100 ? 30 : 10);  // painted hull: not metal
    c[i * 4 + 3] = 255;
  }
  return c;
}
std::vector<std::uint8_t> hull_normal(int n) {
  const auto h = hull_height(n);
  std::vector<std::uint8_t> c(std::size_t(n) * n * 4);
  auto at = [&](int x, int y) { return float(h[std::size_t((y + n) % n) * n + std::size_t((x + n) % n)]) / 255.0f; };
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x) {
      const float dx = (at(x + 1, y) - at(x - 1, y)) * 2, dy = (at(x, y + 1) - at(x, y - 1)) * 2;
      const Vec3 nn = normalized(Vec3{-dx, dy, 1});  // glTF: +Y up in texture space (OpenGL convention)
      std::uint8_t* p = &c[(std::size_t(y) * n + x) * 4];
      p[0] = std::uint8_t((nn.x * 0.5f + 0.5f) * 255), p[1] = std::uint8_t((nn.y * 0.5f + 0.5f) * 255), p[2] = std::uint8_t((nn.z * 0.5f + 0.5f) * 255), p[3] = 255;
    }
  return c;
}
std::vector<std::uint8_t> window_emission(int n) {  // lit windows in rows near the texture's middle band
  std::vector<std::uint8_t> c(std::size_t(n) * n * 4, 0);
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x) {
      std::uint8_t* p = &c[(std::size_t(y) * n + x) * 4];
      p[3] = 255;
      const float v = float(y) / float(n);
      const bool band = (v > 0.40f && v < 0.47f) || (v > 0.53f && v < 0.60f);
      const bool lit = band && (x % 6) < 3 && ((x / 6) * 31 + y / 4) % 9 != 0;
      if (lit) p[0] = 255, p[1] = 225, p[2] = 170;
    }
  return c;
}
std::vector<std::uint8_t> grille(int n) {  // see-through slots (alpha mask)
  std::vector<std::uint8_t> c(std::size_t(n) * n * 4);
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x) {
      std::uint8_t* p = &c[(std::size_t(y) * n + x) * 4];
      p[0] = 70, p[1] = 75, p[2] = 85;
      p[3] = (y % 8) < 4 ? 255 : 0;
    }
  return c;
}

// ---- the glb writer ----
struct Glb {
  std::vector<std::uint8_t> bin;
  Json views = Json::array(), accessors = Json::array(), meshes = Json::array(), materials = Json::array(), images = Json::array(),
       textures = Json::array(), nodes = Json::array(), animations = Json::array();

  int view(const void* data, std::size_t size, int target) {
    while (bin.size() % 4) bin.push_back(0);
    const std::size_t off = bin.size();
    bin.insert(bin.end(), static_cast<const std::uint8_t*>(data), static_cast<const std::uint8_t*>(data) + size);
    Json v = Json::object();
    v.set("buffer", Json::number(0));
    v.set("byteOffset", Json::number(double(off)));
    v.set("byteLength", Json::number(double(size)));
    if (target) v.set("target", Json::number(target));
    views.push(v);
    return int(views.size()) - 1;
  }
  int accessor(const std::vector<float>& f, int comps, bool bounds, int target = 34962) {
    const int v = view(f.data(), f.size() * 4, target);
    Json a = Json::object();
    a.set("bufferView", Json::number(v));
    a.set("componentType", Json::number(5126));
    a.set("count", Json::number(double(f.size() / std::size_t(comps))));
    static const char* types[] = {"", "SCALAR", "VEC2", "VEC3", "VEC4"};
    a.set("type", Json::string(types[comps]));
    if (bounds) {
      Json mn = Json::array(), mx = Json::array();
      for (int c = 0; c < comps; ++c) {
        float lo = 1e30f, hi = -1e30f;
        for (std::size_t i = std::size_t(c); i < f.size(); i += std::size_t(comps)) lo = std::min(lo, f[i]), hi = std::max(hi, f[i]);
        mn.push(Json::number(lo));
        mx.push(Json::number(hi));
      }
      a.set("min", mn);
      a.set("max", mx);
    }
    accessors.push(a);
    return int(accessors.size()) - 1;
  }
  int indices(const std::vector<std::uint32_t>& i) {
    const int v = view(i.data(), i.size() * 4, 34963);
    Json a = Json::object();
    a.set("bufferView", Json::number(v));
    a.set("componentType", Json::number(5125));
    a.set("count", Json::number(double(i.size())));
    a.set("type", Json::string("SCALAR"));
    accessors.push(a);
    return int(accessors.size()) - 1;
  }
  int image(const std::vector<std::uint8_t>& rgba, int n, const std::string& name) {
    const std::vector<std::uint8_t> png = encode_png(rgba.data(), n, n);
    Json im = Json::object();
    im.set("name", Json::string(name));
    im.set("mimeType", Json::string("image/png"));
    im.set("bufferView", Json::number(view(png.data(), png.size(), 0)));
    images.push(im);
    Json t = Json::object();
    t.set("source", Json::number(double(images.size() - 1)));
    t.set("sampler", Json::number(0));
    textures.push(t);
    return int(textures.size()) - 1;
  }
  int mesh(const std::string& name, const Geo& g, int material, bool with_tangents) {
    Json attrs = Json::object();
    attrs.set("POSITION", Json::number(accessor(g.pos, 3, true)));
    attrs.set("NORMAL", Json::number(accessor(g.nrm, 3, false)));
    attrs.set("TEXCOORD_0", Json::number(accessor(g.uv, 2, false)));
    if (with_tangents && !g.tan.empty()) attrs.set("TANGENT", Json::number(accessor(g.tan, 4, false)));
    Json prim = Json::object();
    prim.set("attributes", attrs);
    prim.set("indices", Json::number(indices(g.idx)));
    prim.set("material", Json::number(material));
    Json prims = Json::array();
    prims.push(prim);
    Json m = Json::object();
    m.set("name", Json::string(name));
    m.set("primitives", prims);
    meshes.push(m);
    return int(meshes.size()) - 1;
  }
  int node(const std::string& name, int mesh_index, Vec3 t = {}, Quat r = {}, std::vector<int> children = {}) {
    Json n = Json::object();
    n.set("name", Json::string(name));
    if (mesh_index >= 0) n.set("mesh", Json::number(mesh_index));
    if (t.x != 0 || t.y != 0 || t.z != 0) {
      Json a = Json::array();
      a.push(Json::number(t.x)); a.push(Json::number(t.y)); a.push(Json::number(t.z));
      n.set("translation", a);
    }
    if (r.x != 0 || r.y != 0 || r.z != 0 || r.w != 1) {
      Json a = Json::array();
      a.push(Json::number(r.x)); a.push(Json::number(r.y)); a.push(Json::number(r.z)); a.push(Json::number(r.w));
      n.set("rotation", a);
    }
    if (!children.empty()) {
      Json c = Json::array();
      for (int k : children) c.push(Json::number(k));
      n.set("children", c);
    }
    nodes.push(n);
    return int(nodes.size()) - 1;
  }
};

Json tex_ref(int t) {
  Json j = Json::object();
  j.set("index", Json::number(t));
  return j;
}
Json arr(std::initializer_list<float> v) {
  Json a = Json::array();
  for (float f : v) a.push(Json::number(f));
  return a;
}

Json material(const std::string& name, std::initializer_list<float> base, float metal, float rough, std::initializer_list<float> emissive,
              float strength = 1, int base_tex = -1, int orm = -1, int normal = -1, int emis_tex = -1) {
  Json m = Json::object();
  m.set("name", Json::string(name));
  Json pbr = Json::object();
  pbr.set("baseColorFactor", arr(base));
  pbr.set("metallicFactor", Json::number(metal));
  pbr.set("roughnessFactor", Json::number(rough));
  if (base_tex >= 0) pbr.set("baseColorTexture", tex_ref(base_tex));
  if (orm >= 0) pbr.set("metallicRoughnessTexture", tex_ref(orm));
  m.set("pbrMetallicRoughness", pbr);
  if (orm >= 0) m.set("occlusionTexture", tex_ref(orm));
  if (normal >= 0) m.set("normalTexture", tex_ref(normal));
  m.set("emissiveFactor", arr(emissive));
  if (emis_tex >= 0) m.set("emissiveTexture", tex_ref(emis_tex));
  if (strength != 1) {
    Json ext = Json::object(), s = Json::object();
    s.set("emissiveStrength", Json::number(strength));
    ext.set("KHR_materials_emissive_strength", s);
    m.set("extensions", ext);
  }
  return m;
}

}  // namespace

std::vector<std::uint8_t> make_test_ship_glb(const TestShipOptions& o) {
  Glb g;
  const int n = o.texture_size;
  const int t_hull = g.image(hull_colour(n), n, "hull_basecolor");
  const int t_orm = g.image(hull_orm(n), n, "hull_orm");
  const int t_nrm = g.image(hull_normal(n), n, "hull_normal");
  const int t_win = g.image(window_emission(n), n, "windows_emission");
  const int t_gri = g.image(grille(64), 64, "grille_basecolor");

  // materials: indices used below
  g.materials.push(material("Hull", {1, 1, 1, 1}, 1, 1, {0, 0, 0}, 1, t_hull, t_orm, t_nrm));                     // 0
  g.materials.push(material("EM_Windows", {1, 1, 1, 1}, 1, 1, {1, 1, 1}, 1, t_hull, t_orm, t_nrm, t_win));         // 1
  g.materials.push(material("EM_Nacelle_P", {0.1f, 0.12f, 0.2f, 1}, 0, 0.4f, {0.25f, 0.5f, 1.0f}, 2));             // 2
  g.materials.push(material("EM_Nacelle_S", {0.1f, 0.12f, 0.2f, 1}, 0, 0.4f, {0.25f, 0.5f, 1.0f}, 2));             // 3
  g.materials.push(material("EM_Bussard_P", {0.3f, 0.05f, 0.03f, 1}, 0, 0.3f, {1.0f, 0.25f, 0.08f}, 5));           // 4
  g.materials.push(material("EM_Bussard_S", {0.3f, 0.05f, 0.03f, 1}, 0, 0.3f, {1.0f, 0.25f, 0.08f}, 5));           // 5
  g.materials.push(material("EM_Deflector", {0.2f, 0.15f, 0.1f, 1}, 0.8f, 0.3f, {1.0f, 0.55f, 0.2f}, 3));          // 6
  g.materials.push(material("EM_Impulse_Main", {0.2f, 0.05f, 0.05f, 1}, 0, 0.5f, {1.0f, 0.15f, 0.1f}, 3));         // 7
  g.materials.push(material("EM_NavLight_P", {0.2f, 0, 0, 1}, 0, 0.5f, {1, 0.05f, 0.05f}, 6));                     // 8
  g.materials.push(material("EM_NavLight_S", {0, 0.2f, 0, 1}, 0, 0.5f, {0.05f, 1, 0.1f}, 6));                      // 9
  g.materials.push(material("EM_Strobe", {0.8f, 0.8f, 0.8f, 1}, 0, 0.5f, {1, 1, 1}, 10));                          // 10
  {
    Json glass = material("Glass", {0.6f, 0.8f, 1.0f, 0.35f}, 0, 0.05f, {0, 0, 0});                              // 11
    glass.set("alphaMode", Json::string("BLEND"));
    glass.set("doubleSided", Json::boolean(true));
    g.materials.push(glass);
    Json gr = material("Grille", {1, 1, 1, 1}, 0.5f, 0.6f, {0, 0, 0}, 1, t_gri);                                   // 12
    gr.set("alphaMode", Json::string("MASK"));
    gr.set("alphaCutoff", Json::number(0.5));
    gr.set("doubleSided", Json::boolean(true));
    g.materials.push(gr);
  }

  auto build_lod = [&](int lod, int seg) -> int {
    const std::string sfx = o.lods ? "_L" + std::to_string(lod) : "";
    std::vector<int> kids;
    const int rings = std::max(4, seg / 3);
    {  // saucer (windows material: emission texture puts lit rows on the rim)
      Geo s;
      ellipsoid(s, {0, 40, 160}, {232, 26, 190}, seg, rings);
      kids.push_back(g.node("Saucer" + sfx, g.mesh("Saucer" + sfx, s, 1, o.tangents)));
    }
    {  // secondary hull and neck
      Geo s;
      ellipsoid(s, {0, -28, -80}, {52, 46, 175}, seg, rings);
      box(s, {-18, -10, 20}, {18, 30, 110});
      kids.push_back(g.node("Engineering" + sfx, g.mesh("Engineering" + sfx, s, 0, o.tangents)));
    }
    for (int side = 0; side < 2; ++side) {
      const float x = side ? -120.0f : 120.0f;  // +X is port
      const char* P = side ? "S" : "P";
      Geo body, glow;
      cylinder(body, x, 18, -290, -45, 18, seg / 2);
      box(body, {x * 0.35f - 7, -8, -200}, {x * 0.95f + 7, 2, -170});  // pylon
      box(glow, {x - (side ? -16.5f : 16.5f) - 3, 6, -280}, {x - (side ? -16.5f : 16.5f) + 3, 30, -60});
      kids.push_back(g.node(std::string("Nacelle_") + P + sfx, g.mesh(std::string("Nacelle_") + P + sfx, body, 0, o.tangents)));
      kids.push_back(g.node(std::string("NacelleGrille_") + P + sfx, g.mesh(std::string("NacelleGrille_") + P + sfx, glow, side ? 3 : 2, o.tangents)));
      if (lod == 0) {
        Geo cap;
        ellipsoid(cap, {0, 0, 0}, {17, 17, 14}, seg / 2, rings / 2);
        const int rotor = g.node(std::string("BussardRotor_") + P, g.mesh(std::string("Bussard_") + P, cap, side ? 5 : 4, o.tangents));
        kids.push_back(g.node(std::string("Bussard_") + P, -1, {x, 18, -45}, {}, {rotor}));
      } else {
        Geo cap;
        ellipsoid(cap, {x, 18, -45}, {17, 17, 14}, seg / 2, rings / 2);
        kids.push_back(g.node(std::string("Bussard_") + P + sfx, g.mesh(std::string("Bussard_") + P + sfx, cap, side ? 5 : 4, o.tangents)));
      }
    }
    {
      Geo d;
      cylinder(d, 0, -30, 88, 94, 34, seg / 2);
      kids.push_back(g.node("Deflector" + sfx, g.mesh("Deflector" + sfx, d, 6, o.tangents)));
    }
    if (lod <= 1) {
      Geo imp;
      box(imp, {-40, 34, -34}, {40, 52, -24});
      kids.push_back(g.node("Impulse_Main" + sfx, g.mesh("Impulse_Main" + sfx, imp, 7, o.tangents)));
      Geo nav_p, nav_s, strobe;
      ellipsoid(nav_p, {226, 40, 160}, {3, 3, 3}, 8, 4);
      ellipsoid(nav_s, {-226, 40, 160}, {3, 3, 3}, 8, 4);
      ellipsoid(strobe, {0, 67, 160}, {2.5f, 2.5f, 2.5f}, 8, 4);
      kids.push_back(g.node("NavLight_P" + sfx, g.mesh("NavLight_P" + sfx, nav_p, 8, o.tangents)));
      kids.push_back(g.node("NavLight_S" + sfx, g.mesh("NavLight_S" + sfx, nav_s, 9, o.tangents)));
      kids.push_back(g.node("Strobe" + sfx, g.mesh("Strobe" + sfx, strobe, 10, o.tangents)));
    }
    if (lod == 0) {
      Geo dome, gr;
      ellipsoid(dome, {0, 62, 160}, {22, 8, 22}, seg / 2, rings / 2);
      box(gr, {-30, -78, -150}, {30, -72, -40});
      kids.push_back(g.node("BridgeDome", g.mesh("BridgeDome", dome, 11, o.tangents)));
      kids.push_back(g.node("VentralGrille", g.mesh("VentralGrille", gr, 12, o.tangents)));
    }
    return o.lods ? g.node("LOD" + std::to_string(lod), -1, {}, {}, kids) : -1;
  };

  Json scene_nodes = Json::array();
  if (o.lods) {
    scene_nodes.push(Json::number(build_lod(0, o.detail)));
    scene_nodes.push(Json::number(build_lod(1, std::max(8, o.detail / 3))));
    scene_nodes.push(Json::number(build_lod(2, 8)));
  } else {
    const std::size_t before = g.nodes.size();
    build_lod(0, o.detail);
    for (std::size_t k = before; k < g.nodes.size(); ++k) {
      bool child = false;  // only nodes that are no one's child
      for (const Json& nd : g.nodes.items())
        for (const Json& c : nd["children"].items())
          if (std::size_t(c.as_number()) == k) child = true;
      if (!child) scene_nodes.push(Json::number(double(k)));
    }
  }

  if (o.attachments) {
    // direction = the node's local +Y; a quarter turn about X points it along +Z (forward)
    const Quat fwd = Quat::axis_angle({1, 0, 0}, kPi / 2), aft = Quat::axis_angle({1, 0, 0}, -kPi / 2), down = Quat::axis_angle({1, 0, 0}, kPi);
    std::vector<int> ap;
    ap.push_back(g.node("AP_Phaser_SaucerDorsal", -1, {0, 66, 120}));
    ap.push_back(g.node("AP_Phaser_SaucerVentral", -1, {0, 14, 120}, down));
    ap.push_back(g.node("AP_Torpedo_Fwd", -1, {0, 8, 60}, fwd));
    ap.push_back(g.node("AP_Torpedo_Aft", -1, {0, -40, -250}, aft));
    ap.push_back(g.node("AP_Tractor_Aft", -1, {0, -70, -240}, down));
    ap.push_back(g.node("AP_Engine_Nacelle_P", -1, {120, 18, -292}, aft));
    ap.push_back(g.node("AP_Engine_Nacelle_S", -1, {-120, 18, -292}, aft));
    ap.push_back(g.node("AP_Engine_Impulse_Main", -1, {0, 43, -36}, aft));
    ap.push_back(g.node("AP_Shield_Centre", -1, {0, 10, 20}));
    ap.push_back(g.node("AP_Damage_01", -1, {80, 55, 200}));
    ap.push_back(g.node("AP_Damage_02", -1, {0, -50, -120}));
    ap.push_back(g.node("AP_Shuttle_Main", -1, {0, -28, -258}, aft));
    scene_nodes.push(Json::number(g.node("Attachments", -1, {}, {}, ap)));
  }

  if (o.animation && o.lods) {
    // Bussard_Spin: both rotors turn once every 2 s (five keys so each step is a quarter turn)
    std::vector<float> times = {0, 0.5f, 1.0f, 1.5f, 2.0f}, rot;
    for (int k = 0; k < 5; ++k) {
      const Quat q = Quat::axis_angle({0, 0, 1}, kPi / 2 * float(k));
      rot.insert(rot.end(), {q.x, q.y, q.z, q.w});
    }
    Json samplers = Json::array(), channels = Json::array();
    const int in = g.accessor(times, 1, true, 0), out = g.accessor(rot, 4, false, 0);
    Json s = Json::object();
    s.set("input", Json::number(in));
    s.set("output", Json::number(out));
    s.set("interpolation", Json::string("LINEAR"));
    samplers.push(s);
    for (std::size_t k = 0; k < g.nodes.size(); ++k) {
      const std::string nm = g.nodes[k]["name"].as_string();
      if (nm != "BussardRotor_P" && nm != "BussardRotor_S") continue;
      Json ch = Json::object(), tg = Json::object();
      ch.set("sampler", Json::number(0));
      tg.set("node", Json::number(double(k)));
      tg.set("path", Json::string("rotation"));
      ch.set("target", tg);
      channels.push(ch);
    }
    Json a = Json::object();
    a.set("name", Json::string("Bussard_Spin"));
    a.set("samplers", samplers);
    a.set("channels", channels);
    g.animations.push(a);
  }

  Json root = Json::object();
  Json asset = Json::object();
  asset.set("version", Json::string("2.0"));
  asset.set("generator", Json::string("OpenAFU test ship"));
  root.set("asset", asset);
  Json used = Json::array();
  used.push(Json::string("KHR_materials_emissive_strength"));
  root.set("extensionsUsed", used);
  root.set("scene", Json::number(0));
  Json scene = Json::object();
  scene.set("nodes", scene_nodes);
  Json scenes = Json::array();
  scenes.push(scene);
  root.set("scenes", scenes);
  root.set("nodes", g.nodes);
  root.set("meshes", g.meshes);
  root.set("materials", g.materials);
  root.set("images", g.images);
  root.set("textures", g.textures);
  Json sampler = Json::object();
  sampler.set("magFilter", Json::number(9729));
  sampler.set("minFilter", Json::number(9987));
  Json samplers = Json::array();
  samplers.push(sampler);
  root.set("samplers", samplers);
  if (g.animations.size()) root.set("animations", g.animations);
  root.set("accessors", g.accessors);
  root.set("bufferViews", g.views);
  while (g.bin.size() % 4) g.bin.push_back(0);
  Json buf = Json::object();
  buf.set("byteLength", Json::number(double(g.bin.size())));
  Json bufs = Json::array();
  bufs.push(buf);
  root.set("buffers", bufs);

  std::string json = root.dump();
  while (json.size() % 4) json += ' ';
  std::vector<std::uint8_t> out;
  auto u32 = [&](std::uint32_t v) { for (int k = 0; k < 4; ++k) out.push_back(std::uint8_t(v >> (8 * k))); };
  u32(0x46546C67);  // "glTF"
  u32(2);
  u32(std::uint32_t(12 + 8 + json.size() + 8 + g.bin.size()));
  u32(std::uint32_t(json.size()));
  u32(0x4E4F534A);  // JSON
  out.insert(out.end(), json.begin(), json.end());
  u32(std::uint32_t(g.bin.size()));
  u32(0x004E4942);  // BIN
  out.insert(out.end(), g.bin.begin(), g.bin.end());
  return out;
}

std::string test_ship_config_json() {
  return R"({
  // OpenAFU enhancement ship description (asset contract: docs/agent-notes/enhanced-models-asset-contract.md)
  "format": "openafu-ship",
  "version": 1,
  "name": "Test-Ship",
  "faction": "Test",
  "class": "Procedural",
  "replaces": [],
  "length_m": 640,
  "variants": {
    "tactical": { "file": "tactical.glb",
                  "lods": [ { "lod": 0, "min_screen": 0.25 }, { "lod": 1, "min_screen": 0.06 }, { "lod": 2 } ] },
    "cinematic": { "file": "cinematic.glb" }
  },
  "fit": { "mode": "none" },
  "emission": {
    "Windows":    { "strength": 1.2, "colour": [1.0, 0.92, 0.8] },
    "Nacelle_*":  { "strength": 1.0, "pattern": "pulse", "period": 3.0, "min": 0.8 },
    "Bussard_*":  { "strength": 1.0 },
    "NavLight_*": { "strength": 1.0, "pattern": "blink", "period": 2.0, "duty": 0.6 },
    "Strobe":     { "strength": 1.0, "pattern": "strobe", "period": 1.6, "duty": 0.04, "flashes": 2 }
  },
  "animations": { "idle": ["Bussard_Spin"] },
  "tactical": { "shadows": false },
  "cinematic": { "shadows": true }
}
)";
}

std::string test_cinematic_json() {
  return R"({
  "format": "openafu-cinematic",
  "version": 1,
  "name": "Test fly-by",
  "replaces": [],
  "duration": 12,
  "aspect": "fill",
  "audio": { "source": "none" },
  "environment": { "starfield": { "count": 6000, "seed": 7, "brightness": 1.0 }, "ambient": [0.02, 0.025, 0.035], "exposure": 1.0, "bloom": 1.0 },
  "lights": [ { "id": "sun", "type": "directional", "direction": [-0.5, -0.35, -0.8], "colour": [1.0, 0.96, 0.9], "intensity": 4, "shadows": true } ],
  "objects": [
    { "id": "ship", "model": "Test-Ship", "variant": "cinematic", "position": [0, 0, 0], "rotation": [0, 0, 0], "animation": "Bussard_Spin" },
    { "id": "planet", "planet": { "radius": 30000, "colour": [0.2, 0.26, 0.36], "atmosphere": [0.4, 0.6, 1.0], "atmosphere_thickness": 0.025, "spin_period": 900 },
      "position": [-30000, -42000, -60000] }
  ],
  "camera": { "position": [700, 120, 900], "look_at": "ship", "fov": 35 },
  "tracks": [
    { "target": "ship.position", "keys": [ [0, [0, 0, -400]], [12, [0, 0, 1400], "in_out"] ] },
    { "target": "camera.position", "ease": "spline",
      "keys": [ [0, [700, 120, 900]], [4, [650, 30, 600]], [8, [-600, 60, 1300]], [12, [-500, 90, 2300]] ] },
    { "target": "camera.fov", "keys": [ [0, 35], [6, 28, "in_out"], [12, 40, "in_out"] ] },
    { "target": "ship.emission.Nacelle_*", "keys": [ [0, 0.2], [3, 1.0, "out"], [9, 1.0], [11, 4.0, "in"] ] },
    { "target": "env.warp", "keys": [ [0, 0], [10.5, 0], [12, 1, "in"] ] },
    { "target": "env.flash", "keys": [ [0, 0], [11.7, 0], [11.85, 1, "out"], [12, 0] ] }
  ],
  "events": [ { "t": 11.7, "type": "marker", "name": "warp flash" } ]
}
)";
}

bool write_test_enhancements(const std::string& root, std::string& error) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path ship = utf8_path(root) / "Models" / "Test-Ship";
  const fs::path cin = utf8_path(root) / "Cinematics";
  fs::create_directories(ship, ec);
  fs::create_directories(cin, ec);
  if (ec) { error = "cannot create folders under " + root + ": " + ec.message(); return false; }
  auto u8 = [](const fs::path& p) { const auto s = p.u8string(); return std::string(reinterpret_cast<const char*>(s.data()), s.size()); };
  TestShipOptions tac;
  tac.detail = 32;
  tac.texture_size = 256;
  TestShipOptions cine;
  cine.detail = 96;
  cine.texture_size = 1024;
  cine.tangents = false;
  if (!write_file(u8(ship / "tactical.glb"), make_test_ship_glb(tac)) || !write_file(u8(ship / "cinematic.glb"), make_test_ship_glb(cine)) ||
      !write_text(u8(ship / "ship.json"), test_ship_config_json()) || !write_text(u8(cin / "test_flyby.json"), test_cinematic_json())) {
    error = "cannot write the test files under " + root;
    return false;
  }
  return true;
}

}  // namespace afu::enhance
