#include "PluginManifest.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

#include "Js.h"
#include "Utf.h"

namespace {

std::string TrimS(std::string_view s) {
  size_t a = 0;
  while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
  size_t b = s.size();
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
  return std::string(s.substr(a, b - a));
}

std::string LowerAscii(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool IsIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; }

struct ParsedArgs {
  std::vector<std::string> positional;
  std::unordered_map<std::string, std::string> kv;

  std::string get(const std::string& k, const std::string& fallback = "") const {
    auto it = kv.find(k);
    return it == kv.end() ? fallback : it->second;
  }
  bool has(const std::string& k) const { return kv.find(k) != kv.end(); }
};

// Parses `key="value" key2='value' "positional" bareword` arguments on a directive line.
ParsedArgs ParseDirectiveArgs(std::string_view rest) {
  ParsedArgs out;
  size_t i = 0;
  const size_t n = rest.size();
  auto skipWs = [&] {
    while (i < n && (rest[i] == ' ' || rest[i] == '\t' || rest[i] == '\r')) ++i;
  };
  auto readQuoted = [&](char q) -> std::string {
    std::string v;
    ++i;  // consume opening quote
    while (i < n && rest[i] != q) {
      if (rest[i] == '\\' && i + 1 < n) {
        char nxt = rest[++i];
        if (nxt == 'n') v.push_back('\n');
        else if (nxt == 't') v.push_back('\t');
        else v.push_back(nxt);
        ++i;
      } else {
        v.push_back(rest[i++]);
      }
    }
    if (i < n && rest[i] == q) ++i;
    return v;
  };
  auto readBare = [&]() -> std::string {
    size_t s = i;
    while (i < n && rest[i] != ' ' && rest[i] != '\t' && rest[i] != '\r') ++i;
    return std::string(rest.substr(s, i - s));
  };

  while (true) {
    skipWs();
    if (i >= n) break;
    if (rest[i] == '"' || rest[i] == '\'') {
      out.positional.push_back(readQuoted(rest[i]));
      continue;
    }
    // Look ahead for `key=`
    size_t s = i;
    while (i < n && IsIdentChar(rest[i])) ++i;
    if (i > s && i < n && rest[i] == '=') {
      std::string key = LowerAscii(std::string(rest.substr(s, i - s)));
      ++i;  // consume '='
      std::string val;
      if (i < n && (rest[i] == '"' || rest[i] == '\'')) val = readQuoted(rest[i]);
      else val = readBare();
      out.kv[key] = std::move(val);
    } else {
      i = s;
      out.positional.push_back(readBare());
    }
  }
  return out;
}

std::string SanitizeId(const std::string& raw, const std::string& fallback) {
  std::string out;
  for (char c : raw) {
    if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') out.push_back(c);
    else if (c == '-' || c == ' ') out.push_back('_');
  }
  return out.empty() ? fallback : out;
}

double ParseDoubleOr(const std::string& s, double fallback) {
  if (s.empty()) return fallback;
  char* end = nullptr;
  double v = std::strtod(s.c_str(), &end);
  if (!end || end == s.c_str() || !std::isfinite(v)) return fallback;
  return v;
}

bool ParseBoolOr(const std::string& s, bool fallback) {
  std::string l = LowerAscii(TrimS(s));
  if (l == "true" || l == "1" || l == "yes" || l == "on") return true;
  if (l == "false" || l == "0" || l == "no" || l == "off") return false;
  return fallback;
}

std::string PyQuoteString(const std::string& s) {
  std::string out = "\"";
  for (char c : s) {
    if (c == '\\') out += "\\\\";
    else if (c == '"') out += "\\\"";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') continue;
    else out.push_back(c);
  }
  out.push_back('"');
  return out;
}

std::string JsonToPlainString(const Json& v) {
  switch (v.type()) {
    case Json::Type::String: return v.asString();
    case Json::Type::Number: return FormatJsNumber(v.asNumber());
    case Json::Type::Bool: return v.asBool() ? "true" : "false";
    default: return "";
  }
}

Json& EnsureObj(Json& parent, std::string_view key) {
  Json* c = parent.find(key);
  if (c && c->isObject()) return *c;
  return parent.set(key, Json::Object());
}

Json& EnsureArr(Json& parent, std::string_view key) {
  Json* c = parent.find(key);
  if (c && c->isArray()) return *c;
  return parent.set(key, Json::Array());
}

Json* TargetLayersArray(Json& preset, const std::string& screen) {
  if (screen == "title") return &EnsureArr(EnsureObj(preset, "title"), "layers");
  if (screen == "say" || screen.empty()) return &EnsureArr(preset, "layers");
  if (screen.rfind("plugin:", 0) == 0 && screen.size() > 7) {
    return &EnsureArr(EnsureObj(preset, "pluginLayers"), screen.substr(7));
  }
  if (screen == "history" || screen == "save" || screen == "load" || screen == "preferences") {
    Json& gms = EnsureObj(preset, "gameMenus");
    Json* gm = gms.find(screen);
    if (gm && gm->isObject()) return &EnsureArr(*gm, "layers");
    return nullptr;
  }
  // Treat any bare screen name not matching built-in screens as a plugin screen id.
  return &EnsureArr(EnsureObj(preset, "pluginLayers"), screen);
}

int RemoveFromLayerArray(Json* arr, const std::string& pluginId) {
  if (!arr || !arr->isArray()) return 0;
  auto& items = arr->items();
  size_t before = items.size();
  items.erase(std::remove_if(items.begin(), items.end(),
                             [&](const Json& l) { return l["pluginId"].str() == pluginId && l["pluginAuto"].asBool(); }),
              items.end());
  return static_cast<int>(before - items.size());
}

}  // namespace

PluginManifest ParsePluginManifest(const std::string& code, const std::string& pluginId, const std::string& pluginName) {
  PluginManifest mf;
  std::string effPluginName = pluginName;

  size_t pos = 0;
  while (pos <= code.size()) {
    size_t nl = code.find('\n', pos);
    std::string_view rawLine = (nl == std::string::npos) ? std::string_view(code.data() + pos, code.size() - pos)
                                                         : std::string_view(code.data() + pos, nl - pos);
    pos = (nl == std::string::npos) ? code.size() + 1 : nl + 1;

    std::string line = TrimS(rawLine);
    if (line.empty() || line[0] != '#') continue;

    // Strip leading '#' and whitespace
    size_t p = 1;
    while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) ++p;
    if (p >= line.size() || line[p] != '@') continue;

    // Read directive tag (`@rennode-...`)
    size_t tagEnd = p;
    while (tagEnd < line.size() && line[tagEnd] != ' ' && line[tagEnd] != '\t') ++tagEnd;
    std::string tag = LowerAscii(line.substr(p, tagEnd - p));
    std::string_view rest(line.data() + tagEnd, line.size() - tagEnd);

    if (tag == "@rennode-plugin") {
      ParsedArgs a = ParseDirectiveArgs(rest);
      std::string nm = a.get("name", !a.positional.empty() ? a.positional[0] : "");
      if (!nm.empty()) {
        mf.pluginName = nm;
        if (effPluginName.empty()) effPluginName = nm;
      }
      if (a.has("desc")) mf.pluginDesc = a.get("desc");
      else if (a.has("description")) mf.pluginDesc = a.get("description");
      if (a.has("author")) mf.pluginAuthor = a.get("author");
    } else if (tag == "@rennode-node") {
      ParsedArgs a = ParseDirectiveArgs(rest);
      PluginNodeSpec ns;
      ns.pluginId = pluginId;
      ns.pluginName = !effPluginName.empty() ? effPluginName : mf.pluginName;
      ns.label = a.get("label", a.get("name", !a.positional.empty() ? a.positional[0] : ""));
      if (ns.label.empty()) ns.label = !ns.pluginName.empty() ? ns.pluginName : "플러그인 노드";
      std::string rawId = a.get("id");
      std::string fallbackId = "node_" + std::to_string(mf.nodes.size() + 1);
      ns.id = SanitizeId(rawId.empty() ? ns.label : rawId, fallbackId);
      // Ensure unique id within this plugin
      for (const auto& prev : mf.nodes) {
        if (prev.id == ns.id) ns.id = fallbackId;
      }
      ns.desc = a.get("desc", a.get("description", a.positional.size() >= 2 ? a.positional[1] : ""));
      ns.category = a.get("category", "플러그인 노드");
      std::string tone = LowerAscii(a.get("tone", "accent"));
      if (tone == "accent" || tone == "apricot" || tone == "sky" || tone == "rose" || tone == "neutral") ns.tone = tone;
      if (a.has("emit")) ns.emitLines.push_back(a.get("emit"));
      mf.nodes.push_back(std::move(ns));
    } else if (tag == "@rennode-field") {
      if (mf.nodes.empty()) continue;
      ParsedArgs a = ParseDirectiveArgs(rest);
      PluginNodeFieldSpec fs;
      fs.key = SanitizeId(a.get("key", !a.positional.empty() ? a.positional[0] : ""), "");
      if (fs.key.empty()) continue;
      fs.label = a.get("label", a.positional.size() >= 2 ? a.positional[1] : fs.key);
      std::string ft = LowerAscii(a.get("type", "text"));
      if (ft == "text" || ft == "number" || ft == "bool" || ft == "select" || ft == "code") fs.type = ft;
      fs.defaultValue = a.get("default", a.get("value", fs.type == "number" ? "0" : fs.type == "bool" ? "false" : ""));
      if (a.has("options")) {
        std::string opts = a.get("options");
        size_t s = 0;
        while (s <= opts.size()) {
          size_t c = opts.find(',', s);
          std::string item = TrimS(c == std::string::npos ? std::string_view(opts).substr(s) : std::string_view(opts).substr(s, c - s));
          if (!item.empty()) fs.options.push_back(std::move(item));
          if (c == std::string::npos) break;
          s = c + 1;
        }
        if (fs.defaultValue.empty() && !fs.options.empty()) fs.defaultValue = fs.options[0];
      }
      mf.nodes.back().fields.push_back(std::move(fs));
    } else if (tag == "@rennode-emit") {
      if (mf.nodes.empty()) continue;
      std::string tmpl = TrimS(rest);
      if (!tmpl.empty()) mf.nodes.back().emitLines.push_back(std::move(tmpl));
    } else if (tag == "@rennode-gui-screen") {
      ParsedArgs a = ParseDirectiveArgs(rest);
      PluginGuiScreenSpec gs;
      gs.pluginId = pluginId;
      gs.pluginName = !effPluginName.empty() ? effPluginName : mf.pluginName;
      gs.name = SanitizeId(a.get("name", a.get("screen", !a.positional.empty() ? a.positional[0] : "")), "");
      if (gs.name.empty()) continue;
      gs.label = a.get("label", a.positional.size() >= 2 ? a.positional[1] : "");
      mf.guiScreens.push_back(std::move(gs));
    } else if (tag == "@rennode-gui-layer") {
      ParsedArgs a = ParseDirectiveArgs(rest);
      PluginGuiLayerSpec gl;
      gl.pluginId = pluginId;
      gl.pluginName = !effPluginName.empty() ? effPluginName : mf.pluginName;
      gl.screen = a.get("screen", "say");
      gl.pluginScreen = SanitizeId(a.get("plugin_screen", a.get("pluginscreen", a.get("use", ""))), "");
      gl.name = a.get("name", a.get("label", !a.positional.empty() ? a.positional[0] : (!gl.pluginScreen.empty() ? gl.pluginScreen : "플러그인 레이어")));
      std::string kind = LowerAscii(a.get("kind", !gl.pluginScreen.empty() ? "plugin" : (a.has("action") ? "button" : "text")));
      if (kind == "plugin" || kind == "text" || kind == "button" || kind == "image") gl.kind = kind;
      gl.x = std::clamp(ParseDoubleOr(a.get("x"), 0.05), 0.0, 1.0);
      gl.y = std::clamp(ParseDoubleOr(a.get("y"), 0.05), 0.0, 1.0);
      gl.w = std::clamp(ParseDoubleOr(a.get("w"), 0.24), 0.02, 1.0);
      gl.h = std::clamp(ParseDoubleOr(a.get("h"), 0.12), 0.02, 1.0);
      gl.visible = ParseBoolOr(a.get("visible"), true);
      gl.text = a.get("text", gl.name);
      gl.color = a.get("color", "#ffffff");
      gl.hoverColor = a.get("hover_color", a.get("hovercolor", "#ffffff"));
      gl.textSize = std::clamp(ParseDoubleOr(a.get("text_size", a.get("textsize", "")), 22.0), 8.0, 120.0);
      gl.action = a.get("action", "show_screen");
      gl.actionArg = a.get("action_arg", a.get("actionarg", gl.pluginScreen));
      mf.guiLayers.push_back(std::move(gl));
    }
  }

  // Backfill pluginName on specs if @rennode-plugin appeared later or pluginName was set
  if (!effPluginName.empty()) {
    for (auto& n : mf.nodes)
      if (n.pluginName.empty()) n.pluginName = effPluginName;
    for (auto& s : mf.guiScreens)
      if (s.pluginName.empty()) s.pluginName = effPluginName;
    for (auto& l : mf.guiLayers)
      if (l.pluginName.empty()) l.pluginName = effPluginName;
  }
  return mf;
}

std::vector<PluginNodeSpec> CollectPluginNodes(const Json& project) {
  std::vector<PluginNodeSpec> out;
  for (const Json& pl : project["plugins"].items()) {
    if (!pl["enabled"].asBool()) continue;
    PluginManifest mf = ParsePluginManifest(pl["code"].str(), pl["id"].str(), pl["name"].str());
    for (auto& n : mf.nodes) out.push_back(std::move(n));
  }
  return out;
}

bool FindPluginNodeSpec(const Json& project, const std::string& pluginId, const std::string& nodeId,
                        PluginNodeSpec& out, bool enabledOnly) {
  for (const Json& pl : project["plugins"].items()) {
    if (enabledOnly && !pl["enabled"].asBool()) continue;
    if (!pluginId.empty() && pl["id"].str() != pluginId) continue;
    PluginManifest mf = ParsePluginManifest(pl["code"].str(), pl["id"].str(), pl["name"].str());
    for (const auto& n : mf.nodes) {
      if (n.id == nodeId) {
        out = n;
        return true;
      }
    }
  }
  return false;
}

std::vector<std::string> FormatPluginNodeEmitLines(const PluginNodeSpec& spec, const Json& nodeData) {
  std::vector<std::string> out;
  if (spec.emitLines.empty()) {
    out.push_back("# [플러그인 노드] " + spec.label);
    out.push_back("pass");
    return out;
  }

  const Json* fieldsObj = nodeData.find("fields");
  auto resolveField = [&](const std::string& key, const std::string& mode) -> std::string {
    const PluginNodeFieldSpec* fspec = nullptr;
    for (const auto& f : spec.fields)
      if (f.key == key) {
        fspec = &f;
        break;
      }
    std::string raw;
    bool hasVal = false;
    if (fieldsObj && fieldsObj->isObject()) {
      if (const Json* fv = fieldsObj->find(key)) {
        raw = JsonToPlainString(*fv);
        hasVal = true;
      }
    }
    if (!hasVal && fspec) raw = fspec->defaultValue;

    if (mode == "raw") return raw;
    if (mode == "str") return PyQuoteString(raw);

    std::string ftype = fspec ? fspec->type : "text";
    if (ftype == "number") {
      double v = ParseDoubleOr(raw, 0.0);
      return FormatJsNumber(v);
    }
    if (ftype == "bool") {
      return ParseBoolOr(raw, false) ? "True" : "False";
    }
    if (ftype == "code") {
      return raw.empty() ? "None" : raw;
    }
    return PyQuoteString(raw);
  };

  for (const std::string& tmpl : spec.emitLines) {
    std::string line;
    line.reserve(tmpl.size() + 32);
    for (size_t i = 0; i < tmpl.size();) {
      if (tmpl[i] == '{') {
        size_t close = tmpl.find('}', i + 1);
        if (close != std::string::npos) {
          std::string token = tmpl.substr(i + 1, close - i - 1);
          std::string key = token, mode;
          size_t colon = token.find(':');
          if (colon != std::string::npos) {
            key = token.substr(0, colon);
            mode = LowerAscii(token.substr(colon + 1));
          }
          bool known = false;
          for (const auto& f : spec.fields)
            if (f.key == key) known = true;
          if (!known && fieldsObj && fieldsObj->isObject() && fieldsObj->find(key) != nullptr) known = true;
          if (known) {
            line += resolveField(key, mode);
            i = close + 1;
            continue;
          }
        }
      }
      line.push_back(tmpl[i++]);
    }
    out.push_back(std::move(line));
  }
  return out;
}

std::string MakePluginPaletteType(const std::string& pluginId, const std::string& nodeId) {
  return "plugin:" + pluginId + ":" + nodeId;
}

bool ParsePluginPaletteType(const std::string& paletteType, std::string& pluginIdOut, std::string& nodeIdOut) {
  if (paletteType.rfind("plugin:", 0) != 0) return false;
  size_t sep = paletteType.find(':', 7);
  if (sep == std::string::npos || sep == 7 || sep + 1 >= paletteType.size()) return false;
  pluginIdOut = paletteType.substr(7, sep - 7);
  nodeIdOut = paletteType.substr(sep + 1);
  return true;
}

Json CreateDefaultPluginNodeData(const PluginNodeSpec& spec) {
  Json d = Json::Object();
  d.set("pluginId", Json::String(spec.pluginId));
  d.set("pluginNodeId", Json::String(spec.id));
  d.set("pluginName", Json::String(spec.pluginName));
  d.set("label", Json::String(spec.label));
  d.set("tone", Json::String(spec.tone));
  Json fields = Json::Object();
  for (const auto& f : spec.fields) {
    if (f.type == "number") fields.set(f.key, Json::Number(ParseDoubleOr(f.defaultValue, 0.0)));
    else if (f.type == "bool") fields.set(f.key, Json::Bool(ParseBoolOr(f.defaultValue, false)));
    else fields.set(f.key, Json::String(f.defaultValue));
  }
  d.set("fields", std::move(fields));
  return d;
}

int SyncPluginGuiLayers(Json& project, const Json& plugin) {
  if (!plugin["enabled"].asBool()) return 0;
  std::string pid = plugin["id"].str();
  if (pid.empty()) return 0;
  PluginManifest mf = ParsePluginManifest(plugin["code"].str(), pid, plugin["name"].str());
  if (mf.guiLayers.empty()) return 0;

  Json* presets = project.find("uiPresets");
  if (!presets || !presets->isArray()) return 0;

  int added = 0;
  for (Json& preset : presets->items()) {
    for (size_t i = 0; i < mf.guiLayers.size(); ++i) {
      const PluginGuiLayerSpec& gl = mf.guiLayers[i];
      Json* layers = TargetLayersArray(preset, gl.screen);
      if (!layers) continue;
      std::string layerId = "plg_" + pid + "_" + std::to_string(i);
      bool exists = false;
      for (const Json& existing : layers->items()) {
        if (existing["id"].str() == layerId) {
          exists = true;
          break;
        }
      }
      if (exists) continue;

      Json l = Json::Object();
      l.set("id", Json::String(layerId));
      l.set("name", Json::String(gl.name));
      l.set("kind", Json::String(gl.kind));
      l.set("x", Json::Number(gl.x));
      l.set("y", Json::Number(gl.y));
      l.set("w", Json::Number(gl.w));
      l.set("h", Json::Number(gl.h));
      l.set("visible", Json::Bool(gl.visible));
      l.set("pluginId", Json::String(pid));
      l.set("pluginAuto", Json::Bool(true));
      if (gl.kind == "plugin") {
        l.set("pluginScreen", Json::String(gl.pluginScreen));
      } else if (gl.kind == "text") {
        l.set("text", Json::String(gl.text));
        l.set("color", Json::String(gl.color));
        l.set("textSize", Json::Number(gl.textSize));
      } else if (gl.kind == "button") {
        l.set("text", Json::String(gl.text));
        l.set("color", Json::String(gl.color));
        l.set("hoverColor", Json::String(gl.hoverColor));
        l.set("textSize", Json::Number(gl.textSize));
        l.set("action", Json::String(gl.action));
        l.set("actionArg", Json::String(gl.actionArg));
      }
      layers->push(std::move(l));
      ++added;
    }
  }
  return added;
}

int SyncAllPluginGuiLayers(Json& project) {
  int total = 0;
  const Json* plugins = project.find("plugins");
  if (!plugins || !plugins->isArray()) return 0;
  // Copy plugin array so mutating uiPresets cannot invalidate references.
  Json copy = *plugins;
  for (const Json& pl : copy.items()) total += SyncPluginGuiLayers(project, pl);
  return total;
}

int RemovePluginGuiLayers(Json& project, const std::string& pluginId) {
  if (pluginId.empty()) return 0;
  Json* presets = project.find("uiPresets");
  if (!presets || !presets->isArray()) return 0;
  int removed = 0;
  for (Json& preset : presets->items()) {
    removed += RemoveFromLayerArray(preset.find("layers"), pluginId);
    if (Json* title = preset.find("title"); title && title->isObject()) {
      removed += RemoveFromLayerArray(title->find("layers"), pluginId);
    }
    if (Json* gms = preset.find("gameMenus"); gms && gms->isObject()) {
      for (auto& kv : gms->members()) {
        if (kv.second.isObject()) removed += RemoveFromLayerArray(kv.second.find("layers"), pluginId);
      }
    }
    if (Json* pls = preset.find("pluginLayers"); pls && pls->isObject()) {
      for (auto& kv : pls->members()) {
        removed += RemoveFromLayerArray(&kv.second, pluginId);
      }
    }
  }
  return removed;
}

std::wstring SamplePluginTemplateText() {
  return Widen(
      "# @rennode-plugin \"테스트 팝업 플러그인\" desc=\"GUI 버튼 또는 노드 실행 시 테스트 팝업을 표시합니다\"\n"
      "# @rennode-node id=\"test_popup\" label=\"테스트 플러그인 팝업\" desc=\"테스트용 팝업 화면 표시\" tone=\"accent\"\n"
      "# @rennode-field key=\"message\" label=\"표시 문구\" type=\"text\" default=\"테스트용 플러그인입니다\"\n"
      "# @rennode-emit call screen rn_test_plugin_popup(message={message}, called=True)\n"
      "# @rennode-gui-screen name=\"rn_test_plugin_popup\" label=\"테스트 팝업 화면\"\n"
      "# @rennode-gui-layer screen=\"say\" name=\"테스트 팝업 버튼\" kind=\"button\" text=\"테스트 팝업\" action=\"show_screen\" action_arg=\"rn_test_plugin_popup\" x=\"0.82\" y=\"0.04\" w=\"0.14\" h=\"0.06\" color=\"#E5E7EB\" hover_color=\"#87C8A7\" text_size=\"22\"\n"
      "\n"
      "screen rn_test_plugin_popup(message=\"테스트용 플러그인입니다\", called=False):\n"
      "    modal True\n"
      "    zorder 200\n"
      "\n"
      "    add Solid(\"#00000088\")\n"
      "\n"
      "    frame:\n"
      "        align (0.5, 0.5)\n"
      "        xsize 520\n"
      "        padding (32, 28)\n"
      "        background \"#151922F2\"\n"
      "\n"
      "        vbox:\n"
      "            spacing 22\n"
      "            xalign 0.5\n"
      "\n"
      "            text message:\n"
      "                xalign 0.5\n"
      "                size 26\n"
      "                color \"#F3F4F6\"\n"
      "\n"
      "            textbutton \"닫기\":\n"
      "                xalign 0.5\n"
      "                padding (28, 10)\n"
      "                background \"#87C8A7\"\n"
      "                hover_background \"#9ED7BA\"\n"
      "                text_color \"#090C10\"\n"
      "                text_size 20\n"
      "                action (Return() if called else Hide(\"rn_test_plugin_popup\"))\n");
}
