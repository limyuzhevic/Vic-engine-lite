// Vic Engine Lite — set templates: list / show / validate / AI-create / sheet.
#include "templates.hpp"
#include "renderer.hpp"
#include "viccpp.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <set>

namespace viclite::templates {
namespace {

Value str(const std::string& s) { Value v; v.type = Value::Str; v.str = s; return v; }
Value num(double n) { Value v; v.type = Value::Num; v.num = n; return v; }
Value boolean(bool b) { Value v; v.type = Value::Bool; v.b = b; return v; }
Value arr(std::vector<Value> a) { Value v; v.type = Value::Arr; v.arr = std::move(a); return v; }
Value obj(std::map<std::string, Value> o) { Value v; v.type = Value::Obj; v.obj = std::move(o); return v; }

std::string lower(std::string s) {
  for (auto& c : s) c = std::tolower((unsigned char)c);
  return s;
}
std::string slug(const std::string& s) {
  std::string o;
  for (unsigned char c : lower(s)) o += std::isalnum(c) ? (char)c : '-';
  while (!o.empty() && o.front() == '-') o.erase(o.begin());
  while (!o.empty() && o.back() == '-') o.pop_back();
  std::string out;
  for (size_t i = 0; i < o.size(); i++)
    if (o[i] != '-' || out.empty() || out.back() != '-') out += o[i];
  return out.empty() ? "template" : out;
}
bool isHex(const std::string& s) {
  if (s.size() != 7 || s[0] != '#') return false;
  for (size_t i = 1; i < 7; i++) if (!std::isxdigit((unsigned char)s[i])) return false;
  return true;
}
bool writePng(const std::string& path, int w, int h, const std::vector<unsigned char>& rgb) {
  fs::path parent = fs::path(path).parent_path();
  if (!parent.empty()) fs::create_directories(parent);
  std::string quoted = "'";
  for (char c : path) { if (c == '\'') quoted += "'\\''"; else quoted += c; }
  quoted += "'";
  std::string cmd = "ffmpeg -y -f rawvideo -pix_fmt rgb24 -s " + std::to_string(w) + "x" +
                    std::to_string(h) + " -i - -frames:v 1 " + quoted + " 2>/dev/null";
  FILE* ff = popen(cmd.c_str(), "w");
  if (!ff) return false;
  fwrite(rgb.data(), 1, rgb.size(), ff);
  return pclose(ff) == 0 && fs::exists(path);
}
fs::path findTemplate(const std::string& name, std::string* source = nullptr) {
  for (auto [dir, src] : {std::pair{"templates", "built-in"},
                          std::pair{"library/templates", "ai-created"}}) {
    fs::path p = rootDir() / dir / (slug(name) + ".json");
    if (fs::exists(p)) { if (source) *source = src; return p; }
  }
  return {};
}
Value prop(const std::string& kind, double x, double z,
           std::map<std::string, Value> extra = {}) {
  extra["kind"] = str(kind); extra["x"] = num(x); extra["z"] = num(z);
  return obj(extra);
}
}  // namespace

const std::vector<std::string>& propKinds() {
  static const std::vector<std::string> kinds = {
      "box","house","building","school","hospital","shop","pizza_shop","tower",
      "castle_tower","wall","gate","tree","pine","palm","jungle_tree","fountain",
      "road","crosswalk","path","runway","traffic_light","car","bus","desk","table",
      "chair","bench","sofa","bed","blackboard","sign","billboard","lamp",
      "street_lamp","umbrella","rocket","planet","moon","sun_prop","lollipop",
      "candy_cane","candy","snowman","volcano","mountain","rock","cloud","fence",
      "slide","swing","oven","counter","shelf","fridge","pizza","bush","flower",
      "grass","boat","fireball","portal","lightning","explosion","magic","snow",
      "hearts","stars"};
  return kinds;
}

std::vector<std::string> validate(const Value& t) {
  std::vector<std::string> err;
  if (t.type != Value::Obj) return {"template is not a JSON object"};
  std::string name = t.at("name").s();
  if (name.empty() || slug(name) != name) err.push_back("name must be a slug like \"spooky-school\"");
  if (t.at("display").s().empty()) err.push_back("display is required");
  auto sky = t.at("sky").arr;
  if (sky.size() != 2 || !isHex(sky[0].s()) || !isHex(sky[1].s()))
    err.push_back("sky must be [\"#rrggbb\", \"#rrggbb\"]");
  if (!isHex(t.at("ground").s())) err.push_back("ground must be \"#rrggbb\"");
  if (t.at("props").type != Value::Arr) err.push_back("props must be an array");
  std::set<std::string> known(propKinds().begin(), propKinds().end());
  int i = 0;
  for (auto& p : t.at("props").arr) {
    std::string at = "props[" + std::to_string(i++) + "]";
    if (!known.count(p.at("kind").s()))
      err.push_back(at + ": unknown kind \"" + p.at("kind").s() + "\" (see templates/schema.json)");
    if (p.at("x").type != Value::Num || p.at("z").type != Value::Num)
      err.push_back(at + ": x and z numbers are required");
    for (const char* c : {"color", "roof", "accent"})
      if (p.has(c) && !isHex(p.at(c).s())) err.push_back(at + ": " + c + " must be \"#rrggbb\"");
  }
  return err;
}

std::vector<std::string> names() {
  std::set<std::string> out;
  for (auto dir : {"templates", "library/templates"}) {
    fs::path d = rootDir() / dir;
    if (!fs::exists(d)) continue;
    for (auto& e : fs::directory_iterator(d)) {
      std::string fn = e.path().filename().string();
      if (fn.size() > 5 && fn.substr(fn.size() - 5) == ".json" && fn != "schema.json")
        out.insert(fn.substr(0, fn.size() - 5));
    }
  }
  return {out.begin(), out.end()};
}

int listCmd() {
  auto all = names();
  std::cout << "🗂️ Vic Lite set templates (" << all.size() << ") — use \"template\": \"<name>\" in a script\n";
  for (auto& n : all) {
    std::string src; fs::path p = findTemplate(n, &src);
    Value t = vjson::parse(readFile(p.string()));
    std::cout << "  " << t.at("emoji").s("🎬") << " " << n << " — " << t.at("display").s(n)
              << " (" << t.at("props").arr.size() << " props, " << src << ")\n";
  }
  std::cout << "AI make more: vic-lite create-template <name> \"<description>\"\n";
  return 0;
}

int showCmd(const std::string& name) {
  std::string src; fs::path p = findTemplate(name, &src);
  if (p.empty()) { std::cerr << "no template \"" << name << "\" — try: vic-lite templates\n"; return 1; }
  Value t = vjson::parse(readFile(p.string()));
  auto err = validate(t);
  std::cout << t.at("emoji").s("🎬") << " " << t.at("display").s(name) << " (" << src << ", "
            << p.string() << ")\n" << t.at("description").s() << "\n"
            << t.at("props").arr.size() << " props:";
  std::set<std::string> kinds;
  for (auto& pr : t.at("props").arr) kinds.insert(pr.at("kind").s());
  for (auto& k : kinds) std::cout << " " << k;
  std::cout << "\nRoblox items:";
  if (t.at("roblox").at("items").arr.empty()) std::cout << " (none fetched yet — tools/fetch_template_props.py)";
  for (auto& it : t.at("roblox").at("items").arr)
    std::cout << "\n  " << (long long)it.at("asset_id").n() << " " << it.at("name").s()
              << (it.at("opencloud_verified").b ? " ✅ OpenCloud" : "");
  std::cout << "\n" << (err.empty() ? "✅ valid template\n" : "❌ invalid:\n");
  for (auto& e : err) std::cout << "  - " << e << "\n";
  return err.empty() ? 0 : 1;
}

int createCmd(const std::string& rawName, const std::string& desc, bool force) {
  std::string name = slug(rawName), d = lower(desc + " " + rawName);
  fs::path dir = rootDir() / "library/templates";
  fs::create_directories(dir);
  fs::path file = dir / (name + ".json");
  if (fs::exists(file) && !force) {
    std::cout << "♻️ Template \"" << name << "\" already saved — reusing library/templates/"
              << name << ".json (use --force to remake)\n";
    return 0;
  }
  auto has = [&](const char* k) { return d.find(k) != std::string::npos; };
  std::string skyA = "#7ec8ff", skyB = "#dff4ff", ground = "#58b368", mood = "cheerful";
  std::vector<Value> props;
  std::vector<Value> queries;
  auto q = [&](const char* s) { queries.push_back(str(s)); };
  // Theme composition: first matching themes stack (AI extends later).
  if (has("night") || has("spooky") || has("haunted") || has("halloween") || has("dark")) {
    skyA = "#10002b"; skyB = "#3c096c"; ground = "#343a40"; mood = "spooky";
    props.push_back(prop("moon", 3.9, 4.9, {{"y", num(5)}, {"w", num(0.6)}, {"color", str("#f8f9fa")}}));
    props.push_back(prop("stars", -2.6, 4.2, {{"y", num(4.5)}, {"color", str("#ffffff")}}));
    props.push_back(prop("portal", 0, 2.6, {{"y", num(3.9)}, {"color", str("#9b5de5")}}));
    q("haunted house"); q("ghost");
  }
  if (has("snow") || has("winter") || has("christmas") || has("ice")) {
    skyA = "#caf0f8"; skyB = "#ffffff"; ground = "#edf6f9"; mood = "winter";
    props.push_back(prop("snowman", 2.85, 1.15, {{"color", str("#e63946")}}));
    props.push_back(prop("pine", -3.9, 2.2, {{"color", str("#1b4332")}, {"snow", boolean(true)}}));
    props.push_back(prop("pine", 4.1, 2.4, {{"color", str("#1b4332")}, {"snow", boolean(true)}}));
    props.push_back(prop("snow", 0, 2.6, {{"y", num(4)}, {"color", str("#ffffff")}}));
    q("snowman"); q("christmas tree");
  }
  if (has("lava") || has("volcano") || has("fire") || has("dragon") || has("cave")) {
    skyA = "#370617"; skyB = "#9d0208"; ground = "#3d405b"; mood = "dangerous";
    props.push_back(prop("volcano", 0, 4.2, {{"w", num(4.2)}, {"h", num(3.6)}, {"color", str("#6c5849")}}));
    props.push_back(prop("box", 0, 1.75, {{"w", num(7.5)}, {"h", num(0.18)}, {"d", num(1.1)}, {"color", str("#ff5400")}}));
    props.push_back(prop("fireball", -2.8, 2.8, {{"y", num(3.4)}, {"color", str("#ff6b35")}}));
    props.push_back(prop("rock", 3.9, 2.2, {{"w", num(1.5)}, {"h", num(1.4)}, {"color", str("#343a40")}}));
    q("volcano"); q("dragon wings");
  }
  if (has("beach") || has("sea") || has("ocean") || has("island") || has("summer")) {
    skyA = "#48cae4"; skyB = "#caf0f8"; ground = "#f4e1a6"; mood = "sunny";
    props.push_back(prop("box", 0, 4.4, {{"w", num(12)}, {"h", num(0.55)}, {"d", num(2.6)}, {"color", str("#0077b6")}}));
    props.push_back(prop("palm", -3.6, 2.0)); props.push_back(prop("palm", 3.8, 2.3));
    props.push_back(prop("umbrella", -2.2, 1.15, {{"color", str("#e63946")}, {"accent", str("#ffffff")}}));
    props.push_back(prop("boat", 1.8, 4.15, {{"color", str("#e76f51")}, {"accent", str("#ffffff")}}));
    q("palm tree"); q("beach umbrella");
  }
  if (has("candy") || has("sweet") || has("pink") || has("cake") || has("birthday")) {
    skyA = "#ffc8dd"; skyB = "#fff0f6"; ground = "#ffafcc"; mood = "sweet";
    props.push_back(prop("lollipop", -3.5, 2.2, {{"color", str("#e63946")}, {"accent", str("#ffffff")}}));
    props.push_back(prop("lollipop", 3.5, 2.2, {{"color", str("#4361ee")}, {"accent", str("#ffd60a")}}));
    props.push_back(prop("candy_cane", -2.2, 1.25, {{"color", str("#e63946")}}));
    props.push_back(prop("candy_cane", 2.3, 1.25, {{"color", str("#2ec4b6")}}));
    q("lollipop"); q("candy cane");
  }
  if (has("jungle") || has("forest") || has("wild") || has("nature")) {
    ground = "#2d6a4f"; mood = "wild";
    props.push_back(prop("jungle_tree", -3.7, 2.9, {{"color", str("#1b4332")}}));
    props.push_back(prop("jungle_tree", 3.7, 3.0, {{"color", str("#2d6a4f")}}));
    props.push_back(prop("bush", -1.8, 1.0)); props.push_back(prop("bush", 1.9, 1.0));
    q("jungle tree"); q("waterfall");
  }
  if (has("space") || has("rocket") || has("alien") || has("moon") || has("planet")) {
    skyA = "#0b132b"; skyB = "#1c2541"; ground = "#6c757d"; mood = "cosmic";
    props.push_back(prop("rocket", -3.1, 2.7, {{"color", str("#e63946")}}));
    props.push_back(prop("planet", 3.6, 4.7, {{"y", num(4.3)}, {"w", num(0.85)},
                      {"color", str("#9b5de5")}, {"accent", str("#f15bb5")}}));
    props.push_back(prop("stars", 0, 3.4, {{"y", num(4.2)}, {"color", str("#ffd60a")}}));
    q("rocket"); q("planet");
  }
  if (has("castle") || has("king") || has("knight") || has("royal")) {
    mood = "royal";
    props.push_back(prop("castle_tower", -3.3, 3.5, {{"w", num(1.6)}, {"h", num(3.8)},
                      {"color", str("#adb5bd")}, {"roof", str("#4361ee")}, {"accent", str("#e63946")}}));
    props.push_back(prop("castle_tower", 3.3, 3.5, {{"w", num(1.6)}, {"h", num(3.8)},
                      {"color", str("#adb5bd")}, {"roof", str("#4361ee")}, {"accent", str("#e63946")}}));
    props.push_back(prop("gate", 0, 3.35, {{"w", num(2.2)}, {"h", num(2.1)}, {"color", str("#adb5bd")}}));
    q("castle"); q("crown");
  }
  if (has("school") || has("class") || has("teacher")) {
    props.push_back(prop("school", 0, 3.6, {{"w", num(5.2)}, {"h", num(3)}, {"d", num(1.6)},
                      {"color", str("#f4a261")}, {"roof", str("#c1121f")}, {"accent", str("#ffffff")}}));
    props.push_back(prop("blackboard", -2.9, 1.15, {{"w", num(1.7)}, {"h", num(1)}, {"accent", str("#ffffff")}}));
    props.push_back(prop("desk", 2.7, 1.05, {{"color", str("#e9c46a")}, {"accent", str("#4361ee")}}));
    q("school desk"); q("blackboard");
  }
  if (has("hospital") || has("doctor") || has("clinic")) {
    props.push_back(prop("hospital", 0, 3.7, {{"w", num(5.4)}, {"h", num(3.3)}, {"d", num(1.6)},
                      {"color", str("#f8f9fa")}, {"roof", str("#e63946")}}));
    props.push_back(prop("car", -3.2, 1.55, {{"color", str("#ffffff")}}));
    q("hospital"); q("ambulance");
  }
  if (has("pizza") || has("food") || has("restaurant") || has("shop") || has("cafe")) {
    props.push_back(prop("pizza_shop", 0, 3.7, {{"w", num(5)}, {"h", num(2.9)}, {"d", num(1.6)},
                      {"color", str("#f4a261")}, {"roof", str("#c1121f")}, {"accent", str("#ffffff")}}));
    props.push_back(prop("table", -2.9, 1.15, {{"color", str("#e9c46a")}, {"accent", str("#ffffff")}}));
    props.push_back(prop("pizza", -2.9, 1.12, {{"y", num(0.86)}}));
    q("pizza"); q("pizza oven");
  }
  if (has("city") || has("street") || has("road") || has("crosswalk") || has("traffic")) {
    ground = "#8d99ae"; mood = "busy";
    props.push_back(prop("building", -3.6, 4.0, {{"w", num(2.4)}, {"h", num(4.4)},
                      {"color", str("#4361ee")}, {"roof", str("#212529")}}));
    props.push_back(prop("building", 3.6, 4.0, {{"w", num(2.4)}, {"h", num(3.8)},
                      {"color", str("#ffb703")}, {"roof", str("#fb8500")}}));
    props.push_back(prop("road", 0, 1.7, {{"w", num(11)}, {"d", num(1.6)}}));
    props.push_back(prop("crosswalk", 0, 0.85, {{"w", num(5.2)}, {"d", num(1.2)}}));
    props.push_back(prop("traffic_light", -2.9, 0.75));
    props.push_back(prop("car", 3.3, 1.75, {{"color", str("#e63946")}}));
    q("traffic light"); q("toy car");
  }
  if (has("park") || has("playground") || has("play")) {
    props.push_back(prop("slide", -2.8, 1.55, {{"color", str("#e63946")}, {"accent", str("#ffd60a")}}));
    props.push_back(prop("swing", 2.85, 1.7, {{"color", str("#ffd60a")}}));
    props.push_back(prop("fountain", 0, 2.5));
    q("playground slide"); q("swing");
  }
  if (has("house") || has("home") || has("room") || has("living")) {
    skyA = "#ffe5d9"; skyB = "#fff1e6"; ground = "#b08968"; mood = "cosy";
    props.push_back(prop("box", 0, 4.3, {{"w", num(11)}, {"h", num(4.6)}, {"d", num(0.35)}, {"color", str("#f1fa8c")}}));
    props.push_back(prop("sofa", -2.7, 1.7, {{"color", str("#4361ee")}}));
    props.push_back(prop("shelf", 0.4, 3.55, {{"w", num(1.9)}, {"h", num(2.2)},
                      {"color", str("#9c6644")}, {"accent", str("#e63946")}, {"roof", str("#4361ee")}}));
    props.push_back(prop("lamp", 4.3, 1.3));
    q("sofa"); q("bookshelf");
  }
  if (has("gold") || has("treasure")) {
    props.push_back(prop("box", -3.4, 1.1, {{"w", num(1.1)}, {"h", num(0.7)}, {"d", num(0.8)}, {"color", str("#ffd60a")}}));
    props.push_back(prop("stars", 3.2, 2.4, {{"y", num(2.6)}, {"color", str("#ffd60a")}}));
    q("treasure chest"); q("gold crown");
  }
  if (props.empty()) {  // generic town backdrop, AI can extend the JSON later
    props.push_back(prop("house", -3.3, 3.1, {{"color", str("#f4a261")}, {"roof", str("#c1121f")}}));
    props.push_back(prop("house", 3.4, 3.2, {{"color", str("#ffd166")}, {"roof", str("#4361ee")}}));
    props.push_back(prop("fountain", 0, 2.3));
    q("town house");
  }
  // Shared dressing so every AI template reads as a finished set.
  props.push_back(prop("tree", -4.4, 2.0));
  props.push_back(prop("tree", 4.4, 2.0));
  props.push_back(prop("lamp", -4.2, 0.9));
  props.push_back(prop("lamp", 4.2, 0.9));
  props.push_back(prop("cloud", 2.9, 5.0, {{"y", num(5)}}));
  if (queries.empty()) q("roblox house");

  std::string display = rawName;
  for (auto& c : display) if (c == '-' || c == '_') c = ' ';
  if (!display.empty()) display[0] = std::toupper((unsigned char)display[0]);
  Value t = obj({
      {"name", str(name)}, {"display", str(display)}, {"emoji", str("✨")},
      {"description", str(desc)}, {"tags", arr({str("ai-created")})}, {"mood", str(mood)},
      {"sky", arr({str(skyA), str(skyB)})}, {"ground", str(ground)},
      {"props", arr(props)},
      {"roblox", obj({{"source", str("opencloud+procedural")},
                      {"queries", arr(queries)}, {"items", arr({})}})},
      {"ai", obj({{"can_extend", boolean(true)}, {"created_from", str(desc)},
                  {"prompt_hint", str("Extend " + display +
                      ": add props with kinds from templates/schema.json, keep cast area z<1 clear.")}})},
  });
  auto err = validate(t);
  if (!err.empty()) {
    std::cerr << "create-template produced an invalid template:\n";
    for (auto& e : err) std::cerr << "  - " << e << "\n";
    return 1;
  }
  std::ofstream o(file);
  o << toJsonPretty(t) << "\n";
  if (!o.good()) { std::cerr << "cannot write " << file.string() << "\n"; return 1; }
  std::cout << "✨ Created + saved template \"" << name << "\" -> library/templates/" << name
            << ".json (" << props.size() << " props, mood " << mood
            << ") — use \"template\": \"" << name << "\" in any script\n"
            << "   Fetch its Roblox items: python3 tools/fetch_template_props.py " << name << "\n";
  return 0;
}

int sheetCmd(const std::string& out) {
  auto all = names();
  if (all.empty()) { std::cerr << "no templates found\n"; return 1; }
  const int cols = 4, cellW = 420, cellH = 560, header = 84;
  int rows = (int)((all.size() + cols - 1) / cols);
  const int SW = cols * cellW, SH = header + rows * cellH;
  std::vector<unsigned char> img((size_t)SW * SH * 3, 24);
  auto setPx = [&](int x, int y, RGB c) {
    if (x < 0 || y < 0 || x >= SW || y >= SH) return;
    size_t i = ((size_t)y * SW + x) * 3;
    img[i] = (unsigned char)c.r; img[i + 1] = (unsigned char)c.g; img[i + 2] = (unsigned char)c.b;
  };
  auto blitText = [&](const std::string& text, int cx, int y, int scale, RGB col) {
    Canvas cv; cv.gradient({16, 24, 40}, {16, 24, 40});
    drawText(cv, text, W / 2, 20, scale, col);
    int tw = (int)text.size() * 6 * scale;
    for (int j = 0; j < 7 * scale + 6; j++)
      for (int i = 0; i < tw + 6; i++) {
        int sx = W / 2 - tw / 2 - 3 + i, sy = 17 + j;
        if (sx < 0 || sx >= W || sy < 0 || sy >= H) continue;
        size_t k = ((size_t)sy * W + sx) * 3;
        RGB px{cv.buf[k], cv.buf[k + 1], cv.buf[k + 2]};
        if (px.r > 40 || px.g > 50 || px.b > 70) setPx(cx - tw / 2 - 3 + i, y - 3 + j, px);
      }
  };
  blitText("VIC LITE - SET TEMPLATES", SW / 2, 24, 3, {255, 255, 255});
  blitText(std::to_string(all.size()) + " TEMPLATES - AI CAN CREATE MORE", SW / 2, 58, 2, {147, 197, 253});
  viccpp::Renderer renderer(viccpp::Quality::High);
  for (size_t idx = 0; idx < all.size(); idx++) {
    const std::string& n = all[idx];
    Value t = vjson::parse(readFile(findTemplate(n).string()));
    std::string display = t.at("display").s(n);
    Value script = vjson::parse(
        "{\"title\":\"\",\"template\":\"" + vjson::esc(n) +
        "\",\"cast\":[\"vic\",\"mia\",\"mayor\"],\"lines\":[{\"speaker\":\"vic\",\"text\":\"Hi!\"}]}");
    Canvas cv = renderer.frame(script, 0.6);
    int cx = (int)(idx % cols) * cellW, cy = header + (int)(idx / cols) * cellH;
    const int cropX = 30, cropY = 150, cropW = W - 60, cropH = 620, dw = cellW - 16, dh = cellH - 64;
    for (int j = 0; j < dh; j++)
      for (int i = 0; i < dw; i++) {
        int sx = cropX + i * cropW / dw, sy = cropY + j * cropH / dh;
        size_t k = ((size_t)sy * W + sx) * 3;
        setPx(cx + 8 + i, cy + 8 + j, {cv.buf[k], cv.buf[k + 1], cv.buf[k + 2]});
      }
    blitText(display, cx + cellW / 2, cy + cellH - 42, 3, {255, 255, 255});
    blitText(n, cx + cellW / 2, cy + cellH - 18, 2, {147, 197, 253});
  }
  if (!writePng(out, SW, SH, img)) { std::cerr << "ffmpeg failed writing " << out << "\n"; return 1; }
  std::cout << "🖼️ Templates sheet -> " << out << " (" << SW << "x" << SH << ", "
            << all.size() << " templates)\n";
  return 0;
}

}  // namespace viclite::templates
