// Port of rennode-studio/shared/renpyCompiler.ts. Kept structurally parallel to the TypeScript so the two
// can be compared function by function; tests/golden checks that the output is byte-identical.
#include "RenpyCompiler.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "App.h"
#include "Js.h"
#include "PluginManifest.h"

namespace {
#include "RenpyTemplates.inc"

bool IsPyIdent(const std::string& s) {
  if (s.empty()) return false;
  auto head = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; };
  if (!head(s[0])) return false;
  for (char c : s)
    if (!head(c) && !(c >= '0' && c <= '9')) return false;
  return true;
}
bool IsLowerIdentChar(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }
bool IsWordChar(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }

// .replace(/[^<keep>]+/g, '_') — every run of other bytes (UTF-8 sequences included) becomes one "_".
template <class Keep>
std::string ReplaceRuns(const std::string& s, Keep keep) {
  std::string out;
  bool inRun = false;
  for (char c : s) {
    if (keep(c)) {
      out += c;
      inRun = false;
    } else if (!inRun) {
      out += '_';
      inRun = true;
    }
  }
  return out;
}
std::string StripUnderscores(const std::string& s) {  // .replace(/^_+|_+$/g, '')
  size_t a = s.find_first_not_of('_');
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of('_');
  return s.substr(a, b - a + 1);
}
std::string ToBase36(uint32_t v) {
  if (!v) return "0";
  std::string out;
  while (v) {
    out.insert(out.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[v % 36]);
    v /= 36;
  }
  return out;
}
std::string HashStr(const std::string& str) {
  uint32_t h = 2166136261u;
  for (char16_t c : ToUtf16(str)) {
    h ^= c;
    h *= 16777619u;  // Math.imul keeps the low 32 bits
  }
  return ToBase36(h).substr(0, 6);
}
std::string Join(const std::vector<std::string>& v, std::string_view sep) {
  std::string out;
  for (size_t i = 0; i < v.size(); ++i) {
    if (i) out += sep;
    out += v[i];
  }
  return out;
}
std::vector<std::string> SplitLines(std::string s) {  // .replace(/\r\n?/g, '\n').split('\n')
  std::string norm;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\r') {
      norm += '\n';
      if (i + 1 < s.size() && s[i + 1] == '\n') ++i;
    } else {
      norm += s[i];
    }
  }
  std::vector<std::string> out;
  size_t start = 0;
  while (true) {
    size_t nl = norm.find('\n', start);
    if (nl == std::string::npos) {
      out.push_back(norm.substr(start));
      break;
    }
    out.push_back(norm.substr(start, nl - start));
    start = nl + 1;
  }
  return out;
}
// JS `${x}` for a number value.
std::string N(double v) { return NumStr(v); }
// `${a || b}`: when a is falsy JS prints b itself, whatever it is.
std::string OrLast(JV a, JV b) { return a.truthy() ? a.str() : b.str(); }

// pyLiteral(val, valueType)
std::string PyLiteral(JV val, const std::string& valueType) {
  if (valueType == "boolean" || val.isBool()) {
    bool b = val.isBool() ? val.truthy() : Lower(val.str()) == "true";
    return b ? "True" : "False";
  }
  if (valueType == "number" || val.isNum()) {
    double n = val.num();
    return std::isfinite(n) ? NumStr(n) : "0";
  }
  return Quote(val.str());
}

struct OrderedSet {
  std::vector<std::string> order;
  std::unordered_set<std::string> set;
  bool has(const std::string& k) const { return set.count(k) > 0; }
  void add(const std::string& k) {
    if (set.insert(k).second) order.push_back(k);
  }
};

// Resolves a font reference to a game-relative font path (empty optional = undefined).
std::optional<std::string> ResolveFontPath(const Json& project, JV ref) {
  if (!ref.truthy()) return std::nullopt;
  std::string r = ref.str();
  if (r == "builtin:korean") return std::string("fonts/SourceHanSansLite.ttf");
  if (r == "builtin:dejavu") return std::string("DejaVuSans.ttf");
  JV fonts = JV(project)["fonts"];
  for (size_t i = 0; i < fonts.length(); ++i) {
    JV f = fonts[i];
    if (f["id"].strictEq(ref)) {
      std::string file = ToGameAssetPath(f["filePath"].s());
      return f["faceIndex"].truthy() ? f["faceIndex"].str() + "@" + file : file;
    }
  }
  return std::nullopt;
}

std::string DisplayableFor(const Json& project, const std::string& relPath) {
  JV anim = JV(project)["animations"][relPath];
  return !anim.undef() ? anim["imageName"].str() : ToGameAssetPath(relPath);
}

const Json* FindById(JV arr, JV id) {
  for (size_t i = 0; i < arr.length(); ++i)
    if (arr[i]["id"].strictEq(id)) return arr[i].json();
  return nullptr;
}

// POSITION_PRESET_MAP (shared/types.ts)
bool PositionPreset(const std::string& key, double& x, double& y) {
  static const struct {
    const char* k;
    double x, y;
  } presets[] = {{"left1", 0.1, 1.0}, {"left2", 0.24, 1.0}, {"left3", 0.37, 1.0}, {"center", 0.5, 1.0}, {"right1", 0.63, 1.0}, {"right2", 0.76, 1.0}, {"right3", 0.9, 1.0}};
  for (const auto& p : presets)
    if (key == p.k) {
      x = p.x;
      y = p.y;
      return true;
    }
  return false;
}

bool HasCjk(const std::string& s) {
  for (size_t i = 0; i < s.size();) {
    char32_t c = DecodeUtf8(s, i);
    if ((c >= 0x1100 && c <= 0x11FF) || (c >= 0x3040 && c <= 0x30FF) || (c >= 0x3130 && c <= 0x318F) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF)) return true;
  }
  return false;
}

std::string InjectPluginLayers(const std::string& code);
std::string CompileGuiScreens(const Json& project, int W, int H, const std::optional<std::string>& titleFontPath);
}  // namespace

// ---------------------------------------------------------------------------------------------------
// Shared helpers

const std::string* IdentMaps::var(const std::string& name) const {
  for (const auto& kv : varIdent)
    if (kv.first == name) return &kv.second;
  return nullptr;
}

std::string ToSafeIdent(const std::string& raw, const std::string& prefix, std::unordered_set<std::string>* used) {
  std::string cleaned = StripUnderscores(ReplaceRuns(Lower(Trim(raw)), IsLowerIdentChar));
  std::string base = !cleaned.empty() ? prefix + "_" + cleaned : prefix + "_" + HashStr(raw);
  if (!(base[0] >= 'a' && base[0] <= 'z') && base[0] != '_') base = prefix + "_" + base;
  if (!used) return base;
  std::string candidate = base;
  int i = 2;
  while (used->count(candidate)) candidate = base + "_" + std::to_string(i++);
  used->insert(candidate);
  return candidate;
}

std::string ToGameAssetPath(const std::string& relPath) {
  std::string clean = relPath;
  std::replace(clean.begin(), clean.end(), '\\', '/');
  size_t lead = clean.find_first_not_of('/');
  clean = lead == std::string::npos ? "" : clean.substr(lead);
  std::string rel = clean.rfind("game/", 0) == 0 ? clean.substr(5) : clean;
  return rel.rfind("assets/", 0) == 0 ? AsciiAssetName(rel) : rel;
}

std::string AsciiAssetName(const std::string& rel) {
  bool plain = std::all_of(rel.begin(), rel.end(), [](char c) { return c >= 0x21 && c <= 0x7E; });
  if (plain) return rel;
  size_t slash = rel.rfind('/');
  std::string dir = slash == std::string::npos ? "" : rel.substr(0, slash + 1);
  for (char& c : dir)
    if (!(IsWordChar(c) || c == '-' || c == '/')) c = '_';
  // Non-ASCII directory bytes are replaced per UTF-16 unit in JS; fold multi-byte sequences to match.
  std::string dirFixed;
  for (size_t i = 0; i < dir.size();) {
    unsigned char c = static_cast<unsigned char>(dir[i]);
    if (c < 0x80) {
      dirFixed += dir[i++];
    } else {
      size_t j = i;
      char32_t cp = DecodeUtf8(dir, j);
      dirFixed += cp >= 0x10000 ? "__" : "_";
      i = j;
    }
  }
  std::string name = slash == std::string::npos ? rel : rel.substr(slash + 1);
  size_t dot = name.rfind('.');
  std::string stem = (dot != std::string::npos && dot > 0) ? name.substr(0, dot) : name;
  std::string ext;
  if (dot != std::string::npos && dot > 0)
    for (char c : name.substr(dot))
      if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.') ext += c;
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < rel.size();) h = (h ^ DecodeUtf8(rel, i)) * 16777619u;
  std::string ascii = StripUnderscores(ReplaceRuns(stem, [](char c) { return IsWordChar(c) || c == '-'; }));
  return dirFixed + (ascii.empty() ? "asset" : ascii) + "_u" + ToBase36(h) + ext;
}

std::string SanitizeImageTag(const std::string& raw) {
  std::string s = ReplaceRuns(Lower(raw), [](char c) { return IsLowerIdentChar(c) || c == ' '; });
  // .split(/\s+/) then strip "_" per word and drop empty words
  std::vector<std::string> words;
  std::string cur;
  auto flush = [&] {
    std::string w = StripUnderscores(cur);
    if (!w.empty()) words.push_back(w);
    cur.clear();
  };
  for (char c : s) {
    if (c == ' ') flush();
    else cur += c;
  }
  flush();
  if (words.empty()) return "image";
  if (words[0][0] >= '0' && words[0][0] <= '9') words[0] = "img_" + words[0];
  return Join(words, " ");
}

std::string CompileDialogueTextToRenpy(const std::string& rawText, const std::vector<std::pair<std::string, std::string>>* varNameMap) {
  std::string out;
  for (size_t i = 0; i < rawText.size(); ++i) {  // \r\n → \n
    if (rawText[i] == '\r' && i + 1 < rawText.size() && rawText[i + 1] == '\n') continue;
    out += rawText[i];
  }
  auto replaceAll = [](std::string s, const std::string& from, const std::string& to) {
    for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) s.replace(at, from.size(), to);
    return s;
  };
  out = replaceAll(out, "[r]", "\\n");
  out = replaceAll(out, "[l]", "{w}");
  out = replaceAll(out, "\n", "\\n");
  std::string esc;  // backslashes not followed by n are doubled
  for (size_t i = 0; i < out.size(); ++i) {
    if (out[i] == '\\' && !(i + 1 < out.size() && out[i + 1] == 'n')) esc += "\\\\";
    else esc += out[i];
  }
  out = replaceAll(esc, "\"", "\\\"");
  if (varNameMap) {
    std::string res;
    size_t i = 0;
    while (i < out.size()) {
      if (out[i] == '[') {
        size_t close = out.find(']', i + 1);
        if (close != std::string::npos && close > i + 1) {
          std::string inner = out.substr(i + 1, close - i - 1);
          std::string trimmed = Trim(inner);
          const std::string* mapped = nullptr;
          for (const auto& kv : *varNameMap)
            if (kv.first == trimmed) mapped = &kv.second;
          res += (mapped && !mapped->empty()) ? "[" + *mapped + "]" : "[[" + inner + "]";
          i = close + 1;
          continue;
        }
      }
      res += out[i++];
    }
    out = res;
  }
  return out;
}

std::vector<std::pair<std::string, std::string>> ScriptEntryLabels(const Json& scripts) {
  std::vector<std::pair<std::string, std::string>> out;
  std::unordered_set<std::string> used{"start"};
  for (size_t i = 0; i < scripts.size(); ++i) {
    JV s = scripts[i];
    if (i == 0) {
      out.emplace_back(s["id"].str(), "start");
      continue;
    }
    std::string f = s["fileName"].str();
    if (f.size() >= 4 && Lower(f.substr(f.size() - 4)) == ".rpy") f = f.substr(0, f.size() - 4);
    size_t slash = f.rfind('/');
    if (slash != std::string::npos) f = f.substr(slash + 1);
    std::string stem = StripUnderscores(ReplaceRuns(Lower(f), IsLowerIdentChar));
    if (stem.empty()) stem = "script";
    std::string base = "chapter_" + stem, label = base;
    for (int k = 2; used.count(label); ++k) label = base + "_" + std::to_string(k);
    used.insert(label);
    out.emplace_back(s["id"].str(), label);
  }
  return out;
}

IdentMaps BuildIdentMaps(const Json& project) {
  IdentMaps m;
  JV p(project);
  std::unordered_set<std::string> usedCharCodes;
  JV chars = p["characters"];
  for (size_t i = 0; i < chars.length(); ++i)
    if (chars[i]["external"].truthy() && IsPyIdent(chars[i]["codeId"].s())) usedCharCodes.insert(chars[i]["codeId"].s());
  for (size_t i = 0; i < chars.length(); ++i) {
    JV ch = chars[i];
    std::string code = ch["external"].truthy() && IsPyIdent(ch["codeId"].s()) ? ch["codeId"].s() : ToSafeIdent(Or(ch["codeId"], ch["displayName"], ""), "ch", &usedCharCodes);
    m.charCode[ch["id"].str()] = code;
    std::unordered_set<std::string> usedSpriteTags;
    JV sprites = ch["sprites"];
    for (size_t k = 0; k < sprites.length(); ++k) {
      JV sp = sprites[k];
      if (sp["imageTag"].truthy()) continue;
      m.spriteTag[sp["id"].str()] = ToSafeIdent(sp["outfit"].str() + "_" + sp["pose"].str() + "_" + sp["expression"].str(), "sp", &usedSpriteTags);
    }
  }
  std::unordered_set<std::string> usedBgTags;
  JV bgs = p["backgrounds"];
  for (size_t i = 0; i < bgs.length(); ++i)
    m.bgTag[bgs[i]["id"].str()] = bgs[i]["imageTag"].truthy() ? bgs[i]["imageTag"].str() : ToSafeIdent(bgs[i]["name"].str(), "bg", &usedBgTags);

  std::unordered_set<std::string> usedIdents{"start", "main_menu", "return", "true", "false", "none"};
  auto ensure = [&](JV name, bool persistent) {
    std::string key = Trim(name.str());
    if (key.empty() || m.var(key)) return;
    std::string base = ToSafeIdent(key, "v", &usedIdents);
    m.varIdent.emplace_back(key, persistent ? "persistent." + base : base);
  };
  JV vars = p["variables"];
  for (size_t i = 0; i < vars.length(); ++i) ensure(vars[i]["name"], vars[i]["persistent"].truthy());
  JV nodes = p["nodes"];
  for (size_t i = 0; i < nodes.length(); ++i) {
    JV n = nodes[i], d = n["data"];
    if (n["type"].is("event")) {
      JV ops = d["operations"];
      for (size_t k = 0; k < ops.length(); ++k) ensure(ops[k]["variable"], ops[k]["persistent"].truthy());
    } else if (n["type"].is("if")) {
      JV c = d["condition"];
      if (c.truthy() && !c["expression"].truthy() && c["variable"].truthy()) ensure(c["variable"], c["persistent"].truthy());
    } else if (n["type"].is("input")) {
      if (d["variable"].truthy()) ensure(d["variable"], false);
    } else if (n["type"].is("choice")) {
      JV opts = d["options"];
      for (size_t k = 0; k < opts.length(); ++k) {
        JV c = opts[k]["condition"];
        if (opts[k]["hasCondition"].truthy() && c.truthy() && !c["expression"].truthy() && c["variable"].truthy()) ensure(c["variable"], c["persistent"].truthy());
      }
    }
  }
  return m;
}

// ---------------------------------------------------------------------------------------------------
// compileProjectToRenpy

namespace {
double Px(double fraction, int size) { return Round(((fraction != 0 && !std::isnan(fraction)) ? fraction : 0) * size); }
}

CompiledRenpyBundle CompileProjectToRenpy(const Json& projectJson) {
  JV project(projectJson);
  JV settings = project["settings"];
  std::vector<JV> activeNodes;
  std::unordered_set<std::string> activeNodeIds;
  for (size_t i = 0; i < project["nodes"].length(); ++i) {
    JV n = project["nodes"][i];
    if (n["type"].is("memo")) continue;
    activeNodes.push_back(n);
    activeNodeIds.insert(n["id"].str());
  }
  std::vector<JV> activeEdges;
  for (size_t i = 0; i < project["edges"].length(); ++i) {
    JV e = project["edges"][i];
    if (activeNodeIds.count(e["source"].str()) && activeNodeIds.count(e["target"].str())) activeEdges.push_back(e);
  }

  IdentMaps maps = BuildIdentMaps(projectJson);
  int W = static_cast<int>(OrNum(settings["resolutionWidth"], 1280));
  int H = static_cast<int>(OrNum(settings["resolutionHeight"], 720));
  bool studioUi = !(settings["studioUi"].isBool() && !settings["studioUi"].truthy());

  struct VarDefault {
    std::string name, ident, type;
    Json val;
  };
  std::vector<VarDefault> varDefaults;
  std::unordered_set<std::string> declared;
  auto declare = [&](JV nameV, const std::string& type, const Json* val) {
    std::string key = Trim(nameV.str());
    const std::string* ident = maps.var(key);
    if (!ident || declared.count(key)) return;
    declared.insert(key);
    Json v = val ? *val : (type == "boolean" ? Json::Bool(false) : type == "number" ? Json::Number(0) : Json::String(""));
    varDefaults.push_back({key, *ident, type, v});
  };
  for (size_t i = 0; i < project["variables"].length(); ++i) {
    JV v = project["variables"][i];
    declare(v["name"], v["type"].str(), v["defaultValue"].json());
  }
  for (JV n : activeNodes) {
    JV d = n["data"];
    if (n["type"].is("event")) {
      for (size_t k = 0; k < d["operations"].length(); ++k) declare(d["operations"][k]["variable"], d["operations"][k]["valueType"].str(), nullptr);
    } else if (n["type"].is("if")) {
      JV c = d["condition"];
      if (c.truthy() && !c["expression"].truthy() && c["variable"].truthy()) declare(c["variable"], c["valueType"].str(), nullptr);
    } else if (n["type"].is("input")) {
      if (d["variable"].truthy()) {
        Json def = Json::String(Or(d["defaultValue"], ""));
        declare(d["variable"], "string", &def);
      }
    } else if (n["type"].is("choice")) {
      for (size_t k = 0; k < d["options"].length(); ++k) {
        JV opt = d["options"][k], c = opt["condition"];
        if (opt["hasCondition"].truthy() && c.truthy() && !c["expression"].truthy() && c["variable"].truthy()) declare(c["variable"], c["valueType"].str(), nullptr);
      }
    }
  }
  const auto& varNameMap = maps.varIdent;

  auto charById = [&](JV id) { return JV(FindById(project["characters"], id)); };
  auto bgById = [&](JV id) { return JV(FindById(project["backgrounds"], id)); };
  auto audioById = [&](JV id) { return JV(FindById(project["audio"], id)); };
  auto videoById = [&](JV id) { return JV(FindById(project["videos"], id)); };

  JV fonts = settings["fonts"];
  auto fontRef = [&](JV a, JV b) { return a.truthy() ? a : b; };
  FontPatch fontPatch;
  fontPatch.textFont = ResolveFontPath(projectJson, fontRef(fonts["dialogue"], fonts["global"]));
  fontPatch.nameFont = ResolveFontPath(projectJson, fontRef(fonts["name"], fonts["global"]));
  fontPatch.interfaceFont = ResolveFontPath(projectJson, fontRef(fonts["ui"], fonts["global"]));
  std::optional<std::string> titleFont = ResolveFontPath(projectJson, fontRef(fonts["title"], fontRef(fonts["ui"], fonts["global"])));

  // ------------------------------------------------------------- characters
  std::vector<std::string> charLines = {
      "# =============================================================================",
      "# RenNode Studio — 캐릭터, NVL 화자, 배경, 타이핑 효과음 콜백 정의",
      "# =============================================================================",
      "",
      "init python:",
      "    renpy.music.register_channel(\"typing\", mixer=\"sfx\", loop=False, stop_on_mute=True, tight=False)",
      "    def rn_make_typing_callback(sound_path, vol=0.5):",
      "        def _cb(event, interact=True, **kwargs):",
      "            if not interact or not sound_path:",
      "                return",
      "            if event == \"show\":",
      "                renpy.sound.play(sound_path, channel=\"typing\", loop=True, relative_volume=vol)",
      "            elif event in (\"slow_done\", \"end\"):",
      "                renpy.sound.stop(channel=\"typing\")",
      "        return _cb",
      "",
  };
  JV defaultTypingAudio = audioById(settings["defaultTypingSfxId"]);
  std::string defaultTypingPath = !defaultTypingAudio.undef() ? ToGameAssetPath(defaultTypingAudio["filePath"].s()) : "";
  std::string typingVol = ToFixed(Nullish(settings["typingSfxVolume"], 0.5), 2);
  if (!defaultTypingPath.empty()) {
    charLines.push_back("define narrator = Character(None, callback=rn_make_typing_callback(" + Quote(defaultTypingPath) + ", " + typingVol + "))");
    charLines.push_back("define rn_nvl_narrator = Character(None, kind=nvl, callback=rn_make_typing_callback(" + Quote(defaultTypingPath) + ", " + typingVol + "))");
  } else {
    charLines.push_back("define rn_nvl_narrator = Character(None, kind=nvl)");
  }
  charLines.push_back("");

  JV characters = project["characters"];
  for (size_t i = 0; i < characters.length(); ++i) {
    JV ch = characters[i];
    if (ch["external"].truthy()) continue;
    const std::string& code = maps.charCode[ch["id"].str()];
    JV chAudio = ch["defaultTypingSfxId"].truthy() ? audioById(ch["defaultTypingSfxId"]) : defaultTypingAudio;
    std::string chSoundPath = !chAudio.undef() ? ToGameAssetPath(chAudio["filePath"].s()) : "";
    std::string cbPart = !chSoundPath.empty() ? ", callback=rn_make_typing_callback(" + Quote(chSoundPath) + ", " + typingVol + ")" : "";
    auto whatFont = ResolveFontPath(projectJson, ch["dialogueFont"]);
    auto whoFont = ResolveFontPath(projectJson, ch["nameFont"]);
    std::string fontPart = (whatFont ? ", what_font=" + Quote(*whatFont) : "") + (whoFont ? ", who_font=" + Quote(*whoFont) : "");
    std::string color = Quote(Or(ch["nameColor"], "#ffffff"));
    charLines.push_back("define " + code + " = Character(" + ch["displayName"].q() + ", who_color=" + color + cbPart + fontPart + ")");
    charLines.push_back("define " + code + "_nvl = Character(" + ch["displayName"].q() + ", kind=nvl, who_color=" + color + cbPart + fontPart + ")");
  }

  auto disp = [&](const std::string& rel) { return Quote(DisplayableFor(projectJson, rel)); };

  JV animations = project["animations"];
  if (animations.isObj() && animations.json()->size()) {
    charLines.push_back("");
    charLines.push_back("# 움직이는 이미지 (GIF/WebP에서 추출한 프레임)");
    for (const auto& kv : animations.json()->members()) {
      JV anim(kv.second);
      charLines.push_back("image " + anim["imageName"].str() + ":");
      for (size_t f = 0; f < anim["frames"].length(); ++f) {
        charLines.push_back("    " + Quote(ToGameAssetPath(anim["frames"][f].str())));
        charLines.push_back("    pause " + ToFixed(Nullish(anim["delays"][f], 0.1), 3));
      }
      charLines.push_back("    repeat");
    }
  }

  charLines.push_back("");
  charLines.push_back("# 캐릭터 스탠딩 에셋");
  for (size_t i = 0; i < characters.length(); ++i) {
    JV ch = characters[i];
    const std::string& code = maps.charCode[ch["id"].str()];
    for (size_t k = 0; k < ch["sprites"].length(); ++k) {
      JV sp = ch["sprites"][k];
      if (sp["imageTag"].truthy()) continue;
      const std::string& tag = maps.spriteTag[sp["id"].str()];
      charLines.push_back("image " + code + " " + tag + " = " + disp(sp["filePath"].str()) + " # " + ch["displayName"].str() + " (" + sp["outfit"].str() + "/" + sp["pose"].str() + "/" + sp["expression"].str() + ")");
    }
  }

  charLines.push_back("");
  charLines.push_back("# 배경 에셋");
  JV backgrounds = project["backgrounds"];
  for (size_t i = 0; i < backgrounds.length(); ++i) {
    JV bg = backgrounds[i];
    if (bg["imageTag"].truthy()) continue;
    charLines.push_back("image " + maps.bgTag[bg["id"].str()] + " = Transform(" + disp(bg["filePath"].str()) + ", fit=\"cover\") # " + bg["name"].str());
  }

  JV images = project["images"];
  if (images.length()) {
    charLines.push_back("");
    charLines.push_back("# 기타 이미지");
    std::unordered_set<std::string> usedTags;
    for (size_t i = 0; i < images.length(); ++i) {
      JV im = images[i];
      std::string base = SanitizeImageTag(Or(im["imageTag"], im["name"], ""));
      std::string tag = base;
      for (int k = 2; usedTags.count(tag); ++k) tag = base + "_" + std::to_string(k);
      usedTags.insert(tag);
      charLines.push_back("image " + tag + " = " + disp(im["filePath"].str()) + " # " + im["name"].str());
    }
  }

  // ------------------------------------------------------------- transforms, GUI, plugins
  std::string transformsRpy = kTransformsRpy[0];
  std::optional<std::string> uiPresetsRpy;
  if (studioUi) uiPresetsRpy = CompileGuiScreens(projectJson, W, H, titleFont);

  std::vector<std::string> pluginParts;
  JV plugins = project["plugins"];
  for (size_t i = 0; i < plugins.length(); ++i) {
    JV pl = plugins[i];
    if (!pl["enabled"].truthy() || Trim(pl["code"].str()).empty()) continue;
    pluginParts.push_back("# Plugin: " + pl["name"].str() + " (" + Or(pl["author"], "local") + ")");
    pluginParts.push_back(studioUi ? InjectPluginLayers(pl["code"].str()) : pl["code"].str());
    pluginParts.push_back("");
  }
  std::string pluginsRpy;
  if (!pluginParts.empty()) {
    std::vector<std::string> all = {"# =============================================================================", "# RenNode Studio — 로컬 플러그인 스크립트",
                                    "# =============================================================================", ""};
    all.insert(all.end(), pluginParts.begin(), pluginParts.end());
    pluginsRpy = Join(all, "\n");
  } else {
    pluginsRpy = "# RenNode Studio — 활성화된 플러그인이 없습니다.\n";
  }

  // ------------------------------------------------------------- node graph → labels
  std::unordered_map<std::string, JV> nodeMap;
  std::unordered_map<std::string, std::vector<JV>> outEdges, inEdges;
  for (JV n : activeNodes) {
    nodeMap[n["id"].str()] = n;
    outEdges[n["id"].str()];
    inEdges[n["id"].str()];
  }
  for (JV e : activeEdges) {
    outEdges[e["source"].str()].push_back(e);
    inEdges[e["target"].str()].push_back(e);
  }
  auto nodeOf = [&](const std::string& id) -> JV {
    auto it = nodeMap.find(id);
    return it == nodeMap.end() ? JV() : it->second;
  };

  std::unordered_set<std::string> usedLabels;
  std::unordered_map<std::string, std::string> nodeLabelMap;
  JV entryStartNode;
  for (JV n : activeNodes)
    if (n["type"].is("start") && n["data"]["isEntry"].truthy()) { entryStartNode = n; break; }
  if (entryStartNode.undef())
    for (JV n : activeNodes)
      if (n["type"].is("start") && n["data"]["labelName"].is("start")) { entryStartNode = n; break; }
  if (entryStartNode.undef())
    for (JV n : activeNodes)
      if (n["type"].is("start")) { entryStartNode = n; break; }
  if (entryStartNode.undef() && !activeNodes.empty()) entryStartNode = activeNodes[0];
  std::string entryId = entryStartNode.undef() ? std::string() : entryStartNode["id"].str();

  if (!entryStartNode.undef()) {
    usedLabels.insert("start");
    nodeLabelMap[entryId] = "start";
  }
  Json emptyScripts = Json::Array();
  auto chapterLabels = ScriptEntryLabels(project["scripts"].length() ? *project["scripts"].json() : emptyScripts);
  auto chapterLabel = [&](const std::string& scriptId) -> const std::string* {
    for (const auto& kv : chapterLabels)
      if (kv.first == scriptId) return &kv.second;
    return nullptr;
  };
  for (JV n : activeNodes) {
    if (!n["type"].is("scriptStart") || !n["scriptId"].truthy()) continue;
    const std::string* label = chapterLabel(n["scriptId"].str());
    if (label && *label != "start" && !usedLabels.count(*label)) {
      usedLabels.insert(*label);
      nodeLabelMap[n["id"].str()] = *label;
    }
  }
  for (JV n : activeNodes) {
    if (!n["type"].is("start") || n["id"].str() == entryId) continue;
    std::string wanted = Trim(Or(n["data"]["labelName"], ""));
    if (IsPyIdent(wanted) && !usedLabels.count(wanted)) {
      usedLabels.insert(wanted);
      nodeLabelMap[n["id"].str()] = wanted;
    }
  }
  for (JV n : activeNodes) {
    if (!n["type"].is("start") || nodeLabelMap.count(n["id"].str())) continue;
    JV d = n["data"];
    nodeLabelMap[n["id"].str()] = ToSafeIdent(d["labelName"].truthy() ? d["labelName"].str() : d["title"].truthy() ? d["title"].str() : n["id"].str(), "lbl", &usedLabels);
  }

  OrderedSet needsLabel;
  if (!entryStartNode.undef()) needsLabel.add(entryId);
  for (JV n : activeNodes) {
    size_t ins = inEdges[n["id"].str()].size();
    if (n["type"].is("start") || n["type"].is("scriptStart") || ins > 1 || ins == 0) needsLabel.add(n["id"].str());
  }

  // Break cycles with labels (iterative DFS).
  std::unordered_map<std::string, int> visitState;  // 1 visiting, 2 done
  auto dfsCycle = [&](const std::string& rootId) {
    std::vector<std::pair<std::string, size_t>> stack{{rootId, 0}};
    visitState[rootId] = 1;
    while (!stack.empty()) {
      auto& top = stack.back();
      const auto& edges = outEdges[top.first];
      if (top.second >= edges.size()) {
        visitState[top.first] = 2;
        stack.pop_back();
        continue;
      }
      std::string target = edges[top.second++]["target"].str();
      auto it = visitState.find(target);
      if (it != visitState.end() && it->second == 1) needsLabel.add(target);
      else if (it == visitState.end()) {
        visitState[target] = 1;
        stack.push_back({target, 0});
      }
    }
  };
  if (!entryStartNode.undef()) dfsCycle(entryId);
  for (JV n : activeNodes)
    if (!visitState.count(n["id"].str())) dfsCycle(n["id"].str());

  for (const std::string& id : needsLabel.order) {
    if (nodeLabelMap.count(id)) continue;
    std::string base = "_rn_";
    for (char c : id) base += IsWordChar(c) ? c : '_';
    // JS replaces per UTF-16 unit; non-ASCII ids are not produced by the studio, so bytes are close enough.
    std::string label = base;
    for (int i = 2; usedLabels.count(label); ++i) label = base + "_" + std::to_string(i);
    usedLabels.insert(label);
    nodeLabelMap[id] = label;
  }

  auto getNextTarget = [&](const std::string& nodeId, const std::string& handleId) -> std::string {
    const auto& edges = outEdges[nodeId];
    if (!handleId.empty()) {
      for (JV e : edges)
        if (e["sourceHandle"].is(handleId)) return e["target"].str();
      return "";
    }
    for (JV e : edges)
      if (!e["sourceHandle"].truthy()) return e["target"].str();
    return edges.empty() ? "" : edges[0]["target"].str();
  };

  auto formatCondition = [&](JV cond) -> std::string {
    if (cond["expression"].isStr() && !Trim(cond["expression"].s()).empty()) return Trim(cond["expression"].s());
    const std::string* ident = maps.var(Trim(cond["variable"].str()));
    std::string id = ident && !ident->empty() ? *ident : "False";
    return id + " " + cond["operator"].str() + " " + PyLiteral(cond["value"], cond["valueType"].isStr() ? cond["valueType"].s() : "");
  };

  auto resolveLabelTarget = [&](JV targetLabel) -> std::string {
    for (JV n : activeNodes)
      if (n["type"].is("start") && (n["data"]["labelName"].strictEq(targetLabel) || n["id"].strictEq(targetLabel))) return nodeLabelMap[n["id"].str()];
    std::string t = Trim(Or(targetLabel, ""));
    return IsPyIdent(t) ? t : ToSafeIdent(t.empty() ? "start" : t, "lbl");
  };

  auto dialogueLiteral = [&](const std::string& text, JV raw) { return raw.truthy() ? text : CompileDialogueTextToRenpy(text, &varNameMap); };

  auto characterImageTag = [&](JV charId) -> std::optional<std::string> {
    JV ch = charById(charId);
    if (ch.undef()) return std::nullopt;
    return ch["imageTag"].truthy() ? ch["imageTag"].str() : maps.charCode[ch["id"].str()];
  };

  auto posOf = [](JV d, double& x, double& y) {
    if (!d["positionPreset"].is("custom") && PositionPreset(d["positionPreset"].str(), x, y)) return;
    x = d["xalign"].num();
    y = d["yalign"].num();
  };

  auto emitNodeBody = [&](JV node, const std::string& indent, std::vector<std::string>& out) {
    JV d = node["data"];
    std::string type = node["type"].str();
    if (type == "start") {
      if (d["title"].truthy()) out.push_back(indent + "# [섹션] " + d["title"].str());
    } else if (type == "scriptStart") {
    } else if (type == "scriptSwitch") {
      std::string target = Or(d["targetScriptId"], "");
      const std::string* label = chapterLabel(target);
      out.push_back(indent + "jump " + (label && !label->empty() ? *label : "start"));
    } else if (type == "dialogue") {
      if (d["windowAction"].is("show")) out.push_back(indent + "window show");
      else if (d["windowAction"].is("hide")) out.push_back(indent + "window hide");
      else if (d["windowAction"].is("auto")) out.push_back(indent + "window auto");
      auto lineFont = ResolveFontPath(projectJson, d["font"]);
      std::string body = d["rawText"].truthy() ? d["text"].str() : CompileDialogueTextToRenpy(Or(d["text"], ""), &varNameMap);
      std::string text = lineFont ? "{font=" + *lineFont + "}" + body + "{/font}" : body;
      JV speaker = d["speakerId"].truthy() ? charById(d["speakerId"]) : JV();
      if (!speaker.undef()) {
        const std::string& code = maps.charCode[speaker["id"].str()];
        out.push_back(indent + (d["nvl"].truthy() && !speaker["external"].truthy() ? code + "_nvl" : code) + " \"" + text + "\"");
      } else {
        out.push_back(d["nvl"].truthy() ? indent + "rn_nvl_narrator \"" + text + "\"" : indent + "\"" + text + "\"");
      }
    } else if (type == "event") {
      if (d["title"].truthy()) out.push_back(indent + "# [이벤트] " + d["title"].str());
      for (size_t k = 0; k < d["operations"].length(); ++k) {
        JV op = d["operations"][k];
        if (!op["variable"].isStr() || Trim(op["variable"].s()).empty()) continue;
        const std::string* ident = maps.var(Trim(op["variable"].s()));
        if (!ident) continue;
        std::string rhs = PyLiteral(op["value"], op["valueType"].isStr() ? op["valueType"].s() : "");
        if (op["operator"].is("/=") && op["valueType"].is("number")) out.push_back(indent + "$ " + *ident + " = " + *ident + " / (" + rhs + " if " + rhs + " != 0 else 1) # " + op["variable"].str());
        else out.push_back(indent + "$ " + *ident + " " + op["operator"].str() + " " + rhs + " # " + op["variable"].str());
      }
    } else if (type == "bgm") {
      JV audio = audioById(d["audioId"]);
      std::string fadeOutPart = d["fadeOut"].num() > 0 ? " fadeout " + d["fadeOut"].str() : "";
      std::string fadeInPart = d["fadeIn"].num() > 0 ? " fadein " + d["fadeIn"].str() : "";
      std::string volPart = !d["volume"].undef() && !(d["volume"].isNum() && d["volume"].num() == 1) ? " volume " + d["volume"].str() : "";
      std::string loopPart = d["loop"].isBool() && !d["loop"].truthy() ? " noloop" : "";
      if (d["action"].is("stop")) {
        out.push_back(indent + "stop music" + fadeOutPart);
      } else if (!audio.undef()) {
        std::string p = Quote(ToGameAssetPath(audio["filePath"].s()));
        if (d["action"].is("swap") && d["fadeOut"].num() > 0) out.push_back(indent + "play music " + p + fadeOutPart + fadeInPart + volPart + loopPart + " # 교체: " + audio["name"].str());
        else out.push_back(indent + "play music " + p + fadeInPart + volPart + loopPart + " # " + audio["name"].str());
      } else {
        out.push_back(indent + "# (BGM 에셋 미선택)");
      }
    } else if (type == "sfx") {
      JV audio = audioById(d["audioId"]);
      if (!audio.undef()) {
        std::string volPart = !d["volume"].undef() && !(d["volume"].isNum() && d["volume"].num() == 1) ? " volume " + d["volume"].str() : "";
        out.push_back(indent + "play sound " + Quote(ToGameAssetPath(audio["filePath"].s())) + volPart + (d["loop"].truthy() ? " loop" : "") + " # 효과음: " + audio["name"].str());
      } else {
        out.push_back(indent + "# (효과음 에셋 미선택)");
      }
    } else if (type == "voice") {
      if (d["action"].is("stop")) {
        out.push_back(indent + "voice sustain");
        out.push_back(indent + "stop voice");
      } else {
        JV audio = audioById(d["audioId"]);
        if (!audio.undef()) out.push_back(indent + "voice " + Quote(ToGameAssetPath(audio["filePath"].s())) + " # 보이스: " + audio["name"].str());
        else out.push_back(indent + "# (보이스 에셋 미선택)");
      }
    } else if (type == "character") {
      JV ch = charById(d["characterId"]);
      if (ch.undef()) {
        out.push_back(indent + "# (캐릭터 미선택)");
        return;
      }
      std::string withClause = d["transition"].is("dissolve") ? " with dissolve" : d["transition"].is("fade") ? " with fade" : "";
      if (d["action"].is("hide")) {
        out.push_back(indent + "hide " + characterImageTag(ch["id"]).value_or("null") + withClause);
        return;
      }
      JV sp;
      for (size_t k = 0; k < ch["sprites"].length(); ++k)
        if (ch["sprites"][k]["id"].strictEq(d["spriteId"])) { sp = ch["sprites"][k]; break; }
      if (sp.undef()) sp = ch["sprites"][0];
      if (sp.undef()) {
        out.push_back(indent + "# (" + ch["displayName"].str() + " 스프라이트 없음)");
        return;
      }
      std::string imageName;
      if (sp["imageTag"].truthy()) imageName = sp["imageTag"].str();
      else {
        auto st = maps.spriteTag.find(sp["id"].str());
        imageName = maps.charCode[ch["id"].str()] + " " + (st == maps.spriteTag.end() ? "undefined" : st->second);
      }
      if (d["placement"].is("keep")) {
        out.push_back(indent + "show " + imageName + withClause);
      } else if (d["placement"].is("raw") && d["rawAt"].isStr() && !Trim(d["rawAt"].s()).empty()) {
        out.push_back(indent + "show " + imageName + " at " + Trim(d["rawAt"].s()) + withClause);
      } else {
        double x, y;
        posOf(d, x, y);
        double xf = d["flipX"].truthy() ? -1.0 : 1.0;
        std::string sc = ToFixed(OrNum(d["scale"], 1.0), 2);
        out.push_back(indent + "show " + imageName + " at rn_pos(xp=" + ToFixed(x, 2) + ", yp=" + ToFixed(y, 2) + ", sc=" + sc + ", xf=" + ToFixed(xf, 1) + ")" + withClause);
      }
    } else if (type == "characterAnim") {
      auto tag = characterImageTag(d["characterId"]);
      if (!tag) {
        out.push_back(indent + "# (애니메이션 대상 캐릭터 미선택)");
        return;
      }
      double cnt = Max(1, Round(OrNum(d["repeatCount"], 1)));
      std::string dur = ToFixed(OrNum(d["duration"], 0.18), 2);
      double amp = Round(OrNum(d["intensity"], 36));
      out.push_back(indent + "show " + *tag + " at rn_anim_" + d["animation"].str() + "(cnt=" + N(cnt) + ", dur=" + dur + ", amp=" + N(amp) + ")");
      out.push_back(indent + "$ renpy.pause(" + ToFixed(Max(0.2, cnt * JV(Json::String(dur)).num() * 2), 2) + ", hard=False)");
    } else if (type == "characterMove") {
      auto tag = characterImageTag(d["characterId"]);
      if (!tag) {
        out.push_back(indent + "# (이동 대상 캐릭터 미선택)");
        return;
      }
      double x, y;
      posOf(d, x, y);
      double xf = d["flipX"].truthy() ? -1.0 : 1.0;
      out.push_back(indent + "show " + *tag + " at rn_move_" + Or(d["easing"], "ease") + "(xp=" + ToFixed(x, 2) + ", yp=" + ToFixed(y, 2) + ", sc=" + ToFixed(OrNum(d["scale"], 1), 2) + ", xf=" + ToFixed(xf, 1) + ", dur=" + ToFixed(OrNum(d["duration"], 0.5), 2) + ")");
    } else if (type == "bg") {
      JV bg = bgById(d["bgId"]);
      std::string dur = ToFixed(OrNum(d["duration"], 0.6), 2);
      double durN = JV(Json::String(dur)).num();
      std::string bgExpr = !bg.undef() ? maps.bgTag[bg["id"].str()] : "Solid(" + Quote(Or(d["fallbackColor"], "#111827")) + ")";
      std::string scenePart = !bg.undef() ? "scene " + bgExpr : "scene expression " + bgExpr;
      if (d["transition"].is("blur")) {
        out.push_back(indent + scenePart + " at rn_bg_blur_in(dur=" + dur + ")");
        return;
      }
      std::string t = d["transition"].str(), withClause;
      if (t == "dissolve") withClause = " with Dissolve(" + dur + ")";
      else if (t == "fadein") withClause = " with Fade(0.0, 0.0, " + dur + ")";
      else if (t == "fadeout") withClause = " with Fade(" + ToFixed(durN * 0.5, 2) + ", 0.1, " + ToFixed(durN * 0.5, 2) + ")";
      else if (t == "mosaic") withClause = " with Pixellate(" + dur + ", 6)";
      else if (t == "wipeleft") withClause = " with CropMove(" + dur + ", \"wipeleft\")";
      else if (t == "wiperight") withClause = " with CropMove(" + dur + ", \"wiperight\")";
      else if (t == "blinds") withClause = " with blinds";
      out.push_back(indent + scenePart + withClause);
    } else if (type == "cameraEffect") {
      std::string dur = ToFixed(OrNum(d["duration"], 0.5), 2);
      if (d["effect"].is("vpunch")) out.push_back(indent + "with vpunch");
      else if (d["effect"].is("hpunch")) out.push_back(indent + "with hpunch");
      else if (d["effect"].is("flash")) out.push_back(indent + "with Fade(0.08, 0.05, 0.25, color=\"#ffffff\")");
      else if (d["effect"].is("zoomIn")) {
        out.push_back(indent + "camera:");
        out.push_back(indent + "    subpixel True");
        out.push_back(indent + "    align (0.5, 0.5)");
        out.push_back(indent + "    ease " + dur + " zoom " + ToFixed(OrNum(d["zoom"], 1.25), 2));
      } else {
        out.push_back(indent + "camera:");
        out.push_back(indent + "    ease " + dur + " zoom 1.0 align (0.5, 0.5)");
      }
    } else if (type == "pause") {
      out.push_back(indent + "$ renpy.pause(" + ToFixed(OrNum(d["seconds"], 1.0), 2) + ", hard=" + (d["hard"].truthy() ? "True" : "False") + ")");
    } else if (type == "input") {
      const std::string* ident = maps.var(Trim(Or(d["variable"], "")));
      std::string id = ident && !ident->empty() ? *ident : "rn_input_value";
      std::string prompt = Quote(d["prompt"].truthy() ? d["prompt"].str() : TrU8("이름을 입력하세요."));
      std::string defVal = Quote(d["defaultValue"].truthy() ? d["defaultValue"].str() : TrU8("주인공"));
      double maxLen = Max(1, Round(OrNum(d["maxLength"], 16)));
      out.push_back(indent + "$ " + id + " = renpy.input(" + prompt + ", default=" + defVal + ", length=" + N(maxLen) + ").strip() or " + defVal + " # " + d["variable"].str());
    } else if (type == "notify") {
      out.push_back(indent + "$ renpy.notify(" + Quote(Or(d["message"], "")) + ")");
    } else if (type == "video") {
      JV vid = videoById(d["videoId"]);
      if (!vid.undef()) out.push_back(indent + "$ renpy.movie_cutscene(" + Quote(ToGameAssetPath(vid["filePath"].s())) + ") # " + vid["name"].str());
      else out.push_back(indent + "# (비디오 에셋 미선택)");
    } else if (type == "nvlMode") {
      out.push_back(indent + "nvl " + Or(d["action"], "clear"));
    } else if (type == "uiChange") {
      JV preset(FindById(project["uiPresets"], d["presetId"]));
      std::string name = (!preset.undef() && preset["name"].truthy()) ? preset["name"].str() : d["presetId"].str();
      out.push_back(indent + "$ rn_active_ui = " + d["presetId"].q() + " # UI 변경: " + name);
    } else if (type == "jump") {
      out.push_back(indent + "jump " + resolveLabelTarget(d["targetLabel"]));
    } else if (type == "call") {
      out.push_back(indent + "call " + resolveLabelTarget(d["targetLabel"]));
    } else if (type == "code") {
      auto codeLines = SplitLines(Or(d["code"], ""));
      bool any = std::any_of(codeLines.begin(), codeLines.end(), [](const std::string& l) { return !Trim(l).empty(); });
      if (!any) {
        out.push_back(indent + "pass");
        return;
      }
      for (const auto& l : codeLines) out.push_back(!Trim(l).empty() ? indent + l : "");
    } else if (type == "plugin") {
      PluginNodeSpec spec;
      if (project.json() && d.json() && FindPluginNodeSpec(*project.json(), d["pluginId"].str(), d["pluginNodeId"].str(), spec, false)) {
        auto codeLines = FormatPluginNodeEmitLines(spec, *d.json());
        bool any = std::any_of(codeLines.begin(), codeLines.end(), [](const std::string& l) { return !Trim(l).empty(); });
        if (!any) {
          out.push_back(indent + "pass");
          return;
        }
        for (const auto& l : codeLines) out.push_back(!Trim(l).empty() ? indent + l : "");
      } else {
        out.push_back(indent + "# [플러그인 노드 미등록: " + Or(d["label"], d["pluginNodeId"], "plugin") + "]");
        out.push_back(indent + "pass");
      }
    } else if (type == "end") {
      if (d["endingTitle"].truthy()) out.push_back(indent + "# [엔딩] " + d["endingTitle"].str());
      out.push_back(indent + "return");
    }
  };

  auto emitComments = [&](JV node, const std::string& indent, std::vector<std::string>& out) {
    for (size_t k = 0; k < node["comments"].length(); ++k) out.push_back(indent + node["comments"][k].str());
  };

  std::unordered_set<std::string> emittedNodes;
  std::function<void(const std::string&, const std::string&, std::vector<std::string>&, bool)> emitFlowFrom;
  emitFlowFrom = [&](const std::string& startId, const std::string& indent, std::vector<std::string>& out, bool isBlockEntry) {
    std::string nodeId = startId;
    bool first = true;
    while (!nodeId.empty()) {
      JV node = nodeOf(nodeId);
      if (node.undef()) return;
      bool entryHere = first && isBlockEntry;
      first = false;
      if (!entryHere && needsLabel.has(nodeId)) {
        out.push_back(indent + "jump " + nodeLabelMap[nodeId]);
        return;
      }
      if (emittedNodes.count(nodeId)) {
        if (nodeLabelMap.count(nodeId)) out.push_back(indent + "jump " + nodeLabelMap[nodeId]);
        return;
      }
      emittedNodes.insert(nodeId);
      if (!node["type"].is("start") && !node["type"].is("scriptStart")) emitComments(node, indent, out);

      if (node["type"].is("choice")) {
        JV d = node["data"];
        out.push_back(indent + "menu:");
        if (d["promptText"].isStr() && !Trim(d["promptText"].s()).empty()) {
          std::string prompt = dialogueLiteral(d["promptText"].s(), d["rawText"]);
          JV speaker = d["speakerId"].truthy() ? charById(d["speakerId"]) : JV();
          out.push_back(!speaker.undef() ? indent + "    " + maps.charCode[speaker["id"].str()] + " \"" + prompt + "\"" : indent + "    \"" + prompt + "\"");
        }
        JV opts = d["options"];
        if (opts.length() == 0) {
          out.push_back(indent + "    " + Quote(TrU8("계속하기")) + ":");
          out.push_back(indent + "        return");
        }
        for (size_t k = 0; k < opts.length(); ++k) {
          JV opt = opts[k];
          std::string optText = dialogueLiteral(opt["text"].truthy() ? opt["text"].str() : TrU8("선택지"), d["rawText"]);
          JV c = opt["condition"];
          std::string condPart = opt["hasCondition"].truthy() && c.truthy() && (c["expression"].truthy() || c["variable"].truthy()) ? " if " + formatCondition(c) : "";
          out.push_back(indent + "    \"" + optText + "\"" + condPart + ":");
          std::string targetId = getNextTarget(node["id"].str(), "opt-" + opt["id"].str());
          if (!targetId.empty()) emitFlowFrom(targetId, indent + "        ", out, false);
          else out.push_back(indent + "        return");
        }
        return;
      }
      if (node["type"].is("if")) {
        JV d = node["data"], c = d["condition"];
        std::string condExpr = c.truthy() && (c["expression"].truthy() || c["variable"].truthy()) ? formatCondition(c) : "True";
        std::string trueTarget = getNextTarget(node["id"].str(), "true");
        std::string falseTarget = getNextTarget(node["id"].str(), "false");
        out.push_back(indent + "if " + condExpr + ":");
        if (!trueTarget.empty()) emitFlowFrom(trueTarget, indent + "    ", out, false);
        else out.push_back(indent + "    return");
        out.push_back(indent + "else:");
        if (!falseTarget.empty()) emitFlowFrom(falseTarget, indent + "    ", out, false);
        else out.push_back(indent + "    return");
        return;
      }
      emitNodeBody(node, indent, out);
      if (node["type"].is("jump") || node["type"].is("end") || node["type"].is("scriptSwitch")) return;
      std::string nextId = getNextTarget(node["id"].str(), "");
      if (nextId.empty()) {
        out.push_back(indent + "return");
        return;
      }
      nodeId = nextId;
    }
  };

  // Group labels by chapter file
  Json defaultScripts = Json::Array();
  {
    Json s = Json::Object();
    s.set("id", Json::String("__default"));
    s.set("fileName", Json::String("script.rpy"));
    s.set("title", Json::String("메인"));
    defaultScripts.push(s);
  }
  JV scripts = project["scripts"].length() ? project["scripts"] : JV(defaultScripts);
  std::unordered_set<std::string> scriptIds;
  for (size_t i = 0; i < scripts.length(); ++i) scriptIds.insert(scripts[i]["id"].str());
  auto fileOf = [&](JV n) { return n["scriptId"].truthy() && scriptIds.count(n["scriptId"].str()) ? n["scriptId"].str() : scripts[0]["id"].str(); };

  std::vector<std::string> orderedLabels;
  auto pushUnique = [&](const std::string& id) {
    if (std::find(orderedLabels.begin(), orderedLabels.end(), id) == orderedLabels.end()) orderedLabels.push_back(id);
  };
  if (!entryStartNode.undef()) orderedLabels.push_back(entryId);
  for (JV n : activeNodes)
    if (n["type"].is("scriptStart")) pushUnique(n["id"].str());
  for (JV n : activeNodes)
    if (n["type"].is("start")) pushUnique(n["id"].str());
  for (const auto& id : needsLabel.order) pushUnique(id);

  auto orderedOut = [&](JV node) {
    std::vector<JV> outs = outEdges[node["id"].str()];
    if (node["type"].is("choice")) {
      std::vector<std::string> order;
      JV opts = node["data"]["options"];
      for (size_t k = 0; k < opts.length(); ++k) order.push_back("opt-" + opts[k]["id"].str());
      auto idx = [&](JV e) {
        std::string h = Or(e["sourceHandle"], "");
        auto it = std::find(order.begin(), order.end(), h);
        return it == order.end() ? -1 : static_cast<int>(it - order.begin());
      };
      std::stable_sort(outs.begin(), outs.end(), [&](JV a, JV b) { return idx(a) < idx(b); });
    } else if (node["type"].is("if")) {
      std::stable_sort(outs.begin(), outs.end(), [](JV a, JV b) { return (a["sourceHandle"].is("true") ? 0 : 1) < (b["sourceHandle"].is("true") ? 0 : 1); });
    }
    return outs;
  };
  std::unordered_map<std::string, std::vector<std::string>> ownedHelpers;
  std::unordered_set<std::string> ownedSet;
  for (const auto& startId : orderedLabels) {
    JV sn = nodeOf(startId);
    std::string startType = sn.undef() ? "" : sn["type"].str();
    if (startType != "start" && startType != "scriptStart" && startId != entryId) continue;
    std::vector<std::string> owned;
    std::unordered_set<std::string> seen{startId};
    std::vector<std::string> stack{startId};
    while (!stack.empty()) {
      std::string id = stack.back();
      stack.pop_back();
      if (id != startId && needsLabel.has(id) && !ownedSet.count(id)) {
        ownedSet.insert(id);
        owned.push_back(id);
      }
      auto outs = orderedOut(nodeOf(id));
      for (int k = static_cast<int>(outs.size()) - 1; k >= 0; --k) {
        std::string t = outs[static_cast<size_t>(k)]["target"].str();
        JV tn = nodeOf(t);
        std::string tt = tn.undef() ? "" : tn["type"].str();
        if (!seen.count(t) && tt != "start" && tt != "scriptStart") {
          seen.insert(t);
          stack.push_back(t);
        }
      }
    }
    ownedHelpers[startId] = owned;
  }

  std::unordered_map<std::string, std::vector<std::string>> labelsByScript;
  auto pushLabel = [&](const std::string& id) { labelsByScript[fileOf(nodeOf(id))].push_back(id); };
  for (const auto& id : orderedLabels) {
    if (ownedSet.count(id)) continue;
    pushLabel(id);
    for (const auto& helper : ownedHelpers[id]) pushLabel(helper);
  }

  CompiledRenpyBundle bundle;
  for (size_t idx = 0; idx < scripts.length(); ++idx) {
    JV script = scripts[idx];
    std::vector<std::string> lines = {
        "# =============================================================================",
        "# " + OrLast(settings["gameTitle"], project["name"]) + " — " + OrLast(script["title"], script["fileName"]) + " (RenNode Studio 자동 생성)",
        "# =============================================================================",
        "",
    };
    if (script["preamble"].isStr() && !Trim(script["preamble"].s()).empty()) {
      lines.push_back(TrimEnd(script["preamble"].s()));
      lines.push_back("");
    }
    if (idx == 0 && !varDefaults.empty()) {
      lines.push_back("# 이벤트 변수 기본값");
      for (const auto& v : varDefaults) lines.push_back("default " + v.ident + " = " + PyLiteral(JV(v.val), v.type) + " # " + v.name);
      lines.push_back("");
    }
    for (const auto& id : labelsByScript[script["id"].str()]) {
      JV node = nodeOf(id);
      emitComments(node, "", lines);
      lines.push_back("label " + nodeLabelMap[id] + ":");
      std::vector<std::string> blockLines;
      emitFlowFrom(id, "    ", blockLines, true);
      if (blockLines.empty()) blockLines.push_back("    return");
      lines.insert(lines.end(), blockLines.begin(), blockLines.end());
      lines.push_back("");
    }
    if (script["epilogue"].isStr() && !Trim(script["epilogue"].s()).empty()) {
      lines.push_back(TrimEnd(script["epilogue"].s()));
      lines.push_back("");
    }
    bundle.scriptFiles.push_back({script["id"].str(), script["fileName"].str(), Join(lines, "\n")});
  }

  bundle.charactersRpy = Join(charLines, "\n");
  bundle.transformsRpy = transformsRpy;
  bundle.uiPresetsRpy = uiPresetsRpy;
  bundle.pluginsRpy = pluginsRpy;
  bundle.fontPatch = fontPatch;
  bundle.varNameMap = varNameMap;
  return bundle;
}

// ---------------------------------------------------------------------------------------------------
// Plugin screens and studio GUI screens

namespace {
std::string InjectPluginLayers(const std::string& code) {
  auto lines = SplitLines(code);
  std::vector<std::string> out;
  for (size_t i = 0; i < lines.size(); ++i) {
    out.push_back(lines[i]);
    // /^screen\s+([A-Za-z_]\w*).*:\s*(#.*)?$/
    const std::string& l = lines[i];
    if (l.rfind("screen", 0) != 0) continue;
    size_t k = 6, ws = k;
    while (k < l.size() && (l[k] == ' ' || l[k] == '\t' || l[k] == '\f' || l[k] == '\v')) ++k;
    if (k == ws || k >= l.size() || !((l[k] >= 'A' && l[k] <= 'Z') || (l[k] >= 'a' && l[k] <= 'z') || l[k] == '_')) continue;
    size_t nameStart = k;
    while (k < l.size() && IsWordChar(l[k])) ++k;
    std::string name = l.substr(nameStart, k - nameStart);
    bool ok = false;
    for (size_t c = l.find(':', k); c != std::string::npos && !ok; c = l.find(':', c + 1)) {
      size_t r = c + 1;
      while (r < l.size() && (l[r] == ' ' || l[r] == '\t')) ++r;
      ok = r == l.size() || l[r] == '#';
    }
    if (!ok) continue;
    size_t j = i + 1;
    while (j < lines.size() && Trim(lines[j]).empty()) ++j;
    std::string indent = "    ";
    if (j < lines.size()) {
      size_t w = 0;
      while (w < lines[j].size() && (lines[j][w] == ' ' || lines[j][w] == '\t')) ++w;
      indent = lines[j].substr(0, w);
    }
    out.push_back((indent.empty() ? "    " : indent) + "use rn_plugin_layers(" + Quote(name) + ")");
  }
  return Join(out, "\n");
}

std::string PyBool(JV v) { return v.truthy() ? "True" : "False"; }

std::string CompileGuiScreens(const Json& projectJson, int W, int H, const std::optional<std::string>& titleFontPath) {
  JV project(projectJson);
  JV settings = project["settings"];
  JV presets = project["uiPresets"];
  std::string defaultPresetId = settings["activeUiPresetId"].truthy() ? settings["activeUiPresetId"].str() : presets[0]["id"].truthy() ? presets[0]["id"].str() : "preset_renpy_default";
  const std::string uiFont = "gui.interface_text_font";
  std::string titleFont = titleFontPath ? Quote(*titleFontPath) : uiFont;
  auto disp = [&](const std::string& rel) { return Quote(DisplayableFor(projectJson, rel)); };
  auto font = [&](JV ref, const std::string& fallback = "None") {
    auto f = ResolveFontPath(projectJson, ref);
    return f ? Quote(*f) : fallback;
  };
  auto px = [](double fraction, int size) { return Px(fraction, size); };
  auto pos = [&](JV x, JV y) { return "(" + N(px(x.num(), W)) + ", " + N(px(y.num(), H)) + ")"; };
  auto size = [&](double w, double h, double dw = 0.1, double dh = 0.05) {
    (void)dw;
    (void)dh;
    return "(" + N(Max(1, px(w, W))) + ", " + N(Max(1, px(h, H))) + ")";
  };
  // size(w, h, dw, dh) with JS `w ?? dw`
  auto sizeJ = [&](JV w, JV h, double dw = 0.1, double dh = 0.05) { return size(Nullish(w, dw), Nullish(h, dh)); };

  auto pyButton = [&](JV b) {
    std::string idle = b["idleImage"].truthy() ? disp(b["idleImage"].str()) : "None";
    std::string hover = b["hoverImage"].truthy() ? disp(b["hoverImage"].str()) : b["idleImage"].truthy() ? disp(b["idleImage"].str()) : "None";
    return "{\"id\": " + b["id"].q() + ", \"label\": " + b["label"].q() + ", \"visible\": " + PyBool(b["visible"]) + ", \"pos\": " + pos(b["x"], b["y"]) + ", \"size\": " + sizeJ(b["w"], b["h"]) +
           ", \"idle\": " + idle + ", \"hover\": " + hover + ", \"font\": " + font(b["font"]) + "}";
  };
  auto pyButtons = [&](JV arr) {
    std::vector<std::string> v;
    for (size_t i = 0; i < arr.length(); ++i) v.push_back(pyButton(arr[i]));
    return Join(v, ", ");
  };

  auto pyLayers = [&](JV layers) {
    std::vector<std::string> parts;
    for (size_t i = 0; i < layers.length(); ++i) {
      JV l = layers[i];
      if (!l["visible"].truthy()) continue;
      std::string kind = Or(l["kind"], "image");
      std::string base = "\"kind\": " + Quote(kind) + ", \"pos\": " + pos(l["x"], l["y"]) + ", \"size\": " + sizeJ(l["w"], l["h"]);
      std::string item;
      if (kind == "text") {
        item = "{" + base + ", \"text\": " + Quote(Or(l["text"], "")) + ", \"color\": " + Quote(Or(l["color"], "#ffffff")) + ", \"tsize\": " + N(Round(OrNum(l["textSize"], 24))) + ", \"font\": " + font(l["font"], uiFont) + "}";
      } else if (kind == "button") {
        std::string idle = l["filePath"].truthy() ? disp(l["filePath"].str()) : "None";
        std::string hover = l["hoverImage"].truthy() ? disp(l["hoverImage"].str()) : idle;
        std::string label = l["text"].truthy() ? l["text"].str() : l["name"].truthy() ? l["name"].str() : TrU8("버튼");
        item = "{" + base + ", \"id\": \"custom\", \"label\": " + Quote(label) + ", \"idle\": " + idle + ", \"hover\": " + hover + ", \"font\": " + font(l["font"]) + ", \"action\": " + Quote(Or(l["action"], "start")) +
               ", \"arg\": " + Quote(Or(l["actionArg"], "")) + ", \"style\": {\"color\": " + Quote(Or(l["color"], "#cccccc")) + ", \"hover\": " + Quote(Or(l["hoverColor"], "#ffffff")) + ", \"size\": " + N(Round(OrNum(l["textSize"], 22))) +
               ", \"font\": " + uiFont + "}}";
      } else if (kind == "plugin") {
        item = l["pluginScreen"].truthy() ? "{" + base + ", \"screen\": " + l["pluginScreen"].q() + "}" : "";
      } else {
        item = l["filePath"].truthy() ? "{" + base + ", \"img\": " + disp(l["filePath"].str()) + "}" : "";
      }
      if (!item.empty()) parts.push_back(item);
    }
    return "[" + Join(parts, ", ") + "]";
  };

  auto pyStyle = [&](JV color, JV hover, JV sz, const std::string& f) {
    return "{\"color\": " + color.q() + ", \"hover\": " + hover.q() + ", \"size\": " + N(Round(OrNum(sz, 22))) + ", \"font\": " + f + "}";
  };

  auto pySlots = [&](JV s) -> std::string {
    if (!s.truthy()) return "None";
    int cols = s["layout"].is("grid4x3") ? 4 : 3;
    int rows = s["layout"].is("grid4x3") ? 3 : 2;
    double sw = Max(20, px(s["slotW"].num(), W));
    double sh = Max(20, px(s["slotH"].num(), H));
    auto rel = [&](JV b) { return "(" + N(Round(b["x"].num() * sw)) + ", " + N(Round(b["y"].num() * sh)) + ")"; };
    std::string count = s["layout"].is("list") ? N(Max(1, Round(s["listCount"].num()))) : N(cols * rows);
    std::string idle = s["idleImage"].truthy() ? disp(s["idleImage"].str()) : "None";
    std::string hover = s["hoverImage"].truthy() ? disp(s["hoverImage"].str()) : s["idleImage"].truthy() ? disp(s["idleImage"].str()) : "None";
    return "{\"layout\": " + s["layout"].q() + ", \"cols\": " + N(cols) + ", \"rows\": " + N(rows) + ", \"count\": " + count + ", \"slot_size\": (" + N(sw) + ", " + N(sh) + "), \"spacing\": " + N(Round(s["spacing"].num())) +
           ", \"idle\": " + idle + ", \"hover\": " + hover + ", \"thumb_pos\": " + rel(s["thumb"]) + ", \"thumb_size\": (" + N(Max(1, Round(Nullish(s["thumb"]["w"], 0.9) * sw))) + ", " +
           N(Max(1, Round(Nullish(s["thumb"]["h"], 0.6) * sh))) + "), \"time_pos\": " + rel(s["timeBox"]) + ", \"name_pos\": " + rel(s["nameBox"]) + ", \"text_color\": " + s["textColor"].q() +
           ", \"text_size\": " + N(Round(s["textSize"].num())) + ", \"show_name\": " + PyBool(s["showName"]) + "}";
  };

  // createDefaultUiLayout()
  Json defaultLayout;
  Json::Parse(R"({"textbox":{"x":0,"y":0.743,"w":1,"h":0.257},"namebox":{"x":0.16,"y":0.705},"dialogue":{"x":0.21,"y":0.81,"w":0.58},"choices":{"x":0.5,"y":0.42,"w":0.62}})", defaultLayout);
  Json defaultPanel;
  Json::Parse(R"({"x":0.12,"y":0.08,"w":0.76,"h":0.8})", defaultPanel);

  std::vector<std::string> entries;
  for (size_t pi = 0; pi < presets.length(); ++pi) {
    JV p = presets[pi];
    JV L = p["layout"].truthy() ? p["layout"] : JV(defaultLayout);
    JV t = p["title"];
    std::vector<std::string> menus;
    if (p["gameMenus"].isObj()) {
      for (const auto& kv : p["gameMenus"].json()->members()) {
        JV gm(kv.second);
        JV panel = gm["panel"].truthy() ? gm["panel"] : JV(defaultPanel);
        menus.push_back(
            "            " + Quote(kv.first) + ": {\n"
            "                \"bg\": " + disp(Or(gm["background"], "assets/gui/main_menu.jpg")) + ",\n"
            "                \"overlay\": " + (gm["useOverlay"].truthy() && gm["overlay"].truthy() ? disp(gm["overlay"].str()) : "None") + ",\n"
            "                \"show_title\": " + PyBool(gm["showTitle"]) + ",\n"
            "                \"title\": " + Quote(Or(gm["titleText"], "")) + ",\n"
            "                \"title_pos\": " + pos(gm["titlePos"]["x"], gm["titlePos"]["y"]) + ",\n"
            "                \"title_color\": " + Quote(Or(gm["titleColor"], "#99ccff")) + ",\n"
            "                \"title_size\": " + N(Round(OrNum(gm["titleSize"], 32))) + ",\n"
            "                \"title_font\": " + font(gm["titleFont"], uiFont) + ",\n"
            "                \"content_pos\": " + pos(gm["content"]["x"], gm["content"]["y"]) + ",\n"
            "                \"content_size\": (" + N(Max(40, px(Nullish(gm["content"]["w"], 0.7), W))) + ", " + N(Max(40, px(Nullish(gm["content"]["h"], 0.8), H))) + "),\n"
            "                \"buttons\": [" + pyButtons(gm["buttons"]) + "],\n"
            "                \"style\": " + pyStyle(gm["buttonStyle"]["color"], gm["buttonStyle"]["hoverColor"], gm["buttonStyle"]["size"], uiFont) + ",\n"
            "                \"layers\": " + pyLayers(gm["layers"]) + ",\n"
            "                \"mode\": " + Quote(Or(gm["historyMode"], "menu")) + ",\n"
            "                \"panel_pos\": " + pos(panel["x"], panel["y"]) + ",\n"
            "                \"panel_size\": " + sizeJ(panel["w"], panel["h"], 0.76, 0.8) + ",\n"
            "                \"panel_color\": " + Quote(Or(gm["panelColor"], "#000000b3")) + ",\n"
            "                \"panel_image\": " + (gm["panelImage"].truthy() ? disp(gm["panelImage"].str()) : "None") + ",\n"
            "                \"slots\": " + pySlots(gm["slots"]) + ",\n"
            "            },");
      }
    }
    std::vector<std::string> pluginLayerParts;
    if (p["pluginLayers"].isObj())
      for (const auto& kv : p["pluginLayers"].json()->members()) pluginLayerParts.push_back(Quote(kv.first) + ": " + pyLayers(JV(kv.second)));

    JV slots = p["slots"], text = p["text"];
    std::string titleText = t["titleText"].truthy() ? t["titleText"].str() : settings["gameTitle"].truthy() ? settings["gameTitle"].str() : project["name"].str();
    JV subtitleFont = t["subtitleFont"].truthy() ? t["subtitleFont"] : t["titleFont"];
    entries.push_back(
        "    " + p["id"].q() + ": {\n"
        "        \"name\": " + p["name"].q() + ",\n"
        "        \"textbox\": " + disp(Or(slots["textbox"], "gui/textbox.png")) + ",\n"
        "        \"namebox\": " + disp(Or(slots["namebox"], "gui/namebox.png")) + ",\n"
        "        \"choice_idle\": " + disp(Or(slots["choiceIdle"], "gui/button/choice_idle_background.png")) + ",\n"
        "        \"choice_hover\": " + disp(Or(slots["choiceHover"], "gui/button/choice_hover_background.png")) + ",\n"
        "        \"dialogue_color\": " + Quote(Or(text["dialogueColor"], "#ffffff")) + ",\n"
        "        \"name_color\": " + Quote(Or(text["nameColor"], "#99ccff")) + ",\n"
        "        \"choice_color\": " + Quote(Or(text["choiceColor"], "#cccccc")) + ",\n"
        "        \"choice_hover_color\": " + Quote(Or(text["choiceHoverColor"], "#ffffff")) + ",\n"
        "        \"dialogue_size\": " + N(Round(OrNum(text["dialogueSize"], 22))) + ",\n"
        "        \"name_size\": " + N(Round(OrNum(text["nameSize"], 30))) + ",\n"
        "        \"choice_size\": " + N(Round(OrNum(text["choiceSize"], 22))) + ",\n"
        "        \"show_quick_menu\": " + (!(text["showQuickMenu"].isBool() && !text["showQuickMenu"].truthy()) ? "True" : "False") + ",\n"
        "        \"textbox_pos\": " + pos(L["textbox"]["x"], L["textbox"]["y"]) + ",\n"
        "        \"textbox_size\": " + size(Nullish(L["textbox"]["w"], 1), Nullish(L["textbox"]["h"], 0.25)) + ",\n"
        "        \"namebox_pos\": " + pos(L["namebox"]["x"], L["namebox"]["y"]) + ",\n"
        "        \"dialogue_pos\": " + pos(L["dialogue"]["x"], L["dialogue"]["y"]) + ",\n"
        "        \"dialogue_width\": " + N(Max(40, px(Nullish(L["dialogue"]["w"], 0.58), W))) + ",\n"
        "        \"choice_pos\": " + pos(L["choices"]["x"], L["choices"]["y"]) + ",\n"
        "        \"choice_width\": " + N(Max(40, px(Nullish(L["choices"]["w"], 0.6), W))) + ",\n"
        "        \"layers\": " + pyLayers(p["layers"]) + ",\n"
        "        \"quick\": [" + pyButtons(p["quickButtons"]) + "],\n"
        "        \"quick_style\": " + pyStyle(p["quickStyle"]["color"], p["quickStyle"]["hoverColor"], p["quickStyle"]["size"], uiFont) + ",\n"
        "        \"title\": {\n"
        "            \"bg\": " + disp(Or(t["backgroundPath"], "gui/main_menu.jpg")) + ",\n"
        "            \"overlay\": " + (!(t["useOverlay"].isBool() && !t["useOverlay"].truthy()) && t["overlayPath"].truthy() ? disp(t["overlayPath"].str()) : "None") + ",\n"
        "            \"logo\": " + (t["logoImagePath"].truthy() ? disp(t["logoImagePath"].str()) : "None") + ",\n"
        "            \"logo_pos\": " + pos(t["logoBox"]["x"], t["logoBox"]["y"]) + ",\n"
        "            \"logo_size\": " + sizeJ(t["logoBox"]["w"], t["logoBox"]["h"], 0.3, 0.2) + ",\n"
        "            \"show_text\": " + (!(t["showTitleText"].isBool() && !t["showTitleText"].truthy()) ? "True" : "False") + ",\n"
        "            \"text\": " + Quote(titleText) + ",\n"
        "            \"text_pos\": " + pos(t["titlePos"]["x"], t["titlePos"]["y"]) + ",\n"
        "            \"text_color\": " + Quote(Or(t["titleColor"], "#ffffff")) + ",\n"
        "            \"text_size\": " + N(Round(OrNum(t["titleSize"], 52))) + ",\n"
        "            \"subtitle\": " + Quote(Or(t["subtitleText"], "")) + ",\n"
        "            \"subtitle_pos\": " + pos(t["subtitlePos"]["x"], t["subtitlePos"]["y"]) + ",\n"
        "            \"subtitle_size\": " + N(Round(OrNum(t["subtitleSize"], 22))) + ",\n"
        "            \"show_version\": " + (!(t["showVersion"].isBool() && !t["showVersion"].truthy()) ? "True" : "False") + ",\n"
        "            \"version_pos\": " + pos(t["versionPos"]["x"], t["versionPos"]["y"]) + ",\n"
        "            \"font\": " + font(t["titleFont"], titleFont) + ",\n"
        "            \"subtitle_font\": " + font(subtitleFont, titleFont) + ",\n"
        "            \"buttons\": [" + pyButtons(t["buttons"]) + "],\n"
        "            \"style\": " + pyStyle(t["menuTextColor"], t["menuHoverColor"], t["menuFontSize"], uiFont) + ",\n"
        "            \"layers\": " + pyLayers(t["layers"]) + ",\n"
        "        },\n"
        "        \"menus\": {\n" + Join(menus, "\n") + "\n"
        "        },\n"
        "        \"plugin_layers\": {" + Join(pluginLayerParts, ", ") + "},\n"
        "    },");
  }

  JV defaultPreset(FindById(presets, JV(Json::String(defaultPresetId))));
  if (defaultPreset.undef()) defaultPreset = presets[0];
  JV f = settings["fonts"];
  std::string joined = Join(entries, "\n");
  bool needsCjkFallback = !f["ui"].truthy() && !f["global"].truthy() && HasCjk(joined);
  JV menuBgm = !defaultPreset.undef() && defaultPreset["title"]["mainMenuBgmId"].truthy() ? JV(FindById(project["audio"], defaultPreset["title"]["mainMenuBgmId"])) : JV();

  const char* const* P = kGuiScreens;
  std::string out;
  out += P[0];
  out += Quote(defaultPresetId);
  out += P[1];
  out += !menuBgm.undef() ? "define config.main_menu_music = " + Quote(ToGameAssetPath(menuBgm["filePath"].s())) : "# define config.main_menu_music = None";
  out += P[2];
  if (needsCjkFallback)
    out +=
        "# 한글 등 CJK 문구가 있는데 UI 폰트를 지정하지 않았을 때, 한글이 없는 DejaVuSans 대신 SDK 한글 폰트를 씁니다.\n"
        "init -1 python:\n"
        "    if renpy.loadable(\"fonts/SourceHanSansLite.ttf\"):\n"
        "        for _rn_b in (False, True):\n"
        "            for _rn_i in (False, True):\n"
        "                config.font_replacement_map[\"DejaVuSans.ttf\", _rn_b, _rn_i] = (\"fonts/SourceHanSansLite.ttf\", _rn_b, _rn_i)\n";
  out += P[3];
  out += Quote(defaultPresetId);
  out += P[4];
  out += joined;
  out += P[5];
  out += kButtonActions[0];
  out += P[6];
  out += Quote(TrU8("페이지 {}"));
  out += P[7];
  out += Quote(TrU8("자동 저장"));
  out += P[8];
  out += Quote(TrU8("빠른 저장"));
  out += P[9];
  out += Quote(TrU8("빈 슬롯"));
  out += P[10];
  out += Quote(TrU8("기록이 없습니다."));
  out += P[11];
  out += Quote(TrU8("기록"));
  out += P[12];
  return out;
}
}  // namespace
