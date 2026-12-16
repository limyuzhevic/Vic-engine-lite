#include "viccpp.hpp"
#include "animation.hpp"
#include "accessories.hpp"
#include "avatar_render.hpp"
#include "logic.hpp"
#include "r6.hpp"
#include "r6_mesh.hpp"
#include "captions.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <mutex>
#include <thread>

namespace viclite::viccpp {
namespace {

// ---------- math ----------
struct V3 { float x, y, z; };
struct Col { float r, g, b; };
Col colOf(RGB c) { return {c.r / 255.f, c.g / 255.f, c.b / 255.f}; }
Col mul(Col c, float f) { return {c.r * f, c.g * f, c.b * f}; }
uint8_t byte(float v) { return (uint8_t)std::max(0.f, std::min(255.f, v * 255.f + 0.5f)); }

struct Tri {
  V3 v[3];
  Col c[3];        // per-vertex colour / lighting factor when textured
  float alpha = 1; // <1 = transparent pass (shadows)
  bool shadow = false;
  float uv[3][2] = {};
  r6::TexPtr tex;  // classic clothing / face decal
  Col base{1,1,1}; // body colour under transparent texels
  bool alphaTest = false;  // discard transparent texels (face decal)
};

// ---------- persistent thread pool (tile jobs) ----------
struct Pool {
  std::vector<std::thread> th;
  std::mutex m;
  std::condition_variable cvGo, cvDone;
  std::function<void(int)> job;
  std::atomic<int> next{0};
  int total = 0, doneWorkers = 0;
  uint64_t gen = 0;
  bool stop = false;
  explicit Pool(int n) {
    for (int i = 0; i < n; i++) th.emplace_back([this] { worker(); });
  }
  ~Pool() {
    { std::lock_guard<std::mutex> lk(m); stop = true; gen++; }
    cvGo.notify_all();
    for (auto& t : th) t.join();
  }
  void worker() {
    uint64_t seen = 0;
    for (;;) {
      std::function<void(int)> j;
      int tot;
      { std::unique_lock<std::mutex> lk(m);
        cvGo.wait(lk, [&] { return stop || gen != seen; });
        if (stop) return;
        seen = gen; j = job; tot = total; }
      for (;;) { int i = next.fetch_add(1); if (i >= tot) break; j(i); }
      { std::lock_guard<std::mutex> lk(m);
        if (++doneWorkers == (int)th.size()) cvDone.notify_one(); }
    }
  }
  // Run fn(i) for i in [0,n) across the pool; caller also works.
  void parallel(int n, const std::function<void(int)>& fn) {
    if (th.empty() || n <= 1) { for (int i = 0; i < n; i++) fn(i); return; }
    { std::lock_guard<std::mutex> lk(m);
      job = fn; total = n; doneWorkers = 0; next = 0; gen++; }
    cvGo.notify_all();
    for (;;) { int i = next.fetch_add(1); if (i >= n) break; fn(i); }
    std::unique_lock<std::mutex> lk(m);
    cvDone.wait(lk, [&] { return doneWorkers == (int)th.size(); });
  }
  int size() const { return (int)th.size() + 1; }
};

// ---------- scene building ----------
struct Scene {
  std::vector<Tri> opaque, transparent;
  void quad(V3 a, V3 b, V3 c, V3 d, Col ca, Col cb, Col cc, Col cd) {
    opaque.push_back(Tri{{a, b, c}, {ca, cb, cc}, 1.f, false});
    opaque.push_back(Tri{{a, c, d}, {ca, cc, cd}, 1.f, false});
  }
  // Axis-aligned box: centre x/z, bottom y. Face shading from light dir,
  // gradient: top vertices lighter, bottom darker (cheap AO feel).
  void box(float x, float y, float z, float w, float h, float d, RGB rgb,
           bool gradient, bool shadow, float shadowSoft) {
    Col base = colOf(rgb);
    float x0 = x - w / 2, x1 = x + w / 2, y0 = y, y1 = y + h, z0 = z - d / 2, z1 = z + d / 2;
    // light from upper-left-front; per-face factor + vertical gradient
    auto face = [&](V3 a, V3 b, V3 c, V3 e, float f) {
      float gt = gradient ? 1.10f : 1.f, gb = gradient ? 0.86f : 1.f;
      // a,b = bottom edge, c,e = top edge (callers order accordingly)
      quad(a, b, c, e, mul(base, f * gb), mul(base, f * gb),
           mul(base, f * gt), mul(base, f * gt));
    };
    // outward winding (for backface culling): a,b bottom, c,d top
    face({x1,y0,z0},{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}, 1.00f);          // front
    face({x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}, 0.62f);          // back
    face({x1,y0,z1},{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}, 0.76f);          // right
    face({x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}, 0.88f);          // left
    // top (bright) / bottom (dark): gradient across depth
    quad({x0,y1,z1},{x1,y1,z1},{x1,y1,z0},{x0,y1,z0},
         mul(base,1.05f),mul(base,1.05f),mul(base,1.22f),mul(base,1.22f));
    quad({x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1},
         mul(base,0.5f),mul(base,0.5f),mul(base,0.5f),mul(base,0.5f));
    if (shadow && y + h > 0.15f) blobShadow(x, y, z, w, d, shadowSoft);
  }
  void blobShadow(float x, float y, float z, float w, float d, float shadowSoft) {
    {  // blob shadow on ground, offset by light
      float off = 0.14f + y * 0.25f, sx = x + off, sz = z + off * 0.5f;
      float sw = w * (0.68f + y * 0.10f), sd = d * (0.68f + y * 0.10f);
      int layers = shadowSoft > 0 ? 3 : 1;
      for (int i = layers - 1; i >= 0; i--) {
        float grow = 1.f + i * shadowSoft, a = 0.18f / (i + 1);
        float hw = sw * grow / 2, hd = sd * grow / 2, yy = 0.015f + i * 0.004f;
        Col black{0.02f, 0.05f, 0.02f};
        transparent.push_back(Tri{{{sx-hw,yy,sz-hd},{sx+hw,yy,sz-hd},{sx+hw,yy,sz+hd}},
                                  {black,black,black}, a, true});
        transparent.push_back(Tri{{{sx-hw,yy,sz-hd},{sx+hw,yy,sz+hd},{sx-hw,yy,sz+hd}},
                                  {black,black,black}, a, true});
      }
    }
  }
  // Textured box (classic clothing): per-face UV rects from 585x559 template.
  void boxTex(float x, float y, float z, float w, float h, float d, RGB baseRgb,
              const r6::TexPtr& tex, const r6::FaceUV& uv, bool gradient,
              bool shadow, float shadowSoft) {
    if (!tex) { box(x, y, z, w, h, d, baseRgb, gradient, shadow, shadowSoft); return; }
    float x0=x-w/2,x1=x+w/2,y0=y,y1=y+h,z0=z-d/2,z1=z+d/2;
    auto face=[&](V3 a,V3 b,V3 c,V3 e,float f,const r6::UVRect& r){
      float gt=gradient?1.06f:1.f, gb=gradient?0.92f:1.f;
      float u0=r.x/585.f,u1=(r.x+r.w)/585.f,v0=r.y/559.f,v1=(r.y+r.h)/559.f;
      Tri t1{{a,b,c},{mul({1,1,1},f*gb),mul({1,1,1},f*gb),mul({1,1,1},f*gt)},1.f,false,
             {{u1,v1},{u0,v1},{u0,v0}},tex,colOf(baseRgb),false};
      Tri t2{{a,c,e},{mul({1,1,1},f*gb),mul({1,1,1},f*gt),mul({1,1,1},f*gt)},1.f,false,
             {{u1,v1},{u0,v0},{u1,v0}},tex,colOf(baseRgb),false};
      opaque.push_back(t1); opaque.push_back(t2);
    };
    face({x1,y0,z0},{x0,y0,z0},{x0,y1,z0},{x1,y1,z0},1.00f,uv.front);
    face({x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1},0.62f,uv.back);
    face({x1,y0,z1},{x1,y0,z0},{x1,y1,z0},{x1,y1,z1},0.76f,uv.right);
    face({x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0},0.88f,uv.left);
    face({x0,y1,z1},{x1,y1,z1},{x1,y1,z0},{x0,y1,z0},1.12f,uv.top);
    face({x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1},0.5f,uv.bottom);
    if (shadow) blobShadow(x, y, z, w, d, shadowSoft);
  }
};

void addProp(Scene& s, const Value& p, bool grad, bool shadow, float soft) {
  std::string kind = p.at("kind").s("box");
  float x = (float)p.at("x").n(), z = (float)p.at("z").n();
  float y0 = (float)p.at("y").n();
  float sc = (float)p.at("scale").n(1.0); if (sc <= 0) sc = 1;
  RGB col = hexcol(p.at("color").s("#ffd166"));
  RGB roof = hexcol(p.at("roof").s("#c1121f"));
  RGB acc = hexcol(p.at("accent").s("#ffffff"));
  auto B = [&](float dx, float dy, float dz, float w, float h, float d, RGB c, bool sh=false) {
    s.box(x+dx*sc, y0+dy*sc, z+dz*sc, w*sc, h*sc, d*sc, c, grad, sh && shadow, soft);
  };
  auto windows = [&](float w, float h, float d, int cols, int rows, RGB wc, float yOff=0) {
    for (int i = 0; i < cols; i++) for (int j = 0; j < rows; j++) {
      float wx = cols == 1 ? 0 : -w/2 + w*(i+0.5f)/cols;
      float wy = yOff + h*(j+0.62f)/(rows+0.35f);
      B(wx, wy, -d/2-0.035f, w/cols*0.52f, h/rows*0.48f, 0.07f, wc);
    }
  };
  if (kind == "house" || kind == "building" || kind == "school" || kind == "hospital" ||
      kind == "shop" || kind == "pizza_shop") {
    float w=(float)p.at("w").n(kind=="house"?1.9:3.4), h=(float)p.at("h").n(kind=="house"?1.6:2.6),
          d=(float)p.at("d").n(1.4);
    B(0,0,0,w,h,d,col,true);
    B(0,h,0,w*1.08f,0.34f,d*1.12f,roof);
    if (kind=="house") { B(0,h+0.34f,0,w*0.72f,0.3f,d*0.8f,roof); }
    int cols = std::max(2,(int)(w/0.85f)), rows = std::max(1,(int)(h/1.05f));
    windows(w,h,d,cols,rows, kind=="hospital"?hexcol("#caf0f8"):hexcol("#bde0fe"));
    B(0,0,-d/2-0.06f,0.55f,1.0f,0.08f,hexcol("#5a3a1a"));  // door
    if (kind=="school" || kind=="shop" || kind=="pizza_shop") {
      B(0,h+0.42f,-d/2-0.05f,w*0.62f,0.42f,0.1f,acc);       // sign board
      B(0,h+0.52f,-d/2-0.12f,w*0.48f,0.16f,0.06f,roof);
    }
    if (kind=="hospital") {  // red cross
      B(0,h+0.45f,-d/2-0.08f,0.72f,0.24f,0.1f,hexcol("#ffffff"));
      B(0,h+0.32f,-d/2-0.14f,0.24f,0.5f,0.08f,hexcol("#e63946"));
      B(0,h+0.45f,-d/2-0.15f,0.62f,0.2f,0.08f,hexcol("#e63946"));
    }
    if (kind=="pizza_shop") {  // pizza disc on sign
      B(0,h+0.48f,-d/2-0.16f,0.62f,0.62f,0.08f,hexcol("#f4a261"));
      B(-0.15f,h+0.62f,-d/2-0.22f,0.16f,0.16f,0.05f,hexcol("#c1121f"));
      B(0.16f,h+0.42f,-d/2-0.22f,0.16f,0.16f,0.05f,hexcol("#c1121f"));
    }
    if (kind=="school") { B(-w/2+0.25f,h+0.34f,0,0.09f,1.0f,0.09f,hexcol("#adb5bd"));
      B(-w/2+0.55f,h+1.05f,0,0.55f,0.34f,0.05f,acc); }      // flag
  } else if (kind == "tower" || kind == "castle_tower") {
    float w=(float)p.at("w").n(1.3), h=(float)p.at("h").n(3.2), d=(float)p.at("d").n(1.3);
    B(0,0,0,w,h,d,col,true);
    for (int i=-1;i<=1;i++) B(i*w*0.36f,h,0,w*0.24f,0.34f,d*1.05f,col); // battlements
    B(0,h+0.3f,0,w*0.78f,0.42f,d*0.78f,roof); B(0,h+0.72f,0,w*0.45f,0.42f,d*0.45f,roof);
    B(0,h+1.14f,0,0.07f,0.7f,0.07f,hexcol("#6c757d")); B(0.28f,h+1.45f,0,0.5f,0.3f,0.05f,acc);
    windows(w,h,d,1,2,hexcol("#ffe66d"));
    B(0,0,-d/2-0.04f,0.5f,0.95f,0.08f,hexcol("#3d2b1f"));
  } else if (kind == "wall" || kind == "gate") {
    float w=(float)p.at("w").n(3.2), h=(float)p.at("h").n(1.7), d=(float)p.at("d").n(0.7);
    if (kind=="gate") { B(-w*0.36f,0,0,w*0.28f,h,d,col,true); B(w*0.36f,0,0,w*0.28f,h,d,col,true);
      B(0,h*0.72f,0,w,h*0.28f,d,col); B(0,0,-d/2-0.03f,w*0.42f,h*0.7f,0.07f,hexcol("#5a3a1a")); }
    else { B(0,0,0,w,h,d,col,true);
      for (int i=0;i<5;i++) B(-w/2+w*(i+0.5f)/5,h,0,w*0.12f,0.28f,d*1.05f,col); }
  } else if (kind == "tree" || kind == "pine" || kind == "palm" || kind == "jungle_tree") {
    if (kind=="palm") {
      for(int i=0;i<4;i++) B(i*0.13f,i*0.55f,0,0.3f,0.6f,0.3f,hexcol("#9c6644"),i==0);
      float tx=0.52f, ty=2.25f;
      B(tx,ty,0,1.9f,0.18f,0.5f,hexcol("#2d6a4f")); B(tx,ty+0.16f,0,0.5f,0.18f,1.7f,hexcol("#40916c"));
      B(tx-0.65f,ty-0.28f,0,0.8f,0.16f,0.42f,hexcol("#40916c"));
      B(tx+0.65f,ty-0.28f,0,0.8f,0.16f,0.42f,hexcol("#2d6a4f"));
      B(tx-0.2f,ty-0.35f,-0.2f,0.28f,0.28f,0.28f,hexcol("#7f4f24"));
    } else if (kind=="pine") {
      B(0,0,0,0.32f,0.8f,0.32f,hexcol("#7f4f24"),true);
      RGB leaf = p.has("color")?col:hexcol("#1b4332");
      B(0,0.7f,0,1.5f,0.75f,1.5f,leaf); B(0,1.35f,0,1.15f,0.7f,1.15f,shade(leaf,1.15));
      B(0,1.95f,0,0.75f,0.65f,0.75f,shade(leaf,1.3));
      if (p.at("snow").b) { B(0,1.42f,0,1.2f,0.12f,1.2f,hexcol("#ffffff"));
        B(0,2.55f,0,0.5f,0.14f,0.5f,hexcol("#ffffff")); }
    } else {
      B(0,0,0,0.3f,1.1f,0.3f,hexcol("#7f4f24"),true);
      RGB leaf = p.has("color")?col:hexcol("#2d6a4f");
      float s2 = kind=="jungle_tree"?1.35f:1.0f;
      B(0,1.1f,0,1.15f*s2,1.15f*s2,1.15f*s2,leaf);
      B(0,2.05f*s2,0,0.8f*s2,0.55f,0.8f*s2,shade(leaf,1.25));
      if(kind=="jungle_tree"){ B(-0.75f,0.8f,-0.3f,0.12f,1.5f,0.12f,hexcol("#40916c"));
        B(0.75f,0.6f,-0.2f,0.12f,1.8f,0.12f,hexcol("#2d6a4f")); }
    }
  } else if (kind == "fountain") {
    B(0,0,0,1.7f,0.45f,1.7f,hexcol("#adb5bd"),true);
    B(0,0.42f,0,1.45f,0.1f,1.45f,hexcol("#48cae4"));
    B(0,0.45f,0,0.35f,0.8f,0.35f,hexcol("#ced4da"));
    B(0,1.25f,0,0.55f,0.4f,0.55f,hexcol("#90e0ef"));
  } else if (kind == "road" || kind == "crosswalk" || kind == "path" || kind == "runway") {
    float w=(float)p.at("w").n(9), d=(float)p.at("d").n(1.7);
    RGB surf = kind=="path"?col:hexcol(p.at("color").s("#343a40"));
    B(0,0.01f,0,w,0.07f,d,surf);
    if (kind=="crosswalk") for(int i=0;i<7;i++)
      B(-w/2+w*(i+0.5f)/7,0.09f,0,w/7*0.55f,0.035f,d*0.86f,hexcol("#ffffff"));
    else if (kind!="path") for(int i=0;i<6;i++)
      B(-w/2+w*(i+0.5f)/6,0.09f,0,w/6*0.45f,0.035f,0.14f,hexcol("#ffd60a"));
    else for(int i=0;i<5;i++) B(0,0.09f,-d/2+d*(i+0.5f)/5,w*0.8f,0.03f,0.1f,shade(surf,0.82));
  } else if (kind == "traffic_light") {
    B(0,0,0,0.14f,2.5f,0.14f,hexcol("#495057"),true);
    B(0,1.75f,-0.12f,0.48f,1.05f,0.34f,hexcol("#212529"));
    B(0,2.42f,-0.32f,0.27f,0.27f,0.07f,hexcol("#e63946"));
    B(0,2.08f,-0.32f,0.27f,0.27f,0.07f,hexcol("#ffd60a"));
    B(0,1.74f,-0.32f,0.27f,0.27f,0.07f,hexcol("#2ec4b6"));
  } else if (kind == "car" || kind == "bus") {
    float w=kind=="bus"?2.5f:1.9f;
    B(0,0.32f,0,w,0.55f,0.95f,col,true);
    B(kind=="bus"?0:-0.08f,0.87f,0,w*0.58f,0.52f,0.88f,shade(col,1.12));
    windows(w*0.58f,0.52f,0.88f,kind=="bus"?4:2,1,hexcol("#caf0f8"),0.82f);
    // shift window band up is approximated by cabin colour; wheels:
    for(float wx:{-w*0.34f,w*0.34f}) for(float wz:{-0.5f,0.5f})
      B(wx,0,wz,0.42f,0.42f,0.16f,hexcol("#212529"));
    B(-w/2-0.03f,0.48f,-0.28f,0.07f,0.2f,0.24f,hexcol("#ffe66d"));
  } else if (kind == "desk" || kind == "table") {
    B(0,0.72f,0,1.25f,0.12f,0.75f,col,true);
    for(float dx:{-0.52f,0.52f}) for(float dz:{-0.28f,0.28f})
      B(dx,0,dz,0.11f,0.72f,0.11f,hexcol("#6c757d"));
    B(-0.28f,0.84f,-0.08f,0.42f,0.08f,0.3f,acc);  // book/paper
  } else if (kind == "chair" || kind == "bench" || kind == "sofa" || kind == "bed") {
    if(kind=="bed"){ B(0,0.25f,0,1.15f,0.35f,2.0f,col,true); B(0,0.6f,0.35f,1.05f,0.16f,1.25f,acc);
      B(0,0.6f,-0.72f,0.85f,0.18f,0.42f,hexcol("#ffffff")); B(0,0,0.95f,1.15f,0.85f,0.14f,hexcol("#7f4f24")); }
    else if(kind=="sofa"){ B(0,0.32f,0,1.8f,0.5f,0.85f,col,true); B(0,0.82f,0.34f,1.8f,0.65f,0.2f,shade(col,0.9));
      B(-0.82f,0.55f,0,0.24f,0.62f,0.85f,shade(col,0.85)); B(0.82f,0.55f,0,0.24f,0.62f,0.85f,shade(col,0.85)); }
    else { float w=kind=="bench"?1.7f:0.72f;
      B(0,0.48f,0,w,0.13f,0.62f,col,true); B(0,0.95f,0.28f,w,0.72f,0.12f,col);
      for(float dx:{-w/2+0.12f,w/2-0.12f}) B(dx,0,-0.2f,0.11f,0.48f,0.11f,hexcol("#495057")); }
  } else if (kind == "blackboard" || kind == "sign" || kind == "billboard") {
    float w=(float)p.at("w").n(2.2), h=(float)p.at("h").n(1.25);
    B(-w*0.38f,0,0,0.13f,1.0f,0.13f,hexcol("#7f4f24"),true);
    B(w*0.38f,0,0,0.13f,1.0f,0.13f,hexcol("#7f4f24"));
    B(0,0.95f,0,w,h,0.14f,kind=="blackboard"?hexcol("#1b4332"):col);
    B(0,0.95f+h*0.32f,-0.1f,w*0.72f,0.13f,0.05f,acc);
    B(0,0.95f+h*0.58f,-0.1f,w*0.5f,0.13f,0.05f,acc);
  } else if (kind == "lamp" || kind == "street_lamp") {
    B(0,0,0,0.13f,2.6f,0.13f,hexcol("#495057"),true);
    B(0,2.6f,0,0.48f,0.42f,0.48f,hexcol("#ffe66d"));
    B(0,3.02f,0,0.62f,0.14f,0.62f,hexcol("#343a40"));
  } else if (kind == "umbrella") {
    B(0,0,0,0.1f,1.9f,0.1f,hexcol("#ffffff"),true);
    B(0,1.85f,0,1.9f,0.24f,1.9f,col); B(0,2.09f,0,1.25f,0.22f,1.25f,acc);
    B(0,2.31f,0,0.55f,0.2f,0.55f,col);
  } else if (kind == "rocket") {
    B(0,0.55f,0,0.95f,2.5f,0.95f,hexcol("#f8f9fa"),true);
    B(0,3.05f,0,0.72f,0.55f,0.72f,col); B(0,3.6f,0,0.42f,0.55f,0.42f,col);
    B(0,4.15f,0,0.16f,0.45f,0.16f,hexcol("#ffd60a"));
    B(0,2.05f,-0.52f,0.48f,0.48f,0.08f,hexcol("#48cae4"));
    B(-0.68f,0,0,0.42f,1.0f,0.16f,col); B(0.68f,0,0,0.42f,1.0f,0.16f,col);
    B(0,0.85f,0,1.02f,0.28f,1.02f,col);
  } else if (kind == "planet" || kind == "moon" || kind == "sun_prop") {
    float r=(float)p.at("w").n(1.25);
    B(0,y0?0:1.7f,0,r*1.55f,r*0.72f,r*1.2f,col); B(0,(y0?0:1.7f)+r*0.62f,0,r*1.1f,r*0.62f,r*0.95f,shade(col,1.12));
    B(0,(y0?0:1.7f)-r*0.55f,0,r*1.05f,r*0.55f,r*0.9f,shade(col,0.85));
    if(kind=="planet") B(0,(y0?0:1.7f)+r*0.25f,0,r*2.25f,0.14f,r*0.5f,acc); // ring
  } else if (kind == "lollipop" || kind == "candy_cane" || kind == "candy") {
    if(kind=="candy_cane"){ for(int i=0;i<5;i++) B(0,i*0.42f,0,0.3f,0.44f,0.3f,i%2?hexcol("#ffffff"):col,i==0);
      B(0.3f,2.1f,0,0.62f,0.3f,0.3f,col); B(0.58f,1.72f,0,0.3f,0.62f,0.3f,hexcol("#ffffff")); }
    else { B(0,0,0,0.13f,1.7f,0.13f,hexcol("#ffffff"),true);
      B(0,1.65f,0,1.05f,1.05f,0.28f,col); B(0,1.9f,-0.18f,0.68f,0.62f,0.08f,acc);
      B(0,2.08f,-0.24f,0.34f,0.3f,0.06f,col); }
  } else if (kind == "snowman") {
    B(0,0,0,1.05f,0.85f,0.9f,hexcol("#ffffff"),true);
    B(0,0.82f,0,0.8f,0.72f,0.72f,hexcol("#f8f9fa"));
    B(0,1.52f,0,0.58f,0.55f,0.55f,hexcol("#ffffff"));
    B(0,2.07f,0,0.72f,0.12f,0.72f,hexcol("#212529")); B(0,2.19f,0,0.46f,0.42f,0.46f,hexcol("#212529"));
    B(0,1.72f,-0.36f,0.13f,0.13f,0.28f,hexcol("#fb8500")); // carrot
    B(-0.72f,1.15f,0,0.62f,0.11f,0.11f,hexcol("#7f4f24")); B(0.72f,1.3f,0,0.62f,0.11f,0.11f,hexcol("#7f4f24"));
    B(0,1.38f,0,0.66f,0.18f,0.62f,col); // scarf
  } else if (kind == "volcano" || kind == "mountain" || kind == "rock") {
    float w=(float)p.at("w").n(2.6), h=(float)p.at("h").n(2.4);
    RGB base = kind=="volcano"?hexcol(p.at("color").s("#6c5849")):col;
    B(0,0,0,w,h*0.38f,w*0.82f,base,true); B(0,h*0.36f,0,w*0.72f,h*0.34f,w*0.62f,shade(base,1.08));
    B(0,h*0.68f,0,w*0.45f,h*0.34f,w*0.42f,shade(base,1.18));
    if(kind=="volcano"){ B(0,h*0.98f,0,w*0.34f,0.18f,w*0.3f,hexcol("#ff5400"));
      B(0,h*0.55f,-w*0.3f,0.3f,h*0.5f,0.1f,hexcol("#ff8500")); }
    if(kind=="mountain") B(0,h*0.94f,0,w*0.3f,0.24f,w*0.28f,hexcol("#ffffff"));
  } else if (kind == "cloud") {
    B(0,0,0,1.7f,0.55f,0.8f,hexcol("#ffffff")); B(-0.45f,0.42f,0,0.85f,0.5f,0.7f,hexcol("#ffffff"));
    B(0.45f,0.36f,0,0.95f,0.55f,0.72f,hexcol("#f8f9fa"));
  } else if (kind == "fence") {
    float w=(float)p.at("w").n(3.4);
    for(int i=0;i<7;i++) B(-w/2+w*i/6,0,0,0.14f,0.95f,0.14f,col,i==0);
    B(0,0.62f,0,w,0.14f,0.1f,col); B(0,0.25f,0,w,0.14f,0.1f,col);
  } else if (kind == "slide" || kind == "swing") {
    if(kind=="slide"){ B(-0.75f,0,0,0.16f,1.7f,0.16f,hexcol("#4361ee"),true);
      B(0.1f,0.75f,0,1.8f,0.18f,0.62f,col); B(0.75f,0.18f,0,0.7f,0.16f,0.62f,shade(col,1.15));
      B(-0.75f,1.55f,0,0.75f,0.16f,0.7f,acc); }
    else { B(-1.05f,0,0,0.14f,2.1f,0.14f,hexcol("#4361ee"),true); B(1.05f,0,0,0.14f,2.1f,0.14f,hexcol("#4361ee"));
      B(0,2.05f,0,2.35f,0.16f,0.16f,hexcol("#4361ee"));
      for(float sx:{-0.55f,0.55f}){ B(sx-0.22f,0.85f,0,0.06f,1.2f,0.06f,hexcol("#adb5bd"));
        B(sx+0.22f,0.85f,0,0.06f,1.2f,0.06f,hexcol("#adb5bd")); B(sx,0.72f,0,0.62f,0.12f,0.45f,col); } }
  } else if (kind == "oven" || kind == "counter" || kind == "shelf" || kind == "fridge") {
    float w=(float)p.at("w").n(1.5), h=(float)p.at("h").n(1.35);
    B(0,0,0,w,h,0.85f,col,true);
    if(kind=="oven"){ B(0,0.28f,-0.47f,w*0.66f,0.62f,0.07f,hexcol("#212529"));
      B(0,h,-0.1f,w*0.8f,0.12f,0.6f,hexcol("#343a40")); }
    if(kind=="shelf") for(int j=0;j<3;j++){ B(0,0.35f+j*0.48f,-0.47f,w*0.86f,0.09f,0.06f,hexcol("#7f4f24"));
      for(int i=0;i<4;i++) B(-w*0.32f+i*w*0.21f,0.44f+j*0.48f,-0.47f,0.16f,0.34f,0.06f,
        i%3?acc:roof); }
    if(kind=="counter") B(0,h,0,w*1.08f,0.14f,0.98f,acc);
  } else if (kind == "pizza") {
    B(0,0,0,1.15f,0.16f,1.0f,hexcol("#f4a261"),true);
    B(-0.28f,0.16f,-0.18f,0.24f,0.08f,0.24f,hexcol("#c1121f"));
    B(0.3f,0.16f,0.16f,0.24f,0.08f,0.24f,hexcol("#c1121f"));
    B(0.05f,0.16f,-0.3f,0.2f,0.08f,0.2f,hexcol("#2d6a4f"));
  } else if (kind == "bush" || kind == "flower" || kind == "grass") {
    if(kind=="flower"){ B(0,0,0,0.09f,0.62f,0.09f,hexcol("#2d6a4f"),true);
      B(0,0.6f,0,0.42f,0.42f,0.3f,col); B(0,0.72f,-0.18f,0.18f,0.18f,0.07f,hexcol("#ffd60a")); }
    else { B(0,0,0,0.95f,0.62f,0.8f,p.has("color")?col:hexcol("#40916c"),true);
      B(-0.3f,0.52f,0,0.55f,0.42f,0.55f,hexcol("#2d6a4f")); B(0.32f,0.48f,0,0.5f,0.4f,0.5f,hexcol("#52b788")); }
  } else if (kind == "boat") {
    B(0,0.25f,0,2.1f,0.55f,0.85f,col,true); B(0,0.8f,0,0.14f,1.7f,0.14f,hexcol("#7f4f24"));
    B(0.42f,1.15f,0,0.78f,1.15f,0.07f,hexcol("#ffffff")); B(-0.32f,1.3f,0,0.5f,0.85f,0.07f,acc);
  } else if (kind=="fireball"||kind=="portal"||kind=="lightning"||kind=="explosion"||
             kind=="snow"||kind=="hearts"||kind=="stars"||kind=="magic") {
    float y = y0 ? y0 : 1.6f; RGB c = col;
    float core = kind=="portal" ? 0.9f : 0.55f;
    s.box(x,y,z,core*sc,core*sc,core*sc,c,grad,false,0);
    s.box(x,y+core*0.35f*sc,z,core*0.6f*sc,core*0.6f*sc,core*0.6f*sc,shade(c,1.5),grad,false,0);
    if(kind=="fireball"||kind=="explosion"){
      s.box(x-0.55f*sc,y+0.15f*sc,z,0.45f*sc,0.35f*sc,0.35f*sc,shade(c,1.25),grad,false,0);
      s.box(x-1.0f*sc,y+0.3f*sc,z,0.3f*sc,0.22f*sc,0.22f*sc,hexcol("#ffd166"),grad,false,0);
      s.box(x+0.5f*sc,y-0.2f*sc,z,0.3f*sc,0.3f*sc,0.3f*sc,shade(c,0.85),grad,false,0);
    }
    if(kind=="lightning"){ s.box(x+0.15f*sc,y+0.7f*sc,z,0.22f*sc,0.8f*sc,0.22f*sc,c,grad,false,0);
      s.box(x-0.1f*sc,y-0.75f*sc,z,0.18f*sc,0.7f*sc,0.18f*sc,shade(c,1.3),grad,false,0); }
    for(int i=0;i<6;i++){ float a=i*1.047f;
      s.box(x+std::cos(a)*0.85f*sc,y+(0.45f+std::sin(a)*0.55f)*sc,z,0.14f*sc,0.14f*sc,0.14f*sc,
            shade(c,1.35),grad,false,0); }
  } else {
    s.box(x, y0, z, (float)p.at("w").n(0.7)*sc, (float)p.at("h").n(0.7)*sc,
          (float)p.at("d").n(0.7)*sc, col, grad, shadow, soft);
  }
}

// Real R6 character: torso 2x2x1, limbs 1x2x1 flush, head 1.2 barrel
// (1 unit = 2 studs). Classic shirt/pants textures wrap torso/arms/legs.
void addCharacter(Scene& s, const Value& ch, double x, double z, double t,
                  bool speaking, double phase, const ActorState& st,
                  bool grad, bool shadow, float soft, bool tpose = false) {
  Pose pose = characterPose(t, speaking, phase);
  double bob = pose.bob * (1 - st.sit), swing = pose.swing;
  RGB skin = hexcol(ch.at("skin").s("#f5cd30")), torso = hexcol(ch.at("torso").s("#888888")),
      legs = hexcol(ch.at("legs").s("#444444")), hair = hexcol(ch.at("hair").s("#333333")),
      arms = hexcol(ch.at("arms").s(ch.at("torso").s("#888888")));
  std::string name = ch.at("name").s();
  auto shirtTex = r6::clothingTexture(name, "shirt");
  auto pantsTex = r6::clothingTexture(name, "pants");
  double cx = x + st.dx + (st.shake ? std::sin(t * 55 + phase) * 0.05 * st.shake : 0);
  double cz = z + st.dz, baseY = st.y + bob, sc = st.scale * ch.at("height").n(1.0);
  double cosR = std::cos(st.rotY), sinR = std::sin(st.rotY);
  // actor-local -> world (spin/fall/scale), returns centre/bottom/size
  auto xform = [&](double dx, double y, double dz, double w, double h, double d,
                   float& ox, float& oy, float& oz, float& ow, float& oh, float& od) {
    dx *= sc * r6::CHUNK_XZ; y *= sc * r6::CHUNK_Y; dz *= sc * r6::CHUNK_XZ;
    w *= sc * r6::CHUNK_XZ; h *= sc * r6::CHUNK_Y; d *= sc * r6::CHUNK_XZ;
    double rx = dx * cosR, rz = dz + dx * sinR * 0.6;
    double rw = std::max(0.07, w * std::abs(cosR));
    double cy = y + h / 2;
    double fx = rx * std::cos(st.tilt) + cy * std::sin(st.tilt);
    double fy = -rx * std::sin(st.tilt) + cy * std::cos(st.tilt);
    ox = (float)(cx + fx); oy = (float)(baseY + fy - h / 2); oz = (float)(cz + rz);
    ow = (float)rw; oh = (float)h; od = (float)d;
  };
  auto part = [&](double dx, double y, double dz, double w, double h, double d, RGB col,
                  bool sh = false) {
    float ox, oy, oz, ow, oh, od; xform(dx, y, dz, w, h, d, ox, oy, oz, ow, oh, od);
    s.box(ox, oy, oz, ow, oh, od, col, grad, sh, soft);
  };
  auto partTex = [&](double dx, double y, double dz, double w, double h, double d, RGB col,
                     const r6::TexPtr& tex, const r6::FaceUV& uv, bool sh = false) {
    float ox, oy, oz, ow, oh, od; xform(dx, y, dz, w, h, d, ox, oy, oz, ow, oh, od);
    s.boxTex(ox, oy, oz, ow, oh, od, col, tex, uv, grad, sh, soft);
  };
  double sitDrop = 0.55 * st.sit;
  // ---- REAL Roblox R6 mesh (engine/r6_mesh.hpp, converted from the
  // user-supplied glTF in assets/roblox_r6): bevelled torso/limbs + barrel
  // head at exact authored proportions. Clothes = each character's real
  // classic shirt/pants template on template UVs (transparent texels over
  // body colour); head = skin + classic face decal. Hair/accessories are
  // drawn on top by dressAvatar below.
  auto meshPart = [&](const r6mesh::Part& mp, double dx, double cy, double dz,
                      double pivX, double pivY, double rotZ, double rotX,
                      const r6::TexPtr& tex, RGB baseCol, double extra = 1.0) {
    double czr = std::cos(rotZ), szr = std::sin(rotZ);
    double cxr = std::cos(rotX), sxr = std::sin(rotX);
    for (int f = 0; f < mp.faceCount; f++) {
      Tri tri; tri.tex = tex; tri.base = colOf(baseCol);
      for (int k = 0; k < 3; k++) {
        int vi = mp.faces[f * 3 + k];
        // mesh studs -> engine local (front +z mesh -> -z engine, Y-180)
        double lx = -mp.verts[vi*3] * r6::STUD * r6::CHUNK_XZ * extra;
        double ly =  mp.verts[vi*3+1] * r6::STUD * r6::CHUNK_Y * extra;
        double lz = -mp.verts[vi*3+2] * r6::STUD * r6::CHUNK_XZ * extra;
        double nx = -mp.normals[vi*3], ny = mp.normals[vi*3+1], nz = -mp.normals[vi*3+2];
        // rotate around pivot (X then Z, for point/sit/tpose/wave)
        double px = lx - pivX, py = ly - pivY, pz = lz;
        double y1 = py * cxr - pz * sxr, z1 = py * sxr + pz * cxr;
        double x2 = px * czr - y1 * szr, y2 = px * szr + y1 * czr;
        double ny1 = ny * cxr - nz * sxr, nz1 = ny * sxr + nz * cxr;
        double nx2 = nx * czr - ny1 * szr, ny2 = nx * szr + ny1 * czr;
        // actor local -> world: chunky placement, spin Y, fall tilt Z, scale
        double ax = (dx * r6::CHUNK_XZ + pivX + x2) * sc;
        double ay = (cy * r6::CHUNK_Y + pivY + y2) * sc;
        double az = (dz * r6::CHUNK_XZ + z1) * sc;
        double rx = ax * cosR - az * sinR, rz = ax * sinR + az * cosR;
        double fx = rx * std::cos(st.tilt) + ay * std::sin(st.tilt);
        double fy = -rx * std::sin(st.tilt) + ay * std::cos(st.tilt);
        tri.v[k] = {(float)(cx + fx), (float)(baseY + fy), (float)(cz + rz)};
        double wnx = nx2 * cosR - nz1 * sinR, wnz = nx2 * sinR + nz1 * cosR;
        float light = (float)(0.66 + 0.46 * std::max(0.0,
            wnx * -0.35 + ny2 * 0.75 + wnz * -0.55));
        tri.c[k] = tex ? mul({1,1,1}, light) : mul(colOf(baseCol), light);
        tri.uv[k][0] = mp.uvs[vi*2]; tri.uv[k][1] = mp.uvs[vi*2+1];
      }
      s.opaque.push_back(tri);
    }
  };
  double legSwingA = st.walk ? std::sin(t * 9 + phase) * 0.55 * st.walk : 0;
  double sitA = st.sit * 1.45;  // legs swing forward when sitting
  // LEGS (hip pivot at top of leg)
  meshPart(r6mesh::RIGHT_LEG, -r6::LEG_X, 0.5, 0, 0, 0.5 * r6::CHUNK_Y,
           0, sitA + legSwingA, pantsTex, legs);
  meshPart(r6mesh::LEFT_LEG, r6::LEG_X, 0.5, 0, 0, 0.5 * r6::CHUNK_Y,
           0, sitA - legSwingA, pantsTex, legs);
  // TORSO
  meshPart(r6mesh::TORSO, 0, 1.5 - sitDrop, 0, 0, 0, 0, 0, shirtTex, torso);
  if (shadow) s.blobShadow((float)cx, 0, (float)cz, 1.35f, 0.7f, soft);
  // ARMS (shoulder pivot inner-top)
  double armSwing = swing * (0.4 + st.walk);
  double pivY = 0.5 * r6::CHUNK_Y, pivX = 0.25 * r6::CHUNK_XZ;
  if (tpose) {
    meshPart(r6mesh::RIGHT_ARM, -r6::ARM_X, 1.5 - sitDrop, 0, pivX, pivY, -1.52, 0, shirtTex, arms);
    meshPart(r6mesh::LEFT_ARM, r6::ARM_X, 1.5 - sitDrop, 0, -pivX, pivY, 1.52, 0, shirtTex, arms);
  } else {
    meshPart(r6mesh::RIGHT_ARM, -r6::ARM_X, 1.5 - sitDrop, 0, pivX, pivY,
             -st.armUp * 2.7, armSwing * 0.45, shirtTex, arms);
    if (st.wave > 0.05)
      meshPart(r6mesh::LEFT_ARM, r6::ARM_X, 1.5 - sitDrop, 0, -pivX, pivY,
               2.75 + std::sin(t * 11 + phase) * 0.35 * st.wave, 0, shirtTex, arms);
    else if (st.wave < -0.05)
      meshPart(r6mesh::LEFT_ARM, r6::ARM_X, 1.5 - sitDrop, 0, -pivX, pivY,
               0, 1.45, shirtTex, arms);
    else
      meshPart(r6mesh::LEFT_ARM, r6::ARM_X, 1.5 - sitDrop, 0, -pivX, pivY,
               st.armUp * 2.7, -armSwing * 0.45, shirtTex, arms);
  }
  // HEAD: real barrel mesh, extra chunky, real face atlas (or classic decal)
  {
    meshPart(r6mesh::HEAD, 0, 2.25 - sitDrop, 0, 0, 0, 0, 0,
             nullptr, skin, r6::HEAD_CHUNK);
    if (cosR > 0.25 && std::abs(st.tilt) < 0.6) {
      auto decal = r6::classicFaceTexture(speaking && pose.mouth > 1);
      double r = 0.3 * r6::CHUNK_XZ * r6::HEAD_CHUNK * sc, hh = 0.6 * r6::HEAD_CHUNK * sc;
      double cy = (2.25 - sitDrop) * r6::CHUNK_Y * sc;
      double fx = cy * std::sin(st.tilt), fy = cy * std::cos(st.tilt);
      const int FSEG = 10;
      for (int i = 0; i < FSEG; i++) {
        double a0 = -0.85 + 1.7 * i / FSEG, a1 = -0.85 + 1.7 * (i + 1) / FSEG;
        auto fp = [&](double a, double yOff) {
          return V3{(float)(cx + fx + std::sin(a) * r * 1.03),
                    (float)(baseY + fy + (yOff - 0.5) * hh),
                    (float)(cz - std::cos(a) * r * 1.03)};
        };
        float u0 = (float)(i / (double)FSEG), u1 = (float)((i + 1) / (double)FSEG);
        V3 p00 = fp(a0, 0.08), p10 = fp(a1, 0.08), p11 = fp(a1, 0.92), p01 = fp(a0, 0.92);
        Col white{1,1,1};
        s.opaque.push_back(Tri{{p10,p00,p01},{white,white,white},1.f,false,{{u1,1},{u0,1},{u0,0}},decal,colOf(skin),true});
        s.opaque.push_back(Tri{{p10,p01,p11},{white,white,white},1.f,false,{{u1,1},{u0,0},{u1,0}},decal,colOf(skin),true});
      }
    }
  }
  // ---- REAL Roblox accessory meshes (hair/hats/glasses/...), fetched by
  // tools/fetch_accessories.py into library/accessories/ (Open Cloud).
  // Verts are part-local studs, attachment-aligned; engine x mirrors
  // Roblox x (character right arm sits at -x here), so winding flips.
  std::vector<long long> realAcc;
  bool realHair = false;
  for (auto& a : ch.at("accessories").arr) {
    if (!a.has("asset_id")) continue;
    long long aid = llround(a.at("asset_id").n());
    auto mesh = accessories::load(aid);
    if (!mesh) continue;  // not fetched -> shaped-box fallback in dressAvatar
    double pcx = 0, pcy = 2.25 - sitDrop;  // Head centre
    if (mesh->part == "Torso") pcy = 1.5 - sitDrop;
    else if (mesh->part == "Left Arm") { pcx = r6::ARM_X; pcy = 1.5 - sitDrop; }
    else if (mesh->part == "Right Arm") { pcx = -r6::ARM_X; pcy = 1.5 - sitDrop; }
    RGB accCol = hexcol(a.at("color").s("#888888"));
    for (auto& g : mesh->groups) {
      for (size_t f = 0; f + 2 < g.faces.size(); f += 3) {
        Tri tri; tri.tex = g.tex; tri.base = colOf(accCol);
        tri.alphaTest = g.tex != nullptr;  // hair cards / glasses cut-outs
        for (int k = 0; k < 3; k++) {
          int vi = g.faces[f + (k == 1 ? 2 : k == 2 ? 1 : 0)];  // mirror flip
          double ax = (pcx - g.verts[vi*3] * r6::STUD) * sc;
          double ay = (pcy + g.verts[vi*3+1] * r6::STUD) * sc;
          double az = (g.verts[vi*3+2] * r6::STUD) * sc;
          double rx = ax * cosR - az * sinR, rz = ax * sinR + az * cosR;
          double fx = rx * std::cos(st.tilt) + ay * std::sin(st.tilt);
          double fy = -rx * std::sin(st.tilt) + ay * std::cos(st.tilt);
          tri.v[k] = {(float)(cx + fx), (float)(baseY + fy), (float)(cz + rz)};
          double nx = -g.normals[vi*3], ny = g.normals[vi*3+1], nz = g.normals[vi*3+2];
          double wnx = nx * cosR - nz * sinR, wnz = nx * sinR + nz * cosR;
          float light = (float)(0.66 + 0.46 * std::max(0.0,
              wnx * -0.35 + ny * 0.75 + wnz * -0.55));
          Col base = g.tex ? Col{g.tint[0], g.tint[1], g.tint[2]} : colOf(accCol);
          tri.c[k] = mul(base, light);
          tri.uv[k][0] = g.uvs[vi*2]; tri.uv[k][1] = g.uvs[vi*2+1];
        }
        s.opaque.push_back(tri);
      }
    }
    realAcc.push_back(aid);
    std::string kind = accessoryKind(a);
    if (kind == "hair" || kind == "beard" || kind == "braids") realHair = true;
  }
  // hair base cap over barrel top (only when no real hair mesh)
  if (!realHair) {
    if (ch.at("hair_style").s() == "bald") part(0, 2.44 - sitDrop, 0.14, 0.56, 0.08, 0.3, hair);
    else if (ch.at("hair_style").s() == "buzz") part(0, 2.42 - sitDrop, 0, 0.6, 0.12, 0.6, hair);
    else part(0, 2.38 - sitDrop, 0, 0.62, 0.18, 0.62, hair);
  }
  dressAvatar([&](double dx, double y, double dz, double w, double h, double d, RGB c) {
                part(dx, y, dz, w, h, d, c);
              }, ch, sitDrop, true, &realAcc, realHair);
  if (ch.at("creature").s() == "dragon") {
    part(-0.95, 1.7 - sitDrop, 0.25, 0.9, 0.55, 0.08, hexcol("#ffba08"));
    part( 0.95, 1.7 - sitDrop, 0.25, 0.9, 0.55, 0.08, hexcol("#ffba08"));
    part(-0.25, 2.62 - sitDrop, 0, 0.12, 0.3, 0.12, {255, 255, 255});
    part( 0.25, 2.62 - sitDrop, 0, 0.12, 0.3, 0.12, {255, 255, 255});
  }
}

}  // namespace

Quality parseQuality(const std::string& s) {
  if (s == "fast") return Quality::Fast;
  if (s == "high") return Quality::High;
  if (s == "ultra") return Quality::Ultra;
  return Quality::Balanced;
}
const char* qualityName(Quality q) {
  switch (q) {
    case Quality::Fast: return "fast";
    case Quality::High: return "high";
    case Quality::Ultra: return "ultra";
    default: return "balanced";
  }
}

struct Renderer::Impl {
  Quality q;
  OutputConfig out;
  int ssaa, rw, rh;  // render resolution (output * ssaa)
  bool grad, shadow;
  float soft;
  Pool pool;
  std::vector<uint8_t> fb;     // rw*rh*3
  std::vector<float> depth;    // rw*rh
  std::vector<uint8_t> sky;    // cached gradient+sun at render res
  std::string skyKey, staticKey;
  Scene staticScene;           // cached set geometry (world space)
  // cached parsed script data (set/cast/events) — no file IO per frame
  std::string scriptKey;
  Value cachedSet;
  std::map<std::string, Value> cachedCast;
  std::vector<ActionEvent> cachedEvents;
  std::vector<std::string> cachedNames;
  Stats st;

  Impl(Quality q_, int threads, OutputConfig out_)
      : q(q_), out(out_),
        // Native 1080-wide output is already sharp; SSAA only at base res.
        ssaa((q_ == Quality::High || q_ == Quality::Ultra) && out_.width <= 540 ? 2 : 1),
        rw(out_.width * ssaa), rh(out_.height * ssaa),
        grad(q_ != Quality::Fast),
        shadow(q_ != Quality::Fast),
        soft(q_ == Quality::High || q_ == Quality::Ultra ? 0.18f : 0.f),
        pool(std::max(0, (threads > 0 ? threads
                                      : (int)std::thread::hardware_concurrency()) - 1)) {
    fb.resize((size_t)rw * rh * 3);
    depth.resize((size_t)rw * rh);
  }

  void buildSky(RGB a, RGB b) {
    sky.assign((size_t)rw * rh * 3, 0);
    pool.parallel(rh, [&](int y) {
      float t = (float)y / rh;
      uint8_t r = byte((a.r + (b.r - a.r) * t) / 255.f),
              g = byte((a.g + (b.g - a.g) * t) / 255.f),
              bl = byte((a.b + (b.b - a.b) * t) / 255.f);
      uint8_t* row = &sky[(size_t)y * rw * 3];
      for (int x = 0; x < rw; x++) { row[x*3] = r; row[x*3+1] = g; row[x*3+2] = bl; }
    });
    // sun with radial falloff (glow)
    double rs = rw / 540.0;
    int cx = (int)(465 * rs), cy = (int)(110 * rs), R = (int)(42 * rs);
    for (int y = std::max(0, cy - R * 2); y < std::min(rh, cy + R * 2); y++)
      for (int x = std::max(0, cx - R * 2); x < std::min(rw, cx + R * 2); x++) {
        float dx = (x - cx) / (float)R, dy = (y - cy) / (float)R;
        float d2 = dx * dx + dy * dy;
        if (d2 > 4) continue;
        float f = d2 < 1 ? 1.f : std::max(0.f, 1.f - (std::sqrt(d2) - 1.f)) * 0.45f;
        size_t i = ((size_t)y * rw + x) * 3;
        sky[i]   = byte(sky[i] / 255.f + (1.f - sky[i] / 255.f) * f);
        sky[i+1] = byte(sky[i+1] / 255.f + (0.94f - sky[i+1] / 255.f) * f);
        sky[i+2] = byte(sky[i+2] / 255.f + (0.66f - sky[i+2] / 255.f) * f);
      }
  }

  Scene buildStatic(const Value& set) {
    Scene s;
    RGB ground = hexcol(set.at("ground").s("#58b368"));
    Col gNear = mul(colOf(ground), 1.08f), gFar = mul(colOf(ground), 0.82f);
    // Ground past every edge: full-screen fill, no letterbox/bar.
    s.quad({-14,0,9},{14,0,9},{14,0,-4},{-14,0,-4}, gFar, gFar, gNear, gNear);
    if (q == Quality::Ultra)  // studs detail
      for (int gx = -5; gx <= 5; gx++)
        for (int gz = 0; gz <= 4; gz++)
          s.box((float)gx, 0, (float)gz, 0.34f, 0.07f, 0.34f,
                shade(ground, 0.88), grad, false, 0);
    for (auto& p : set.at("props").arr) addProp(s, p, grad, shadow, soft);
    return s;
  }

  // Projected triangle ready for rasterization.
  struct RTri {
    float x[3], y[3], z[3];  // screen x/y, depth (smaller = nearer)
    Col c[3];
    float alpha;
    float minx, miny, maxx, maxy;
    float uv[3][2] = {};
    r6::TexPtr tex;
    Col base{1,1,1};
    bool alphaTest = false;
  };

  Canvas render(const Value& script, double t) {
    auto t0 = std::chrono::steady_clock::now();
    st = Stats{}; st.ssaa = ssaa; st.threads = pool.size();
    // cache key: title + set + cast + hash of line texts
    std::string skey = script.at("title").s() + "|" + scriptSetName(script);
    size_t hash = 146959;
    for (auto& l : script.at("lines").arr)
      for (char c : l.at("text").s()) hash = (hash ^ (uint8_t)c) * 1099511628211ULL;
    skey += "|" + std::to_string(hash);
    if (skey != scriptKey) {
      scriptKey = skey;
      cachedSet = loadSet(scriptSetName(script));
      cachedNames = castNames(script);
      cachedCast = loadCast(cachedNames);
      cachedEvents = collectEvents(script);
    }
    const Value& set = cachedSet;
    auto skyArr = set.at("sky").arr;
    RGB skyA = hexcol(skyArr.size() > 0 ? skyArr[0].s("#7ec8ff") : "#7ec8ff");
    RGB skyB = hexcol(skyArr.size() > 1 ? skyArr[1].s("#dff4ff") : "#dff4ff");
    std::string key = scriptSetName(script) + "|" + qualityName(q);
    st.staticCacheHit = (key == staticKey && !staticScene.opaque.empty());
    if (!st.staticCacheHit) {
      staticScene = buildStatic(set);
      staticKey = key;
      buildSky(skyA, skyB);
      skyKey = key;
    }
    // dynamic scene = cached static + characters
    Scene scene = staticScene;
    auto lines = script.at("lines").arr;
    Value cur = lines[currentLine(script, t)];
    const std::vector<std::string>& names = cachedNames;
    const auto& cast = cachedCast;
    int n = (int)names.size();
    struct Label { std::string name; int x, y; bool speaking; };
    std::vector<Label> labels;
    std::string speakerDisplay;
    for (int i = 0; i < n; i++) {
      double spacing = n <= 3 ? 2.2 : (n == 4 ? 1.65 : 6.0 / (n - 1));
      double x = n == 1 ? 0 : (i - (n - 1) / 2.0) * spacing;
      bool speaking = names[i] == cur.at("speaker").s();
      ActorState ast = stateAt(cachedEvents, names[i], t);
      addCharacter(scene, cast.at(names[i]), x, 0.4, t, speaking, i * 1.7, ast,
                   grad, shadow, soft, script.at("pose").s() == "tpose");
      if (speaking) speakerDisplay = cast.at(names[i]).at("display").s(names[i]);
      auto np = project(x + ast.dx, 3.05 * cast.at(names[i]).at("height").n(1.0) + ast.y, 0.4 + ast.dz, t, out.width, out.height);
      labels.push_back({cast.at(names[i]).at("display").s(names[i]), (int)np.x, (int)np.y, speaking});
    }

    // --- vertex stage: cull (frustum + backface) + project ---
    double ang = cameraAngle(t), ca = std::cos(ang), sa = std::sin(ang);
    auto proj = [&](V3 p, float& sx, float& sy, float& depth) {
      double rx = p.x * ca - (p.z - 1) * sa;
      double rz = p.x * sa + (p.z - 1) * ca + 1;
      double s = 76.0 * (out.width / 540.0) / (1 + rz * 0.16);
      sx = (float)((out.width / 2 + rx * s) * ssaa);
      sy = (float)((out.height * 0.70 - (p.y + rz * 0.55) * s * 0.92) * ssaa);
      depth = (float)rz;
    };
    std::vector<RTri> opaque, transparent;
    opaque.reserve(scene.opaque.size());
    auto emit = [&](const Tri& tri, std::vector<RTri>& out) {
      st.trisSubmitted++;
      // backface cull vs approximate camera position (opaque only)
      if (!tri.shadow) {
        V3 a = tri.v[0], b = tri.v[1], c = tri.v[2];
        V3 u{b.x-a.x, b.y-a.y, b.z-a.z}, v{c.x-a.x, c.y-a.y, c.z-a.z};
        V3 nrm{u.y*v.z-u.z*v.y, u.z*v.x-u.x*v.z, u.x*v.y-u.y*v.x};
        V3 toCam{0.f - a.x, 2.4f - a.y, -7.f - a.z};
        if (nrm.x*toCam.x + nrm.y*toCam.y + nrm.z*toCam.z <= 0) { st.trisCulled++; return; }
      }
      RTri r; r.alpha = tri.alpha; r.tex = tri.tex; r.base = tri.base;
      r.alphaTest = tri.alphaTest;
      for (int i = 0; i < 3; i++) { r.uv[i][0] = tri.uv[i][0]; r.uv[i][1] = tri.uv[i][1]; }
      r.minx = r.miny = 1e9f; r.maxx = r.maxy = -1e9f;
      for (int i = 0; i < 3; i++) {
        proj(tri.v[i], r.x[i], r.y[i], r.z[i]);
        r.c[i] = tri.c[i];
        r.minx = std::min(r.minx, r.x[i]); r.maxx = std::max(r.maxx, r.x[i]);
        r.miny = std::min(r.miny, r.y[i]); r.maxy = std::max(r.maxy, r.y[i]);
      }
      if (r.maxx < 0 || r.minx >= rw || r.maxy < 0 || r.miny >= rh) { st.trisCulled++; return; }
      out.push_back(r);
    };
    for (auto& tri : scene.opaque) emit(tri, opaque);
    for (auto& tri : scene.transparent) emit(tri, transparent);
    std::sort(transparent.begin(), transparent.end(),
              [](const RTri& a, const RTri& b) {
                return (a.z[0]+a.z[1]+a.z[2]) > (b.z[0]+b.z[1]+b.z[2]); });
    st.trisDrawn = (long)opaque.size() + (long)transparent.size();

    // --- frame init: cached sky + depth clear (parallel rows) ---
    pool.parallel(rh, [&](int y) {
      std::memcpy(&fb[(size_t)y * rw * 3], &sky[(size_t)y * rw * 3], (size_t)rw * 3);
      float* d = &depth[(size_t)y * rw];
      for (int x = 0; x < rw; x++) d[x] = 1e9f;
    });

    // --- strip-parallel rasterizer: horizontal bands (64px tiles tall),
    // each band owned by one worker at a time: no binning, no duplicated
    // triangle work, no write contention on frame/depth buffers.
    constexpr int TILE = 64;
    int bands = (rh + TILE - 1) / TILE;
    auto rasterPass = [&](const std::vector<RTri>& tris, bool blend) {
      pool.parallel(bands, [&](int band) {
        int px0 = 0, py0 = band * TILE;
        int px1 = rw, py1 = std::min(rh, py0 + TILE);
        for (const RTri& r : tris) {
          if (r.maxy < py0 || r.miny >= py1) continue;
          float area = (r.x[1]-r.x[0])*(r.y[2]-r.y[0]) - (r.y[1]-r.y[0])*(r.x[2]-r.x[0]);
          if (std::abs(area) < 1e-6f) continue;
          float inv = 1.f / area;
          int bx0 = std::max(px0, (int)std::floor(r.minx));
          int bx1 = std::min(px1 - 1, (int)std::ceil(r.maxx));
          int by0 = std::max(py0, (int)std::floor(r.miny));
          int by1 = std::min(py1 - 1, (int)std::ceil(r.maxy));
          // Span rasterization: per row, intersect triangle edges once,
          // then fill the span with constant z/colour gradients (no
          // per-pixel edge tests; contiguous writes auto-vectorize).
          float invA = -inv;  // weight_i = -edge_i * inv
          float dw0 = (r.y[2]-r.y[1]) * invA, dw1 = (r.y[0]-r.y[2]) * invA,
                dw2 = (r.y[1]-r.y[0]) * invA;
          float dzdx = dw0*r.z[0] + dw1*r.z[1] + dw2*r.z[2];
          float drdx = dw0*r.c[0].r + dw1*r.c[1].r + dw2*r.c[2].r;
          float dgdx = dw0*r.c[0].g + dw1*r.c[1].g + dw2*r.c[2].g;
          float dbdx = dw0*r.c[0].b + dw1*r.c[1].b + dw2*r.c[2].b;
          float dudx = dw0*r.uv[0][0] + dw1*r.uv[1][0] + dw2*r.uv[2][0];
          float dvdx = dw0*r.uv[0][1] + dw1*r.uv[1][1] + dw2*r.uv[2][1];
          auto edge = [](float ax, float ay, float bx, float by, float px, float py) {
            return (px-ax)*(by-ay) - (py-ay)*(bx-ax); };
          for (int y = by0; y <= by1; y++) {
            float cy = y + 0.5f, xs[3]; int nx = 0;
            for (int e = 0; e < 3; e++) {
              int f = (e + 1) % 3;
              float y1 = r.y[e], y2 = r.y[f];
              if ((y1 <= cy && y2 > cy) || (y2 <= cy && y1 > cy))
                xs[nx++] = r.x[e] + (cy - y1) / (y2 - y1) * (r.x[f] - r.x[e]);
            }
            if (nx < 2) continue;
            float lo = std::min(xs[0], xs[1]), hi = std::max(xs[0], xs[1]);
            if (nx == 3) { lo = std::min(lo, xs[2]); hi = std::max(hi, xs[2]); }
            int sx0 = std::max(bx0, (int)std::ceil(lo - 0.5f));
            int sx1 = std::min(bx1, (int)std::floor(hi - 0.5f));
            if (sx1 < sx0) continue;
            float cx = sx0 + 0.5f;
            float w0 = edge(r.x[1],r.y[1],r.x[2],r.y[2],cx,cy) * invA;
            float w1 = edge(r.x[2],r.y[2],r.x[0],r.y[0],cx,cy) * invA;
            float w2 = edge(r.x[0],r.y[0],r.x[1],r.y[1],cx,cy) * invA;
            float z  = w0*r.z[0] + w1*r.z[1] + w2*r.z[2];
            float cr = w0*r.c[0].r + w1*r.c[1].r + w2*r.c[2].r;
            float cg = w0*r.c[0].g + w1*r.c[1].g + w2*r.c[2].g;
            float cb = w0*r.c[0].b + w1*r.c[1].b + w2*r.c[2].b;
            float tu = w0*r.uv[0][0] + w1*r.uv[1][0] + w2*r.uv[2][0];
            float tv = w0*r.uv[0][1] + w1*r.uv[1][1] + w2*r.uv[2][1];
            size_t row = (size_t)y * rw;
            if (blend) {  // integer alpha blend in 0-255 space
              int a = (int)(r.alpha * 256), ia = 256 - a;
              float sr = cr * 255 * r.alpha, sg = cg * 255 * r.alpha, sb = cb * 255 * r.alpha;
              float dsr = drdx * 255 * r.alpha, dsg = dgdx * 255 * r.alpha, dsb = dbdx * 255 * r.alpha;
              for (int x = sx0; x <= sx1; x++, z += dzdx, sr += dsr, sg += dsg, sb += dsb) {
                size_t idx = row + x;
                if (z >= depth[idx]) continue;
                uint8_t* px = &fb[idx * 3];
                px[0] = (uint8_t)((int)sr + (px[0] * ia >> 8));
                px[1] = (uint8_t)((int)sg + (px[1] * ia >> 8));
                px[2] = (uint8_t)((int)sb + (px[2] * ia >> 8));
              }
            } else {
              for (int x = sx0; x <= sx1; x++, z += dzdx, cr += drdx, cg += dgdx, cb += dbdx,
                   tu += dudx, tv += dvdx) {
                size_t idx = row + x;
                if (z >= depth[idx]) continue;
                float pr = cr, pg = cg, pb = cb;
                if (r.tex) {  // clothing/face texture over body colour, lit by cr/cg/cb
                  float tr, tg, tb, ta;
                  r.tex->sample(tu, tv, tr, tg, tb, ta);
                  if (r.alphaTest && ta < 0.5f) continue;
                  pr = (tr * ta + r.base.r * (1 - ta)) * cr;
                  pg = (tg * ta + r.base.g * (1 - ta)) * cg;
                  pb = (tb * ta + r.base.b * (1 - ta)) * cb;
                }
                depth[idx] = z;
                uint8_t* px = &fb[idx * 3];
                px[0] = byte(pr); px[1] = byte(pg); px[2] = byte(pb);
              }
            }
          }
        }
      });
    };
    rasterPass(opaque, false);
    if (!transparent.empty()) rasterPass(transparent, true);

    // --- downsample (SSAA box filter, parallel rows) + overlay ---
    Canvas cv(out.width, out.height);
    if (ssaa == 1) {
      cv.buf = fb;
    } else {
      pool.parallel(out.height, [&](int y) {
        for (int x = 0; x < out.width; x++) {
          int sr = 0, sg = 0, sb = 0;
          for (int dy = 0; dy < ssaa; dy++)
            for (int dx = 0; dx < ssaa; dx++) {
              size_t i = ((size_t)(y*ssaa+dy) * rw + (x*ssaa+dx)) * 3;
              sr += fb[i]; sg += fb[i+1]; sb += fb[i+2];
            }
          int n2 = ssaa * ssaa;
          size_t o = ((size_t)y * out.width + x) * 3;
          cv.buf[o] = (uint8_t)(sr / n2); cv.buf[o+1] = (uint8_t)(sg / n2);
          cv.buf[o+2] = (uint8_t)(sb / n2);
        }
      });
    }
    int labelScale = std::max(2, (int)std::lround(2.0 * out.width / 540.0));
    if (script.at("pose").s() != "tpose") for (auto& l : labels)
      drawText(cv, l.name, l.x, l.y, labelScale, l.speaking ? RGB{255,230,80} : RGB{255,255,255});
    auto capStyle = captions::styleFor(script, out.captionPreset);
    captions::drawTitle(cv, script, t, capStyle);
    captions::drawCaptions(cv, script, t, capStyle, speakerDisplay);
    st.ms = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - t0).count();
    return cv;
  }
};

Renderer::Renderer(Quality q, int threads, OutputConfig out)
    : impl_(new Impl(q, threads, out)), quality_(q), out_(out) {}
Renderer::~Renderer() { delete impl_; }
Canvas Renderer::frame(const Value& script, double t) {
  Canvas cv = impl_->render(script, t);
  stats_ = impl_->st;
  return cv;
}

int benchCmd(const std::string& scriptPath, int frames) {
  Value script = vjson::parse(readFile(scriptPath));
  double dur = totalDur(script);
  auto bench = [&](const char* name, const std::function<void(double)>& fn) {
    fn(0.5);  // warmup (caches)
    auto t0 = std::chrono::steady_clock::now();
    size_t sink = 0;
    for (int i = 0; i < frames; i++) {
      double t = dur * i / frames;
      fn(t);
      sink += (size_t)(t * 1000);
    }
    double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0).count() / frames;
    std::printf("%-28s %7.2f ms/frame  %6.1f fps\n", name, ms, 1000.0 / ms);
    (void)sink;
    return ms;
  };
  std::printf("⚡ VicCpp benchmark — %s, %d frames, 540x960\n",
              script.at("title").s().c_str(), frames);
  double oldMs = bench("old painter renderer", [&](double t) {
    Canvas cv = viclite::frame(script, t); (void)cv.buf[0]; });
  for (Quality q : {Quality::Fast, Quality::Balanced, Quality::High, Quality::Ultra}) {
    Renderer r(q);
    r.frame(script, 0.5);  // warm caches so stats are real
    char name[64];
    std::snprintf(name, 64, "viccpp %s (%d thr, %dx SSAA)", qualityName(q),
                  r.stats().threads, q == Quality::High || q == Quality::Ultra ? 2 : 1);
    double ms = bench(name, [&](double t) {
      Canvas cv = r.frame(script, t); (void)cv.buf[0]; });
    if (q == Quality::Balanced)
      std::printf("   -> balanced is %.1fx the old renderer, tris drawn %ld (culled %ld)\n",
                  oldMs / ms, r.stats().trisDrawn, r.stats().trisCulled);
  }
  return 0;
}

}  // namespace viclite::viccpp
