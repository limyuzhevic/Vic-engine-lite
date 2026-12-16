#include "accessories.hpp"
#include <map>
#include <mutex>

namespace viclite::accessories {
namespace {
std::map<long long, MeshPtr>& cache() { static std::map<long long, MeshPtr> c; return c; }
std::mutex& cacheMu() { static std::mutex m; return m; }

void flatten(const Value& arr, std::vector<float>& out) {
  out.reserve(arr.arr.size() * 3);
  for (auto& v : arr.arr)
    for (auto& x : v.arr) out.push_back((float)x.n());
}
}  // namespace

MeshPtr load(long long assetId) {
  std::lock_guard<std::mutex> lk(cacheMu());
  auto it = cache().find(assetId);
  if (it != cache().end()) return it->second;
  MeshPtr mesh;
  fs::path p = rootDir() / "library/accessories" / (std::to_string(assetId) + ".json");
  if (fs::exists(p)) {
    try {
      Value d = vjson::parse(readFile(p.string()));
      auto m = std::make_shared<Mesh>();
      m->part = d.at("part").s("Head");
      for (auto& gd : d.at("groups").arr) {
        Group g;
        flatten(gd.at("verts"), g.verts);
        flatten(gd.at("normals"), g.normals);
        flatten(gd.at("uvs"), g.uvs);
        for (auto& f : gd.at("faces").arr)
          for (auto& x : f.arr) g.faces.push_back((int)x.n());
        auto& tint = gd.at("tint").arr;
        for (int i = 0; i < 3 && i < (int)tint.size(); i++) g.tint[i] = (float)tint[i].n(1);
        g.alpha = (float)gd.at("alpha").n(1);
        std::string tex = gd.at("texture").s();
        if (!tex.empty()) g.tex = r6::libraryTexture("accessories/" + tex);
        // Renderer indexes verts/uvs by face index unchecked: only keep
        // groups that are provably in range (corrupt cache -> box fallback).
        size_t nv = g.verts.size() / 3;
        bool ok = !g.faces.empty() && g.faces.size() % 3 == 0 &&
                  g.verts.size() % 3 == 0 && g.normals.size() == g.verts.size() &&
                  g.uvs.size() == nv * 2;
        if (ok)
          for (int idx : g.faces)
            if (idx < 0 || (size_t)idx >= nv) { ok = false; break; }
        if (ok) m->groups.push_back(std::move(g));
      }
      if (!m->groups.empty()) mesh = m;
    } catch (...) {
      mesh = nullptr;  // corrupt cache -> box fallback, never crash a render
    }
  }
  cache()[assetId] = mesh;
  return mesh;
}

}  // namespace viclite::accessories
