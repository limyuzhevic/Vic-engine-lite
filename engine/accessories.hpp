#pragma once
// Real Roblox accessory meshes (hair / hats / glasses / beard / ...).
// tools/fetch_accessories.py downloads each cast accessory via Open Cloud
// legacy-asset, parses the .rbxm Handle/Attachment/SpecialMesh and converts
// it to library/accessories/<asset_id>.json (+ texture PNG, git-ignored
// cache). Verts are body-part-local studs (Roblox axes: y up, front -z),
// already attachment-aligned, so the renderer just places them on the part.
// Accessory meshes/textures are Roblox catalog items by their creators.
#include "core.hpp"
#include "r6.hpp"
#include <memory>
#include <string>
#include <vector>

namespace viclite::accessories {

struct Group {
  std::vector<float> verts;    // xyz, part-local studs
  std::vector<float> normals;  // xyz
  std::vector<float> uvs;      // uv (v down, as stored in .mesh)
  std::vector<int> faces;      // 3 indices per face
  r6::TexPtr tex;
  float tint[3] = {1, 1, 1};
  float alpha = 1;
};
struct Mesh {
  std::string part;  // Head | Torso | Left Arm | Right Arm
  std::vector<Group> groups;
  long faceCount() const {
    long n = 0;
    for (auto& g : groups) n += (long)g.faces.size() / 3;
    return n;
  }
};
using MeshPtr = std::shared_ptr<const Mesh>;

// Cached load by catalog asset id; nullptr if not fetched yet
// (run: python3 tools/fetch_accessories.py) -> renderer falls back to boxes.
MeshPtr load(long long assetId);

}  // namespace viclite::accessories
