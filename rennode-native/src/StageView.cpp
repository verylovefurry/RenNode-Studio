#include "StageView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "AnimatedImages.h"
#include "App.h"
#include "GameScreens.h"
#include "Icons.h"
#include "Js.h"
#include "PluginManifest.h"
#include "PluginScreenRenderer.h"
#include "Theme.h"
#include "Utf.h"

namespace {

constexpr float kBarH = 34.0f;

std::wstring W(const std::string& s) { return Widen(s); }
std::string N(const std::wstring& s) { return Narrow(s); }

struct PosPreset {
  const char* id;
  const char* label;
  double xalign;
  double yalign;
};

const PosPreset kPosPresets[] = {
    {"left1", "좌측1", 0.10, 1.0},  {"left2", "좌측2", 0.24, 1.0},  {"left3", "좌측3", 0.37, 1.0},
    {"center", "중앙", 0.50, 1.0},  {"right1", "우측1", 0.63, 1.0}, {"right2", "우측2", 0.76, 1.0},
    {"right3", "우측3", 0.90, 1.0},
};

bool LookupPreset(const std::string& id, double& x, double& y) {
  for (const auto& p : kPosPresets) {
    if (id == p.id) {
      x = p.xalign;
      y = p.yalign;
      return true;
    }
  }
  return false;
}

bool LookupRawAt(const std::string& raw, double& x, double& y) {
  static const std::pair<const char*, std::pair<double, double>> kRaw[] = {
      {"left", {0.0, 1.0}},          {"right", {1.0, 1.0}},          {"center", {0.5, 1.0}},
      {"truecenter", {0.5, 0.5}},    {"topleft", {0.0, 0.0}},        {"top", {0.5, 0.0}},
      {"topright", {1.0, 0.0}},      {"offscreenleft", {-0.3, 1.0}}, {"offscreenright", {1.3, 1.0}},
  };
  size_t a = raw.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return false;
  size_t b = raw.find_last_not_of(" \t\r\n");
  std::string t = raw.substr(a, b - a + 1);
  for (const auto& kv : kRaw) {
    if (t == kv.first) {
      x = kv.second.first;
      y = kv.second.second;
      return true;
    }
  }
  return false;
}

double NumOr(const Json& j, double fallback) {
  if (j.isNumber()) return j.asNumber();
  return fallback;
}

bool BoolVal(const Json& j) {
  switch (j.type()) {
    case Json::Type::Bool: return j.asBool();
    case Json::Type::Number: return j.asNumber() != 0.0;
    case Json::Type::String: return !j.asString().empty() && j.asString() != "false" && j.asString() != "0";
    default: return false;
  }
}

std::string JsonToString(const Json& j) {
  switch (j.type()) {
    case Json::Type::String: return j.asString();
    case Json::Type::Bool: return j.asBool() ? "true" : "false";
    case Json::Type::Number: return NumStr(j.asNumber());
    default: return "";
  }
}

double JsonToNumber(const Json& j) {
  if (j.isNumber()) return j.asNumber();
  if (j.type() == Json::Type::Bool) return j.asBool() ? 1.0 : 0.0;
  if (j.isString()) {
    char* end = nullptr;
    double v = strtod(j.asString().c_str(), &end);
    if (end && end != j.asString().c_str()) return v;
  }
  return 0.0;
}

bool EvalCondition(const Json& cond, const std::map<std::string, Json>& vars) {
  if (!cond.isObject()) return false;
  if (const Json* expr = cond.find("expression"); expr && expr->isString()) {
    std::string e = expr->asString();
    size_t a = e.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return true;
    size_t b = e.find_last_not_of(" \t\r\n");
    return e.substr(a, b - a + 1) != "False";
  }
  std::string varName = cond["variable"].str();
  std::string vt = cond["valueType"].str();
  std::string op = cond["operator"].str();
  Json actual = vt == "boolean" ? Json::Bool(false) : vt == "number" ? Json::Number(0) : Json::String("");
  auto it = vars.find(varName);
  if (it != vars.end()) actual = it->second;
  const Json& expected = cond["value"];
  if (op == "==") {
    if (actual.type() == expected.type()) {
      if (actual.type() == Json::Type::Bool) return actual.asBool() == expected.asBool();
      if (actual.isNumber()) return actual.asNumber() == expected.asNumber();
      if (actual.isString()) return actual.asString() == expected.asString();
    }
    return JsonToString(actual) == JsonToString(expected);
  }
  if (op == "!=") {
    if (actual.type() == expected.type()) {
      if (actual.type() == Json::Type::Bool) return actual.asBool() != expected.asBool();
      if (actual.isNumber()) return actual.asNumber() != expected.asNumber();
      if (actual.isString()) return actual.asString() != expected.asString();
    }
    return JsonToString(actual) != JsonToString(expected);
  }
  double a = JsonToNumber(actual), b = JsonToNumber(expected);
  if (op == ">") return a > b;
  if (op == ">=") return a >= b;
  if (op == "<") return a < b;
  if (op == "<=") return a <= b;
  return false;
}

// Ren'Py raw string display unescaping (\n -> newline, [[ -> [, {{ -> {).
std::string RenpyTextForDisplay(const std::string& body) {
  std::string out;
  out.reserve(body.size());
  for (size_t i = 0; i < body.size(); ++i) {
    if (body[i] == '\\' && i + 1 < body.size()) {
      char c = body[++i];
      out.push_back(c == 'n' ? '\n' : c);
    } else if (body[i] == '[' && i + 1 < body.size() && body[i + 1] == '[') {
      out.push_back('[');
      ++i;
    } else if (body[i] == '{' && i + 1 < body.size() && body[i + 1] == '{') {
      out.push_back('{');
      ++i;
    } else {
      out.push_back(body[i]);
    }
  }
  return out;
}

struct ParsedDialogue {
  std::wstring plain;
  std::vector<RichSpan> spans;
};

ParsedDialogue ParseRichDialogue(const std::string& rawInput, bool rawText, const std::map<std::string, Json>& vars, size_t maxVisibleChars) {
  std::string s = rawText ? RenpyTextForDisplay(rawInput) : rawInput;
  // Normalize CRLF -> LF, [r] -> \n, [l] -> {w}
  std::string norm;
  norm.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\r' && i + 1 < s.size() && s[i + 1] == '\n') continue;
    if (i + 2 < s.size() && s[i] == '[' && s[i + 2] == ']') {
      if (s[i + 1] == 'r') {
        norm.push_back('\n');
        i += 2;
        continue;
      }
      if (s[i + 1] == 'l') {
        norm += "{w}";
        i += 2;
        continue;
      }
    }
    norm.push_back(s[i]);
  }
  // Interpolate [varName]
  std::string interp;
  interp.reserve(norm.size());
  for (size_t i = 0; i < norm.size();) {
    if (norm[i] == '[') {
      size_t close = norm.find(']', i + 1);
      if (close != std::string::npos) {
        std::string name = norm.substr(i + 1, close - i - 1);
        size_t a = name.find_first_not_of(" \t");
        size_t b = name.find_last_not_of(" \t");
        if (a != std::string::npos) {
          std::string key = name.substr(a, b - a + 1);
          auto it = vars.find(key);
          if (it != vars.end()) {
            interp += JsonToString(it->second);
            i = close + 1;
            continue;
          }
        }
      }
    }
    interp.push_back(norm[i++]);
  }

  std::wstring ws = W(interp);
  ParsedDialogue out;
  bool bold = false, italic = false, underline = false, strike = false;
  uint32_t color = 0;
  float sizeDelta = 0.0f;
  float alpha = 1.0f;

  auto appendChunk = [&](const std::wstring& chunk) {
    if (chunk.empty()) return;
    if (out.plain.size() >= maxVisibleChars) return;
    size_t take = std::min(chunk.size(), maxVisibleChars - out.plain.size());
    UINT32 start = static_cast<UINT32>(out.plain.size());
    out.plain.append(chunk.data(), take);
    if (bold || italic || underline || strike || color != 0 || std::fabs(sizeDelta) > 0.01f || alpha < 0.999f) {
      RichSpan sp;
      sp.start = start;
      sp.length = static_cast<UINT32>(take);
      sp.bold = bold;
      sp.italic = italic;
      sp.underline = underline;
      sp.strike = strike;
      sp.color = color;
      sp.sizeDelta = sizeDelta;
      sp.alpha = alpha;
      out.spans.push_back(sp);
    }
  };

  size_t pos = 0;
  while (pos < ws.size()) {
    size_t open = ws.find(L'{', pos);
    if (open == std::wstring::npos) {
      appendChunk(ws.substr(pos));
      break;
    }
    if (open > pos) appendChunk(ws.substr(pos, open - pos));
    size_t close = ws.find(L'}', open + 1);
    if (close == std::wstring::npos) {
      appendChunk(ws.substr(open));
      break;
    }
    std::string inner = N(ws.substr(open + 1, close - open - 1));
    size_t a = inner.find_first_not_of(" \t");
    size_t b = inner.find_last_not_of(" \t");
    if (a != std::string::npos) inner = inner.substr(a, b - a + 1);
    if (inner == "b") bold = true;
    else if (inner == "/b") bold = false;
    else if (inner == "i") italic = true;
    else if (inner == "/i") italic = false;
    else if (inner == "u") underline = true;
    else if (inner == "/u") underline = false;
    else if (inner == "s") strike = true;
    else if (inner == "/s") strike = false;
    else if (inner.rfind("color=", 0) == 0) color = CssColor(inner.substr(6), 0);
    else if (inner == "/color") color = 0;
    else if (inner.rfind("size=", 0) == 0) sizeDelta = static_cast<float>(strtod(inner.substr(5).c_str(), nullptr));
    else if (inner == "/size") sizeDelta = 0.0f;
    else if (inner.rfind("alpha=", 0) == 0) alpha = std::clamp(static_cast<float>(strtod(inner.substr(6).c_str(), nullptr)), 0.0f, 1.0f);
    else if (inner == "/alpha") alpha = 1.0f;
    else if (inner == "p" || inner.rfind("vspace=", 0) == 0) appendChunk(L"\n");
    // {w}, {w=...}, {nw}, {fast}, {cps=...}, {clear} consume silently in visual text
    pos = close + 1;
  }
  return out;
}

const Json* FindNodeById(const Json& project, const std::string& id) {
  if (id.empty()) return nullptr;
  for (const Json& n : project["nodes"].items())
    if (n["id"].str() == id) return &n;
  return nullptr;
}

Json* FindNodeMut(Json& project, const std::string& id) {
  if (id.empty()) return nullptr;
  if (Json* ns = project.find("nodes"); ns && ns->isArray()) {
    for (Json& n : ns->items())
      if (n["id"].str() == id) return &n;
  }
  return nullptr;
}

const Json* FindPresetById(const Json& project, const std::string& id) {
  const Json& list = project["uiPresets"];
  if (!list.isArray() || list.items().empty()) return nullptr;
  for (const Json& p : list.items())
    if (p["id"].str() == id) return &p;
  return &list.items()[0];
}

const Json* FindCharById(const Json& project, const std::string& id) {
  if (id.empty()) return nullptr;
  for (const Json& c : project["characters"].items())
    if (c["id"].str() == id) return &c;
  return nullptr;
}

const Json* FindBgById(const Json& project, const std::string& id) {
  if (id.empty()) return nullptr;
  for (const Json& b : project["backgrounds"].items())
    if (b["id"].str() == id) return &b;
  return nullptr;
}

const Json* FindAudioById(const Json& project, const std::string& id) {
  if (id.empty()) return nullptr;
  for (const Json& a : project["audio"].items())
    if (a["id"].str() == id) return &a;
  return nullptr;
}

const Json* FindVideoById(const Json& project, const std::string& id) {
  if (id.empty()) return nullptr;
  for (const Json& v : project["videos"].items())
    if (v["id"].str() == id) return &v;
  return nullptr;
}

std::string NextTargetOf(const Json& project, const std::string& sourceId, const std::string& handle = "") {
  for (const Json& e : project["edges"].items()) {
    if (e["source"].str() != sourceId) continue;
    if (!handle.empty()) {
      if (e["sourceHandle"].str() == handle) return e["target"].str();
    } else {
      return e["target"].str();
    }
  }
  return "";
}

void DrawButtonPill(Gfx& g, const RectF& r, const std::wstring& label, Glyph glyph, bool primary, bool apricot, bool hover, bool iconOnly) {
  uint32_t bg = primary ? (hover ? theme::accentHi : theme::accent)
                : apricot ? (hover ? 0xFFF2BC94 : theme::accent2)
                          : (hover ? theme::paper4 : theme::paper3);
  uint32_t fg = (primary || apricot) ? theme::accentInk : (hover ? theme::ink : theme::ink2);
  uint32_t bd = (primary || apricot) ? bg : (hover ? theme::ruleStrong : theme::rule);
  g.fillRound(r, primary ? r.h / 2 : 6.0f, bg);
  if (!primary && !apricot) g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, 6.0f, bd);
  if (iconOnly) {
    DrawGlyph(g, glyph, r.x + r.w / 2, r.y + r.h / 2, 13, fg);
  } else {
    float tw = g.measure(label, {12.0f, primary ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM});
    float sx = r.x + (r.w - (tw + 16)) / 2;
    DrawGlyph(g, glyph, sx + 6, r.y + r.h / 2, 12, fg);
    g.text(label, {sx + 16, r.y, tw + 4, r.h}, {12.0f, primary ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM}, fg);
  }
}

}  // namespace

// ---------------------------------------------------------------------------------------------------
// Lifecycle

void StageView::projectChanged() {
  stopMedia();
  mode_ = Mode::Stage;
  expanded_ = false;
  hasPlay_ = false;
  lastSelId_.clear();
  draggingChar_ = false;
  resizingChar_ = false;
  hoveredChoice_ = -1;
  hoveredTitleAction_.clear();
  if (h_.editor && h_.editor->active() && h_.editor->key() == "stage:input") h_.editor->end();
}

void StageView::stopMedia() {
  video_.stop();
  activeVideoPath_.clear();
  if (h_.audio) h_.audio->stopPlaytest();
}

void StageView::setExpanded(bool on) {
  expanded_ = on;
  volPopupOpen_ = false;
  draggingVol_ = false;
  if (h_.invalidate) h_.invalidate();
}

void StageView::replayAnim() {
  animReplaySec_ = AnimNowSec();
  if (h_.invalidate) h_.invalidate();
}

bool StageView::needsUiTick() const {
  if (!h_.doc || !h_.doc->isOpen()) return false;
  double now = AnimNowSec();
  if (video_.isPlaying()) return true;
  if (mode_ == Mode::Play && hasPlay_) {
    if (!play_.showingTitle && !play_.hasChoices && play_.ended.empty() && !play_.hasInput && play_.videoPath.empty()) {
      if (visibleChars_ < totalChars_) return true;
      return true;  // pulsing advance indicator
    }
    if (!play_.stageShake.empty() && (now - play_.shakeStartSec) < 0.45) return true;
    if (play_.stageFlash && (now - play_.flashStartSec) < 0.45) return true;
    if (play_.bgTransition != "none" && !play_.bgTransition.empty() && (now - play_.bgStartSec) < 0.75) return true;
    for (const auto& kv : play_.chars) {
      if (!kv.second.animType.empty()) {
        double dur = std::max(0.15, kv.second.animDuration * 2.0) * std::max(1, kv.second.animRepeat);
        if ((now - kv.second.animStartSec) < dur + 0.1) return true;
      }
    }
  } else {
    // Stage edit mode: animate BG transition or character animation when recently triggered
    if ((now - animReplaySec_) < 2.5) return true;
  }
  return false;
}

// ---------------------------------------------------------------------------------------------------
// Audio helpers

void StageView::playBgmId(const std::string& audioId, float volume, bool loop) {
  if (!h_.audio || !h_.doc || audioId.empty()) return;
  const Json* a = FindAudioById(h_.doc->json(), audioId);
  if (!a || a->find("filePath") == nullptr) return;
  h_.audio->playBgm(h_.doc->assetPath((*a)["filePath"].str()), volume, loop);
}

void StageView::playSfxId(const std::string& audioId, float volume) {
  if (!h_.audio || !h_.doc || audioId.empty()) return;
  const Json* a = FindAudioById(h_.doc->json(), audioId);
  if (!a || a->find("filePath") == nullptr) return;
  h_.audio->playSfx(h_.doc->assetPath((*a)["filePath"].str()), volume);
}

void StageView::playVoiceId(const std::string& audioId, float volume) {
  if (!h_.audio || !h_.doc || audioId.empty()) return;
  const Json* a = FindAudioById(h_.doc->json(), audioId);
  if (!a || a->find("filePath") == nullptr) return;
  h_.audio->playVoice(h_.doc->assetPath((*a)["filePath"].str()), volume);
}

void StageView::playTypingTick(const std::string& speakerId) {
  if (!h_.audio || !h_.doc) return;
  const Json& p = h_.doc->json();
  std::string audioId;
  if (const Json* ch = FindCharById(p, speakerId)) audioId = (*ch)["defaultTypingSfxId"].str();
  if (audioId.empty()) audioId = p["settings"]["defaultTypingSfxId"].str();
  if (audioId.empty()) return;
  float vol = static_cast<float>(NumOr(p["settings"]["typingSfxVolume"], 0.35));
  playSfxId(audioId, vol);
}

// ---------------------------------------------------------------------------------------------------
// Stage snapshot & Playtest simulation

StageView::SimState StageView::makeFreshSimBase() const {
  SimState st;
  if (!h_.doc || !h_.doc->isOpen()) return st;
  const Json& p = h_.doc->json();
  for (const Json& v : p["variables"].items()) {
    std::string nm = v["name"].str();
    if (!nm.empty()) st.vars[nm] = v["defaultValue"];
  }
  st.bgColor = "#0f172a";
  st.uiPresetId = p["settings"]["activeUiPresetId"].str();
  if (st.uiPresetId.empty() && p["uiPresets"].size()) st.uiPresetId = p["uiPresets"][0]["id"].str();
  return st;
}

StageView::SimState StageView::buildStageSnapshot(const std::string& selectedNodeId) const {
  SimState st = makeFreshSimBase();
  if (!h_.doc || !h_.doc->isOpen()) return st;
  const Json& p = h_.doc->json();
  st.bgId = p["backgrounds"].size() ? p["backgrounds"][0]["id"].str() : "";
  st.bgColor = "#111827";
  st.dialogueText = N(tx("노드를 선택하면 실제 Ren'Py GUI 이미지로 화면을 미리 볼 수 있습니다."));
  st.currentNodeId = selectedNodeId;
  if (selectedNodeId.empty()) return st;

  const Json* selNode = FindNodeById(p, selectedNodeId);
  if (!selNode || (*selNode)["type"].str() == "memo") return st;

  std::map<std::string, std::string> inEdge;
  for (const Json& e : p["edges"].items()) {
    std::string tgt = e["target"].str();
    if (!tgt.empty() && !inEdge.count(tgt)) inEdge[tgt] = e["source"].str();
  }
  std::vector<std::string> chain;
  std::set<std::string> seen;
  std::string cur = selectedNodeId;
  while (!cur.empty() && !seen.count(cur) && chain.size() < 300) {
    seen.insert(cur);
    chain.push_back(cur);
    auto it = inEdge.find(cur);
    cur = (it != inEdge.end()) ? it->second : "";
  }
  std::reverse(chain.begin(), chain.end());

  auto putChar = [&](const ActiveChar& ac) {
    if (!st.chars.count(ac.characterId)) st.charOrder.push_back(ac.characterId);
    st.chars[ac.characterId] = ac;
  };
  auto removeChar = [&](const std::string& cid) {
    st.chars.erase(cid);
    st.charOrder.erase(std::remove(st.charOrder.begin(), st.charOrder.end(), cid), st.charOrder.end());
  };

  for (const std::string& id : chain) {
    const Json* n = FindNodeById(p, id);
    if (!n) continue;
    std::string type = (*n)["type"].str();
    const Json& d = (*n)["data"];
    if (type == "bg") {
      st.bgId = d["bgId"].str();
      st.bgColor = d["fallbackColor"].str().empty() ? "#111827" : d["fallbackColor"].str();
      if (id == selectedNodeId) {
        st.bgTransition = d["transition"].str();
        st.bgStartSec = animReplaySec_;
      }
    } else if (type == "character") {
      std::string cid = d["characterId"].str();
      if (d["action"].str() == "hide") {
        removeChar(cid);
      } else if (!cid.empty()) {
        double x = 0.5, y = 1.0;
        std::string placement = d["placement"].str();
        auto prevIt = st.chars.find(cid);
        if (placement == "keep") {
          if (prevIt != st.chars.end()) { x = prevIt->second.xalign; y = prevIt->second.yalign; }
        } else if (placement == "raw") {
          if (!LookupRawAt(d["rawAt"].str(), x, y) && prevIt != st.chars.end()) {
            x = prevIt->second.xalign;
            y = prevIt->second.yalign;
          }
        } else {
          std::string preset = d["positionPreset"].str();
          if (preset == "custom" || !LookupPreset(preset, x, y)) {
            x = NumOr(d["xalign"], 0.5);
            y = NumOr(d["yalign"], 1.0);
          }
        }
        ActiveChar ac;
        ac.characterId = cid;
        ac.spriteId = d["spriteId"].str();
        ac.xalign = x;
        ac.yalign = y;
        ac.flipX = d["flipX"].asBool();
        ac.scale = NumOr(d["scale"], 1.0);
        putChar(ac);
      }
    } else if (type == "characterMove") {
      std::string cid = d["characterId"].str();
      if (const Json* ch = FindCharById(p, cid)) {
        double x = 0.5, y = 1.0;
        std::string preset = d["positionPreset"].str();
        if (preset == "custom" || !LookupPreset(preset, x, y)) {
          x = NumOr(d["xalign"], 0.5);
          y = NumOr(d["yalign"], 1.0);
        }
        ActiveChar ac;
        auto prevIt = st.chars.find(cid);
        ac.characterId = cid;
        ac.spriteId = prevIt != st.chars.end() ? prevIt->second.spriteId
                      : ((*ch)["sprites"].size() ? (*ch)["sprites"][0]["id"].str() : "");
        ac.xalign = x;
        ac.yalign = y;
        ac.flipX = d["flipX"].asBool();
        ac.scale = NumOr(d["scale"], 1.0);
        putChar(ac);
      }
    } else if (type == "characterAnim" && id == selectedNodeId) {
      std::string cid = d["characterId"].str();
      if (const Json* ch = FindCharById(p, cid)) {
        ActiveChar ac;
        auto prevIt = st.chars.find(cid);
        if (prevIt != st.chars.end()) {
          ac = prevIt->second;
        } else {
          ac.characterId = cid;
          ac.spriteId = (*ch)["sprites"].size() ? (*ch)["sprites"][0]["id"].str() : "";
        }
        ac.animType = d["animation"].str();
        ac.animRepeat = std::max(1, static_cast<int>(NumOr(d["repeatCount"], 1)));
        ac.animDuration = std::max(0.05, NumOr(d["duration"], 0.25));
        ac.animStartSec = animReplaySec_;
        putChar(ac);
      }
    } else if (type == "uiChange") {
      st.uiPresetId = d["presetId"].str();
    } else if (type == "notify" && id == selectedNodeId) {
      st.notifyMsg = d["message"].str();
    } else if (type == "cameraEffect" && id == selectedNodeId) {
      std::string eff = d["effect"].str();
      if (eff == "zoomIn") st.stageZoom = NumOr(d["zoom"], 1.2);
      else if (eff == "vpunch" || eff == "hpunch") {
        st.stageShake = eff;
        st.shakeStartSec = animReplaySec_;
      } else if (eff == "flash") {
        st.stageFlash = true;
        st.flashStartSec = animReplaySec_;
      }
    } else if (type == "dialogue") {
      st.speakerId = d["speakerId"].str();
      st.dialogueText = d["text"].str();
      st.rawText = d["rawText"].asBool();
      st.lineFont = d["font"].str();
      st.nvlMode = d["nvl"].asBool();
      st.hasChoices = false;
      st.choices.clear();
    } else if (type == "choice" && id == selectedNodeId) {
      st.speakerId = d["speakerId"].str();
      st.dialogueText = d["promptText"].str();
      st.rawText = d["rawText"].asBool();
      st.lineFont.clear();
      st.hasChoices = true;
      st.choices.clear();
      for (const Json& o : d["options"].items()) {
        st.choices.push_back({o["id"].str(), o["text"].str(), "opt-" + o["id"].str()});
      }
    } else if ((type == "plugin" || type == "code") && id == selectedNodeId) {
      std::vector<std::string> lines;
      if (type == "plugin") {
        PluginNodeSpec spec;
        if (FindPluginNodeSpec(p, d["pluginId"].str(), d["pluginNodeId"].str(), spec, false)) {
          lines = FormatPluginNodeEmitLines(spec, d);
        }
      } else {
        std::string c = d["code"].str();
        size_t p0 = 0;
        while (p0 <= c.size()) {
          size_t nl = c.find('\n', p0);
          lines.push_back(nl == std::string::npos ? c.substr(p0) : c.substr(p0, nl - p0));
          if (nl == std::string::npos) break;
          p0 = nl + 1;
        }
      }
      for (const std::string& ln : lines) {
        bool isCall = false;
        std::string scName;
        std::map<std::string, std::string> args;
        if (ParseRenpyScreenCallLine(ln, isCall, scName, args)) {
          st.activePluginScreen = scName;
          st.activePluginCalled = isCall;
          st.activePluginArgs = std::move(args);
        }
      }
    }
  }
  if (st.activePluginScreen.empty() && !stagePreviewScreen_.empty()) {
    st.activePluginScreen = stagePreviewScreen_;
    st.activePluginCalled = false;
  }
  return st;
}

void StageView::setMode(Mode m, const std::string& fromNodeId, bool startWithTitle) {
  if (spectating_ && onLeaveSpectate) onLeaveSpectate();  // switching modes ends watching
  mode_ = m;
  hoveredChoice_ = -1;
  hoveredTitleAction_.clear();
  if (h_.editor && h_.editor->active() && h_.editor->key() == "stage:input") h_.editor->end();
  if (m == Mode::Play) {
    startPlaytest(fromNodeId, startWithTitle);
  } else {
    stopMedia();
    hasPlay_ = false;
  }
  if (h_.invalidate) h_.invalidate();
}

void StageView::startPlaytest(const std::string& fromNodeId, bool startWithTitle) {
  if (!h_.doc || !h_.doc->isOpen()) return;
  stopMedia();
  const Json& p = h_.doc->json();
  SimState base = makeFreshSimBase();
  if (startWithTitle) {
    const Json* preset = FindPresetById(p, base.uiPresetId);
    if (preset) {
      std::string titleBgm = (*preset)["title"]["mainMenuBgmId"].str();
      if (!titleBgm.empty()) playBgmId(titleBgm, 0.75f, true);
    }
    base.showingTitle = true;
    play_ = std::move(base);
    hasPlay_ = true;
    if (h_.invalidate) h_.invalidate();
    return;
  }

  std::string startId;
  if (!fromNodeId.empty() && FindNodeById(p, fromNodeId)) {
    startId = fromNodeId;
  } else {
    for (const Json& n : p["nodes"].items())
      if (n["type"].str() == "start" && n["data"]["isEntry"].asBool()) {
        startId = n["id"].str();
        break;
      }
    if (startId.empty())
      for (const Json& n : p["nodes"].items())
        if (n["type"].str() == "start") {
          startId = n["id"].str();
          break;
        }
    if (startId.empty())
      for (const Json& n : p["nodes"].items())
        if (n["type"].str() != "memo") {
          startId = n["id"].str();
          break;
        }
  }
  runUntilPause(startId, std::move(base));
}

void StageView::runUntilPause(const std::string& startId, SimState st) {
  if (!h_.doc || !h_.doc->isOpen()) return;
  const Json& p = h_.doc->json();
  double now = AnimNowSec();

  st.showingTitle = false;
  st.hasChoices = false;
  st.choices.clear();
  st.hasInput = false;
  st.videoPath.clear();
  st.stageShake.clear();
  st.stageFlash = false;
  st.ended.clear();
  st.activePluginCalled = false;
  st.activePluginModal = false;

  if (activeVideoPath_.size()) {
    video_.stop();
    activeVideoPath_.clear();
  }

  auto putChar = [&](const ActiveChar& ac) {
    if (!st.chars.count(ac.characterId)) st.charOrder.push_back(ac.characterId);
    st.chars[ac.characterId] = ac;
  };
  auto removeChar = [&](const std::string& cid) {
    st.chars.erase(cid);
    st.charOrder.erase(std::remove(st.charOrder.begin(), st.charOrder.end(), cid), st.charOrder.end());
  };

  std::string curId = startId;
  int safety = 0;

  while (!curId.empty() && safety++ < 500) {
    const Json* node = FindNodeById(p, curId);
    if (!node) break;
    st.currentNodeId = curId;
    std::string type = (*node)["type"].str();
    const Json& d = (*node)["data"];

    if (type == "scriptSwitch") {
      std::string targetScript = d["targetScriptId"].str();
      bool isMain = p["scripts"].size() && p["scripts"][0]["id"].str() == targetScript;
      curId.clear();
      for (const Json& n : p["nodes"].items()) {
        if (isMain ? (n["type"].str() == "start" && n["data"]["isEntry"].asBool())
                   : (n["type"].str() == "scriptStart" && n["scriptId"].str() == targetScript)) {
          curId = n["id"].str();
          break;
        }
      }
      continue;
    }
    if (type == "start" || type == "scriptStart" || type == "memo" || type == "pause") {
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "plugin" || type == "code") {
      std::vector<std::string> lines;
      if (type == "plugin") {
        PluginNodeSpec spec;
        if (FindPluginNodeSpec(p, d["pluginId"].str(), d["pluginNodeId"].str(), spec, false)) {
          lines = FormatPluginNodeEmitLines(spec, d);
        }
      } else {
        std::string c = d["code"].str();
        size_t p0 = 0;
        while (p0 <= c.size()) {
          size_t nl = c.find('\n', p0);
          lines.push_back(nl == std::string::npos ? c.substr(p0) : c.substr(p0, nl - p0));
          if (nl == std::string::npos) break;
          p0 = nl + 1;
        }
      }
      for (const std::string& ln : lines) {
        bool isCall = false;
        std::string scName;
        std::map<std::string, std::string> args;
        if (ParseRenpyScreenCallLine(ln, isCall, scName, args)) {
          st.activePluginScreen = scName;
          st.activePluginCalled = isCall;
          st.activePluginArgs = std::move(args);
          if (isCall) {
            play_ = std::move(st);
            hasPlay_ = true;
            if (h_.invalidate) h_.invalidate();
            return;
          }
        }
      }
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "bg") {
      st.bgId = d["bgId"].str();
      st.bgColor = d["fallbackColor"].str().empty() ? "#111827" : d["fallbackColor"].str();
      st.bgTransition = d["transition"].str();
      st.bgStartSec = now;
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "bgm") {
      if (d["action"].str() == "stop") {
        if (h_.audio) h_.audio->stopBgm();
        st.bgmId.clear();
      } else if (!d["audioId"].str().empty()) {
        st.bgmId = d["audioId"].str();
        bool loop = !(d["loop"].type() == Json::Type::Bool && !d["loop"].asBool());
        playBgmId(st.bgmId, static_cast<float>(NumOr(d["volume"], 0.8)), loop);
      }
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "sfx") {
      if (!d["audioId"].str().empty()) playSfxId(d["audioId"].str(), static_cast<float>(NumOr(d["volume"], 0.9)));
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "voice") {
      if (d["action"].str() == "stop") {
        if (h_.audio) h_.audio->stopVoice();
      } else if (!d["audioId"].str().empty()) {
        playVoiceId(d["audioId"].str(), static_cast<float>(NumOr(d["volume"], 1.0)));
      }
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "character") {
      std::string cid = d["characterId"].str();
      if (d["action"].str() == "hide") {
        removeChar(cid);
      } else if (!cid.empty()) {
        double x = 0.5, y = 1.0;
        std::string placement = d["placement"].str();
        auto prevIt = st.chars.find(cid);
        if (placement == "keep") {
          if (prevIt != st.chars.end()) { x = prevIt->second.xalign; y = prevIt->second.yalign; }
        } else if (placement == "raw") {
          if (!LookupRawAt(d["rawAt"].str(), x, y) && prevIt != st.chars.end()) {
            x = prevIt->second.xalign;
            y = prevIt->second.yalign;
          }
        } else {
          std::string preset = d["positionPreset"].str();
          if (preset == "custom" || !LookupPreset(preset, x, y)) {
            x = NumOr(d["xalign"], 0.5);
            y = NumOr(d["yalign"], 1.0);
          }
        }
        ActiveChar ac;
        ac.characterId = cid;
        ac.spriteId = d["spriteId"].str();
        ac.xalign = x;
        ac.yalign = y;
        ac.flipX = d["flipX"].asBool();
        ac.scale = NumOr(d["scale"], 1.0);
        putChar(ac);
      }
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "characterMove") {
      std::string cid = d["characterId"].str();
      auto prevIt = st.chars.find(cid);
      if (prevIt != st.chars.end()) {
        double x = prevIt->second.xalign, y = prevIt->second.yalign;
        std::string preset = d["positionPreset"].str();
        if (preset == "custom" || !LookupPreset(preset, x, y)) {
          x = NumOr(d["xalign"], x);
          y = NumOr(d["yalign"], y);
        }
        prevIt->second.xalign = x;
        prevIt->second.yalign = y;
        prevIt->second.flipX = d["flipX"].asBool();
        prevIt->second.scale = NumOr(d["scale"], prevIt->second.scale);
      }
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "characterAnim") {
      std::string cid = d["characterId"].str();
      auto prevIt = st.chars.find(cid);
      if (prevIt != st.chars.end()) {
        prevIt->second.animType = d["animation"].str();
        prevIt->second.animRepeat = std::max(1, static_cast<int>(NumOr(d["repeatCount"], 1)));
        prevIt->second.animDuration = std::max(0.05, NumOr(d["duration"], 0.25));
        prevIt->second.animStartSec = now;
      }
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "cameraEffect") {
      std::string eff = d["effect"].str();
      if (eff == "vpunch" || eff == "hpunch") {
        st.stageShake = eff;
        st.shakeStartSec = now;
      } else if (eff == "flash") {
        st.stageFlash = true;
        st.flashStartSec = now;
      } else if (eff == "zoomIn") {
        st.stageZoom = NumOr(d["zoom"], 1.2);
      } else if (eff == "zoomReset") {
        st.stageZoom = 1.0;
      }
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "notify") {
      st.notifyMsg = d["message"].str();
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "nvlMode") {
      st.nvlMode = d["action"].str() == "show";
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "uiChange") {
      st.uiPresetId = d["presetId"].str();
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "event") {
      for (const Json& op : d["operations"].items()) {
        std::string var = op["variable"].str();
        if (var.empty()) continue;
        std::string opStr = op["operator"].str();
        std::string vt = op["valueType"].str();
        if (opStr == "=" || vt != "number") {
          st.vars[var] = op["value"];
        } else {
          double lhs = st.vars.count(var) ? JsonToNumber(st.vars[var]) : 0.0;
          double rhs = JsonToNumber(op["value"]);
          if (opStr == "+=") st.vars[var] = Json::Number(lhs + rhs);
          else if (opStr == "-=") st.vars[var] = Json::Number(lhs - rhs);
          else if (opStr == "*=") st.vars[var] = Json::Number(lhs * rhs);
          else if (opStr == "/=") st.vars[var] = Json::Number(rhs != 0.0 ? lhs / rhs : lhs);
        }
      }
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "if") {
      bool ok = EvalCondition(d["condition"], st.vars);
      curId = NextTargetOf(p, curId, ok ? "true" : "false");
      continue;
    }
    if (type == "jump") {
      std::string lbl = d["targetLabel"].str();
      curId.clear();
      for (const Json& n : p["nodes"].items())
        if (n["type"].str() == "start" && n["data"]["labelName"].str() == lbl) {
          curId = n["id"].str();
          break;
        }
      continue;
    }
    if (type == "call") {
      std::string ret = NextTargetOf(p, curId);
      if (!ret.empty()) st.callStack.push_back(ret);
      std::string lbl = d["targetLabel"].str();
      curId.clear();
      for (const Json& n : p["nodes"].items())
        if (n["type"].str() == "start" && n["data"]["labelName"].str() == lbl) {
          curId = n["id"].str();
          break;
        }
      continue;
    }
    if (type == "input") {
      st.hasInput = true;
      st.input.prompt = d["prompt"].str().empty() ? N(tx("값을 입력하세요")) : d["prompt"].str();
      st.input.variable = d["variable"].str().empty() ? N(tx("플레이어 이름")) : d["variable"].str();
      st.input.defaultValue = d["defaultValue"].str();
      st.input.maxLength = std::max(1, static_cast<int>(NumOr(d["maxLength"], 16)));
      inputDraft_ = W(st.input.defaultValue);
      play_ = std::move(st);
      hasPlay_ = true;
      if (h_.invalidate) h_.invalidate();
      return;
    }
    if (type == "video") {
      if (const Json* vid = FindVideoById(p, d["videoId"].str())) {
        st.videoPath = (*vid)["filePath"].str();
        activeVideoPath_ = st.videoPath;
        video_.open(h_.doc->assetPath(st.videoPath), h_.audio, false, true);
        play_ = std::move(st);
        hasPlay_ = true;
        if (h_.invalidate) h_.invalidate();
        return;
      }
      curId = NextTargetOf(p, curId);
      continue;
    }
    if (type == "dialogue") {
      st.speakerId = d["speakerId"].str();
      st.dialogueText = d["text"].str();
      st.rawText = d["rawText"].asBool();
      st.lineFont = d["font"].str();
      st.nvlMode = d["nvl"].asBool();
      ParsedDialogue parsed = ParseRichDialogue(st.dialogueText, st.rawText, st.vars, 999999);
      totalChars_ = parsed.plain.size();
      visibleChars_ = 0;
      lastCharSec_ = now;
      play_ = std::move(st);
      hasPlay_ = true;
      if (h_.invalidate) h_.invalidate();
      return;
    }
    if (type == "choice") {
      st.speakerId = d["speakerId"].str();
      st.dialogueText = d["promptText"].str();
      st.rawText = d["rawText"].asBool();
      st.lineFont.clear();
      st.hasChoices = true;
      st.choices.clear();
      for (const Json& o : d["options"].items()) {
        if (o["hasCondition"].asBool() && o["condition"].isObject() && !EvalCondition(o["condition"], st.vars)) continue;
        st.choices.push_back({o["id"].str(), o["text"].str(), "opt-" + o["id"].str()});
      }
      visibleChars_ = 999999;
      totalChars_ = 999999;
      play_ = std::move(st);
      hasPlay_ = true;
      if (h_.invalidate) h_.invalidate();
      return;
    }
    if (type == "end") {
      if (!st.callStack.empty()) {
        curId = st.callStack.back();
        st.callStack.pop_back();
        continue;
      }
      std::string title = d["endingTitle"].str();
      st.ended = title.empty() ? N(tx("시나리오가 종료되었습니다.")) : title;
      play_ = std::move(st);
      hasPlay_ = true;
      if (h_.invalidate) h_.invalidate();
      return;
    }
    break;
  }

  st.ended = N(tx("연결된 다음 노드가 없습니다."));
  play_ = std::move(st);
  hasPlay_ = true;
  if (h_.invalidate) h_.invalidate();
}

void StageView::advanceDialogue() {
  if (mode_ != Mode::Play || !hasPlay_ || play_.showingTitle || play_.hasChoices || !play_.ended.empty() || play_.hasInput || !play_.videoPath.empty())
    return;
  if (visibleChars_ < totalChars_) {
    visibleChars_ = totalChars_;
    if (h_.invalidate) h_.invalidate();
    return;
  }
  if (h_.audio) h_.audio->stopVoice();
  SimState next = play_;
  next.notifyMsg.clear();
  std::string nextId = NextTargetOf(h_.doc->json(), play_.currentNodeId);
  runUntilPause(nextId, std::move(next));
}

void StageView::selectChoice(const std::string& handleId) {
  if (mode_ != Mode::Play || !hasPlay_) return;
  hoveredChoice_ = -1;
  SimState next = play_;
  next.notifyMsg.clear();
  std::string nextId = NextTargetOf(h_.doc->json(), play_.currentNodeId, handleId);
  runUntilPause(nextId, std::move(next));
}

void StageView::submitInput() {
  if (mode_ != Mode::Play || !hasPlay_ || !play_.hasInput) return;
  if (h_.editor && h_.editor->active() && h_.editor->key() == "stage:input") h_.editor->end();
  std::string val = N(inputDraft_);
  size_t a = val.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) val = play_.input.defaultValue;
  else {
    size_t b = val.find_last_not_of(" \t\r\n");
    val = val.substr(a, b - a + 1);
  }
  SimState next = play_;
  next.vars[play_.input.variable] = Json::String(val);
  next.hasInput = false;
  std::string nextId = NextTargetOf(h_.doc->json(), play_.currentNodeId);
  runUntilPause(nextId, std::move(next));
}

void StageView::finishVideo() {
  if (mode_ != Mode::Play || !hasPlay_ || play_.videoPath.empty()) return;
  video_.stop();
  activeVideoPath_.clear();
  SimState next = play_;
  next.videoPath.clear();
  std::string nextId = NextTargetOf(h_.doc->json(), play_.currentNodeId);
  runUntilPause(nextId, std::move(next));
}

void StageView::triggerPluginAction(const std::string& action, const std::string& arg, bool fromCalledScreen) {
  if (action == "show_screen" || action == "show") {
    if (arg.empty()) return;
    if (mode_ == Mode::Play && hasPlay_) {
      play_.activePluginScreen = arg;
      play_.activePluginCalled = false;
      play_.activePluginModal = false;
      play_.activePluginArgs.clear();
    } else {
      stagePreviewScreen_ = arg;
    }
    if (h_.invalidate) h_.invalidate();
    return;
  }
  if (action == "return" || (fromCalledScreen && (action == "hide" || action.empty()))) {
    if (mode_ == Mode::Play && hasPlay_) {
      bool wasCalled = play_.activePluginCalled || fromCalledScreen;
      play_.activePluginScreen.clear();
      play_.activePluginCalled = false;
      play_.activePluginModal = false;
      play_.activePluginArgs.clear();
      if (wasCalled) {
        SimState next = play_;
        std::string nextId = NextTargetOf(h_.doc->json(), play_.currentNodeId);
        runUntilPause(nextId, std::move(next));
        return;
      }
    } else {
      stagePreviewScreen_.clear();
    }
    if (h_.invalidate) h_.invalidate();
    return;
  }
  if (action == "hide") {
    if (mode_ == Mode::Play && hasPlay_) {
      if (arg.empty() || play_.activePluginScreen == arg) {
        play_.activePluginScreen.clear();
        play_.activePluginCalled = false;
        play_.activePluginModal = false;
        play_.activePluginArgs.clear();
      }
    } else {
      stagePreviewScreen_.clear();
    }
    if (h_.invalidate) h_.invalidate();
    return;
  }
  if (action == "notify" && mode_ == Mode::Play && hasPlay_) {
    play_.notifyMsg = arg;
    if (h_.invalidate) h_.invalidate();
    return;
  }
  if (action == "start") {
    mode_ = Mode::Play;
    startPlaytest("", false);
    return;
  }
  if (action == "jump" && !arg.empty() && h_.doc && h_.doc->isOpen()) {
    const Json& p = h_.doc->json();
    for (const Json& n : p["nodes"].items()) {
      if (n["type"].str() == "start" && n["data"]["labelName"].str() == arg) {
        mode_ = Mode::Play;
        SimState next = hasPlay_ ? play_ : makeFreshSimBase();
        next.activePluginScreen.clear();
        next.activePluginCalled = false;
        runUntilPause(n["id"].str(), std::move(next));
        return;
      }
    }
  }
}

void StageView::tickPlaytest() {
  if (mode_ != Mode::Play || !hasPlay_ || !h_.doc || !h_.doc->isOpen()) return;
  if (!play_.videoPath.empty() && video_.ended()) {
    if (!spectating_) finishVideo();
    return;
  }
  if (play_.showingTitle || play_.hasChoices || !play_.ended.empty() || play_.hasInput || !play_.videoPath.empty()) return;
  if (visibleChars_ >= totalChars_) return;

  const Json& settings = h_.doc->json()["settings"];
  double cps = std::max(10.0, NumOr(settings["defaultTextCps"], 38.0));
  int interval = std::max(1, static_cast<int>(NumOr(settings["typingSfxInterval"], 2.0)));
  double now = AnimNowSec();
  double stepSec = 1.0 / cps;
  if (now - lastCharSec_ >= stepSec) {
    size_t add = static_cast<size_t>((now - lastCharSec_) / stepSec);
    add = std::clamp<size_t>(add, 1, 6);
    size_t prev = visibleChars_;
    visibleChars_ = std::min(totalChars_, visibleChars_ + add);
    lastCharSec_ = now;
    if ((visibleChars_ / static_cast<size_t>(interval)) > (prev / static_cast<size_t>(interval))) {
      playTypingTick(play_.speakerId);
    }
  }
}

// ---------------------------------------------------------------------------------------------------
// Painting

bool StageView::isEditableNode(const Json*& nodeOut, std::string& charIdOut) const {
  nodeOut = nullptr;
  charIdOut.clear();
  if (mode_ != Mode::Stage || expanded_ || !h_.doc || !h_.graph) return false;
  const Json* n = FindNodeById(h_.doc->json(), h_.graph->primary());
  if (!n) return false;
  std::string type = (*n)["type"].str();
  if (type == "character" && (*n)["data"]["action"].str() == "show") {
    nodeOut = n;
    charIdOut = (*n)["data"]["characterId"].str();
    return !charIdOut.empty();
  }
  if (type == "characterMove") {
    nodeOut = n;
    charIdOut = (*n)["data"]["characterId"].str();
    return !charIdOut.empty();
  }
  return false;
}

void StageView::paintViewport(const RectF& container, const SimState& st, bool isTheater, float mouseX, float mouseY) {
  Gfx& g = *h_.gfx;
  const Json& project = h_.doc->json();
  gameW_ = static_cast<float>(NumOr(project["settings"]["resolutionWidth"], 1280.0));
  gameH_ = static_cast<float>(NumOr(project["settings"]["resolutionHeight"], 720.0));
  if (gameW_ <= 0) gameW_ = 1280.0f;
  if (gameH_ <= 0) gameH_ = 720.0f;

  float scale = std::min(container.w / gameW_, container.h / gameH_);
  if (scale <= 0.01f) return;
  float sw = gameW_ * scale, sh = gameH_ * scale;
  stageRect_ = {container.x + (container.w - sw) / 2, container.y + (container.h - sh) / 2, sw, sh};
  stageScale_ = scale;

  choiceHits_.clear();
  titleHits_.clear();
  editableCharRect_ = {};
  resizeHandleRect_ = {};
  inputBoxVisible_ = false;

  const Json* preset = FindPresetById(project, st.uiPresetId);
  if (!preset) return;
  const Json* speaker = FindCharById(project, st.speakerId);
  AssetPathFn assetFn = [this](const std::string& rel) { return h_.doc->assetPath(rel); };
  ScreenFonts fonts = PreviewFonts(project, assetFn, speaker);
  if (!st.lineFont.empty()) {
    Json lf = Json::String(st.lineFont);
    fonts.dialogue = FontFor(project, assetFn, {&lf});
  }

  g.fillRound(stageRect_, 8.0f, CssColor(st.bgColor, 0xFF0A0E17));
  g.pushClip(stageRect_);

  double now = AnimNowSec();
  float shakeX = 0, shakeY = 0;
  if (!st.stageShake.empty()) {
    double dt = now - st.shakeStartSec;
    if (dt >= 0 && dt < 0.36) {
      float decay = static_cast<float>(1.0 - dt / 0.36);
      float osc = static_cast<float>(std::sin(dt * 55.0)) * 14.0f * decay;
      if (st.stageShake == "vpunch") shakeY = osc;
      else shakeX = osc;
    }
  }

  if (st.showingTitle) {
    // Render real Ren'Py Title Screen
    const Json* defPreset = FindPresetById(project, project["settings"]["activeUiPresetId"].str());
    const Json& titlePreset = defPreset ? *defPreset : *preset;
    g.setTransform(scale, stageRect_.x + shakeX * scale, stageRect_.y + shakeY * scale);
    ScreenPainter sp(g, project, assetFn);
    sp.edit = false;
    sp.cssPx = 1.0f / scale;
    sp.hoveredTitleAction = hoveredTitleAction_;
    sp.mouseGameX = (mouseX - (stageRect_.x + shakeX * scale)) / scale;
    sp.mouseGameY = (mouseY - (stageRect_.y + shakeY * scale)) / scale;
    sp.title(titlePreset, fonts);
    for (const auto& cb : sp.customButtonHits) {
      RectF sr{stageRect_.x + cb.rect.x * scale, stageRect_.y + cb.rect.y * scale, cb.rect.w * scale, cb.rect.h * scale};
      std::string act = cb.action, arg = cb.arg;
      addHit(sr, [this, act, arg] { triggerPluginAction(act, arg, false); });
    }
    if (!st.activePluginScreen.empty()) {
      PluginScreenRenderResult pr = RenderPluginScreenPreview(
          g, project, assetFn, st.activePluginScreen, st.activePluginArgs, st.activePluginCalled,
          {0, 0, gameW_, gameH_}, fonts.ui, sp.mouseGameX, sp.mouseGameY);
      if (mode_ == Mode::Play && hasPlay_) play_.activePluginModal = pr.modal;
      for (const auto& b : pr.buttons) {
        RectF sr{stageRect_.x + b.rect.x * scale, stageRect_.y + b.rect.y * scale, b.rect.w * scale, b.rect.h * scale};
        std::string act = b.action, arg = b.arg;
        bool called = st.activePluginCalled;
        addHit(sr, [this, act, arg, called] { triggerPluginAction(act, arg, called); });
      }
    }
    g.resetTransform();
    for (const auto& th : sp.titleHits) {
      RectF sr{stageRect_.x + th.first.x * scale, stageRect_.y + th.first.y * scale, th.first.w * scale, th.first.h * scale};
      titleHits_.push_back({sr, th.second});
    }
  } else {
    // Camera zoom transform around center of stage
    float zoom = static_cast<float>(std::clamp(st.stageZoom, 0.5, 3.0));
    float effScale = scale * zoom;
    float cx = stageRect_.x + stageRect_.w / 2 + shakeX * scale;
    float cy = stageRect_.y + stageRect_.h / 2 + shakeY * scale;
    float ox = cx - (gameW_ / 2) * effScale;
    float oy = cy - (gameH_ / 2) * effScale;

    g.setTransform(effScale, ox, oy);

    // 1. Background + transition animation
    if (const Json* bg = FindBgById(project, st.bgId)) {
      std::string rel = ActiveAnimationFramePath(project, (*bg)["filePath"].str(), now);
      if (ID2D1Bitmap* bmp = g.image(h_.doc->assetPath(rel), 1600)) {
        double t = std::clamp((now - st.bgStartSec) / 0.65, 0.0, 1.0);
        float alpha = 1.0f;
        RectF clipBg{0, 0, gameW_, gameH_};
        bool useClip = false;
        if (st.bgTransition == "fadein" || st.bgTransition == "dissolve" || st.bgTransition == "blur" || st.bgTransition == "mosaic") {
          alpha = static_cast<float>(t);
        } else if (st.bgTransition == "fadeout") {
          alpha = static_cast<float>(t < 0.5 ? (1.0 - t * 2.0) : (t - 0.5) * 2.0);
        } else if (st.bgTransition == "wipeleft") {
          clipBg.w = gameW_ * static_cast<float>(t);
          useClip = true;
        } else if (st.bgTransition == "wiperight") {
          float w = gameW_ * static_cast<float>(t);
          clipBg.x = gameW_ - w;
          clipBg.w = w;
          useClip = true;
        }
        if (useClip) g.pushClip(clipBg);
        g.drawImage(bmp, {0, 0, gameW_, gameH_}, true, alpha);
        if (useClip) g.popClip();
      }
    }

    // 2. Position guides in stage edit mode
    const Json* editNode = nullptr;
    std::string editCharId;
    bool posEditable = isEditableNode(editNode, editCharId);
    if (posEditable && !isTheater) {
      for (const auto& pr : kPosPresets) {
        float gx = static_cast<float>(pr.xalign) * gameW_;
        g.line(gx, gameH_ - 64, gx, gameH_ - 26, 0x9987C8A7, 2.0f / effScale);
        std::wstring lbl = tx(pr.label);
        RectF pill{gx - 38, gameH_ - 26, 76, 22};
        g.fillRound(pill, 4, 0xBF000000);
        g.text(lbl, pill, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent, TextAlign::Center);
      }
    }

    // 3. Characters + animations
    for (const std::string& cid : st.charOrder) {
      auto it = st.chars.find(cid);
      if (it == st.chars.end()) continue;
      const ActiveChar& cs = it->second;
      const Json* ch = FindCharById(project, cs.characterId);
      if (!ch || !(*ch)["sprites"].size()) continue;
      const Json* sp = nullptr;
      for (const Json& s : (*ch)["sprites"].items())
        if (s["id"].str() == cs.spriteId) {
          sp = &s;
          break;
        }
      if (!sp) sp = &(*ch)["sprites"][0];
      std::string rel = ActiveAnimationFramePath(project, (*sp)["filePath"].str(), now);
      ID2D1Bitmap* bmp = g.image(h_.doc->assetPath(rel), 1200);
      if (!bmp) continue;

      D2D1_SIZE_F bsz = bmp->GetSize();
      float baseH = gameH_ * 0.84f * static_cast<float>(std::clamp(cs.scale, 0.2, 3.0));
      float baseW = bsz.height > 0 ? bsz.width * (baseH / bsz.height) : baseH * 0.5f;
      float cxPos = static_cast<float>(cs.xalign) * gameW_;
      float bottomY = static_cast<float>(cs.yalign) * gameH_;

      // Character animation offsets
      float animDx = 0, animDy = 0, animScale = 1.0f, animAlpha = 1.0f;
      if (!cs.animType.empty()) {
        double cycle = std::max(0.15, cs.animDuration * 2.0);
        double total = cycle * std::max(1, cs.animRepeat);
        double dt = now - cs.animStartSec;
        if (dt >= 0 && dt < total) {
          double p = std::fmod(dt, cycle) / cycle;  // 0..1
          double s = std::sin(p * 3.1415926535);
          if (cs.animType == "jump") animDy = -static_cast<float>(s * 58.0);
          else if (cs.animType == "bounce") animDy = -static_cast<float>(std::fabs(std::sin(p * 6.2831853)) * 38.0);
          else if (cs.animType == "shake") animDx = static_cast<float>(std::sin(p * 12.56637) * 24.0);
          else if (cs.animType == "nod") animDy = static_cast<float>(s * 28.0);
          else if (cs.animType == "startle") { animDy = -static_cast<float>(s * 42.0); animScale = 1.0f + static_cast<float>(s * 0.08); }
          else if (cs.animType == "sway") animDx = static_cast<float>(std::sin(p * 6.2831853) * 32.0);
          else if (cs.animType == "flash") animAlpha = p < 0.5 ? 0.25f : 1.0f;
        }
      }

      float w = baseW * animScale, h = baseH * animScale;
      RectF dst{cxPos - w / 2 + animDx, bottomY - h + animDy, w, h};
      g.drawImage(bmp, dst, false, animAlpha, true, cs.flipX);

      if (posEditable && !isTheater && cid == editCharId) {
        g.strokeRound(dst, 6.0f, theme::accent, 2.0f / effScale);
        std::wstring dragLbl = tx("드래그 이동 · 휠 크기");
        float lw = g.measure(dragLbl, {15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 20;
        RectF badge{dst.x + (dst.w - lw) / 2, std::max(8.0f, dst.y + 8), lw, 26};
        g.fillRound(badge, 5, theme::accent);
        g.text(dragLbl, badge, {15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accentInk, TextAlign::Center);
        // Bottom-right / top-right resize corner handle
        RectF hdl{dst.right() - 18, dst.y - 2, 20, 20};
        g.fillRound(hdl, 4, theme::accent);
        g.strokeRound(hdl, 4, theme::accentInk, 1.5f / effScale);
        // Record screen-space hit boxes for pointer drag/resize
        editableCharRect_ = {ox + dst.x * effScale, oy + dst.y * effScale, dst.w * effScale, dst.h * effScale};
        resizeHandleRect_ = {ox + hdl.x * effScale, oy + hdl.y * effScale, hdl.w * effScale, hdl.h * effScale};
      }
    }

    // 4. Dialogue / Choices / NVL
    bool showTextUi = st.ended.empty() && st.videoPath.empty() && (!st.dialogueText.empty() || speaker || st.hasChoices);
    if (showTextUi) {
      size_t limit = (mode_ == Mode::Play) ? visibleChars_ : 999999;
      ParsedDialogue parsed = ParseRichDialogue(st.dialogueText, st.rawText, st.vars, limit);
      if (st.nvlMode) {
        std::string nvlImg = (*preset)["slots"]["nvl"].str();
        if (!nvlImg.empty()) g.drawImage(g.image(h_.doc->assetPath(ActiveAnimationFramePath(project, nvlImg, now)), 1600), {0, 0, gameW_, gameH_}, true);
        else g.fillRect({0, 0, gameW_, gameH_}, 0x99000000);
        float padX = 110, padY = 140;
        if (speaker) {
          RichText nst;
          nst.font = fonts.name;
          nst.size = static_cast<float>(NumOr((*preset)["text"]["nameSize"], 30.0));
          nst.bold = true;
          uint32_t ncol = CssColor((*speaker)["nameColor"].str(), CssColor((*preset)["text"]["nameColor"].str(), 0xFFFFFFFF));
          g.richText(W((*speaker)["displayName"].str()), padX, padY, nst, ncol);
          padY += nst.size * 1.5f;
        }
        RichText dst;
        dst.font = fonts.dialogue;
        dst.size = static_cast<float>(NumOr((*preset)["text"]["dialogueSize"], 24.0));
        dst.lineHeight = 1.5f;
        dst.wrapWidth = gameW_ - padX * 2;
        uint32_t dcol = CssColor((*preset)["text"]["dialogueColor"].str(), 0xFFFFFFFF);
        g.styledRichText(parsed.plain, parsed.spans, padX, padY, dst, dcol);
      } else {
        ScreenPainter sp(g, project, assetFn);
        sp.edit = false;
        sp.cssPx = 1.0f / effScale;
        sp.mouseGameX = (mouseX - ox) / effScale;
        sp.mouseGameY = (mouseY - oy) / effScale;
        SayContent sc;
        sc.speaker = speaker ? W((*speaker)["displayName"].str()) : L"";
        sc.speakerColor = speaker ? CssColor((*speaker)["nameColor"].str(), 0) : 0;
        sc.showDialogue = !(st.hasChoices && st.dialogueText.empty());
        sc.dialogue = parsed.plain;
        sc.dialogueSpans = parsed.spans;
        sc.showAdvance = (mode_ == Mode::Play && !st.hasChoices && visibleChars_ >= totalChars_);
        sc.hoveredChoice = hoveredChoice_;
        for (const auto& opt : st.choices) {
          std::string t = st.rawText ? RenpyTextForDisplay(opt.text) : opt.text;
          sc.choices.push_back(W(t));
        }
        sp.say(*preset, fonts, sc);
        for (const auto& ch : sp.choiceHits) {
          RectF sr{ox + ch.first.x * effScale, oy + ch.first.y * effScale, ch.first.w * effScale, ch.first.h * effScale};
          choiceHits_.push_back({sr, ch.second});
        }
        for (const auto& cb : sp.customButtonHits) {
          RectF sr{ox + cb.rect.x * effScale, oy + cb.rect.y * effScale, cb.rect.w * effScale, cb.rect.h * effScale};
          std::string act = cb.action, arg = cb.arg;
          addHit(sr, [this, act, arg] { triggerPluginAction(act, arg, false); });
        }
      }
    }

    // 5. Notify banner
    if (!st.notifyMsg.empty()) {
      std::string nb = (*preset)["slots"]["notifyBg"].str();
      std::wstring msg = W(st.notifyMsg);
      float mw = std::min(gameW_ * 0.7f, g.measure(msg, {24.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 56);
      RectF nr{0, 28, mw, 48};
      if (!nb.empty()) g.drawImageFill(g.image(h_.doc->assetPath(nb), 800), nr);
      else g.fillRect(nr, 0xB3000000);
      g.text(msg, {nr.x + 24, nr.y, nr.w - 36, nr.h}, {22.0f, DWRITE_FONT_WEIGHT_MEDIUM}, 0xFFFFFFFF);
    }

    // 5b. Active plugin screen overlay (`call screen` / `show screen` / GUI button Show)
    if (!st.activePluginScreen.empty()) {
      float mgx = (mouseX - ox) / effScale;
      float mgy = (mouseY - oy) / effScale;
      PluginScreenRenderResult pr = RenderPluginScreenPreview(
          g, project, assetFn, st.activePluginScreen, st.activePluginArgs, st.activePluginCalled,
          {0, 0, gameW_, gameH_}, fonts.ui, mgx, mgy);
      if (mode_ == Mode::Play && hasPlay_) play_.activePluginModal = pr.modal;
      for (const auto& b : pr.buttons) {
        RectF sr{ox + b.rect.x * effScale, oy + b.rect.y * effScale, b.rect.w * effScale, b.rect.h * effScale};
        std::string act = b.action, arg = b.arg;
        bool called = st.activePluginCalled;
        addHit(sr, [this, act, arg, called] { triggerPluginAction(act, arg, called); });
      }
    }

    // 6. Camera flash overlay
    if (st.stageFlash) {
      double dt = now - st.flashStartSec;
      if (dt >= 0 && dt < 0.35) {
        uint32_t a = static_cast<uint32_t>((1.0 - dt / 0.35) * 235.0);
        g.fillRect({0, 0, gameW_, gameH_}, (a << 24) | 0x00FFFFFFu);
      }
    }

    g.resetTransform();

    // 7. Video cutscene overlay (in screen DIPs inside stageRect_)
    if (!st.videoPath.empty()) {
      g.fillRect(stageRect_, 0xFF000000);
      video_.draw(g, stageRect_, false);
      if (!video_.error().empty()) {
        g.textBlock(video_.error(), {stageRect_.x + 20, stageRect_.y + stageRect_.h / 2 - 20, stageRect_.w - 40, 44}, {13.0f}, theme::rose, 18, 2);
      }
      std::wstring skipLbl = tx("영상 건너뛰기");
      float bw = g.measure(skipLbl, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 24;
      RectF skipBtn{stageRect_.right() - bw - 10, stageRect_.y + 10, bw, 28};
      bool shv = skipBtn.contains(mouseX, mouseY);
      g.fillRound(skipBtn, 6, shv ? theme::paper4 : 0xCC181C23);
      g.strokeRound(skipBtn, 6, shv ? theme::ruleStrong : theme::rule);
      g.text(skipLbl, skipBtn, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink, TextAlign::Center);
      addHit(skipBtn, [this] { finishVideo(); });
    }

    // 8. Input prompt overlay (screen DIPs)
    if (st.hasInput) {
      g.fillRect(stageRect_, 0x99000000);
      float cw = std::min(360.0f, stageRect_.w - 32);
      float ch = 136.0f;
      RectF card{stageRect_.x + (stageRect_.w - cw) / 2, stageRect_.y + (stageRect_.h - ch) / 2, cw, ch};
      std::string frameImg = (*preset)["slots"]["frame"].str();
      if (!frameImg.empty()) g.drawImageFill(g.image(h_.doc->assetPath(frameImg), 800), card);
      else g.fillRound(card, 10, 0xEE111827);
      g.strokeRound(card, 10, theme::ruleStrong);
      g.text(W(st.input.prompt), {card.x + 14, card.y + 14, card.w - 28, 24}, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, 0xFFFFFFFF, TextAlign::Center);
      inputBoxRect_ = {card.x + 18, card.y + 46, card.w - 36, 32};
      inputBoxVisible_ = true;
      bool editing = h_.editor && h_.editor->active() && h_.editor->key() == "stage:input";
      g.fillRound(inputBoxRect_, 6, theme::paper);
      g.strokeRound(inputBoxRect_, 6, editing ? theme::accent : theme::rule);
      if (!editing) g.text(inputDraft_, {inputBoxRect_.x + 8, inputBoxRect_.y, inputBoxRect_.w - 16, inputBoxRect_.h}, {13.5f}, theme::ink, TextAlign::Center);
      addHit(inputBoxRect_, [this] {
        if (!h_.editor) return;
        TextEditor::Spec spec;
        spec.key = "stage:input";
        spec.box = inputBoxRect_;
        spec.text = inputDraft_;
        spec.fontSize = 13.5f;
        spec.onChange = [this](const std::wstring& s) {
          inputDraft_ = s;
          if (static_cast<int>(inputDraft_.size()) > play_.input.maxLength) inputDraft_.resize(static_cast<size_t>(play_.input.maxLength));
        };
        spec.onCommit = [this](const std::wstring& s, bool enter) {
          inputDraft_ = s;
          if (enter) submitInput();
        };
        h_.editor->begin(spec);
      });
      RectF okBtn{card.x + 18, card.y + 88, card.w - 36, 32};
      bool ohv = okBtn.contains(mouseX, mouseY);
      g.fillRound(okBtn, 16, ohv ? theme::accentHi : theme::accent);
      g.text(tx("확인"), okBtn, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accentInk, TextAlign::Center);
      addHit(okBtn, [this] { submitInput(); });
    }

    // 9. Ending overlay (screen DIPs)
    if (!st.ended.empty()) {
      g.fillRect(stageRect_, 0xBF000000);
      float ecy = stageRect_.y + stageRect_.h / 2;
      DrawGlyph(g, Glyph::Sparkles, stageRect_.x + stageRect_.w / 2, ecy - 36, 22, theme::accent);
      g.text(W(st.ended), {stageRect_.x + 16, ecy - 16, stageRect_.w - 32, 26}, {isTheater ? 17.0f : 14.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, 0xFFFFFFFF, TextAlign::Center);
      std::wstring l1 = tx("타이틀 화면으로"), l2 = tx("처음부터 다시 플레이");
      float w1 = g.measure(l1, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 24;
      float w2 = g.measure(l2, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 24;
      float bx = stageRect_.x + (stageRect_.w - (w1 + w2 + 8)) / 2;
      RectF b1{bx, ecy + 20, w1, 30}, b2{bx + w1 + 8, ecy + 20, w2, 30};
      g.fillRound(b1, 6, b1.contains(mouseX, mouseY) ? theme::paper4 : theme::paper3);
      g.strokeRound(b1, 6, theme::ruleStrong);
      g.text(l1, b1, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink, TextAlign::Center);
      g.fillRound(b2, 15, b2.contains(mouseX, mouseY) ? theme::accentHi : theme::accent);
      g.text(l2, b2, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accentInk, TextAlign::Center);
      addHit(b1, [this] { startPlaytest("", true); });
      addHit(b2, [this] { startPlaytest("", false); });
    }
  }

  g.popClip();
  g.strokeRound({stageRect_.x + 0.5f, stageRect_.y + 0.5f, stageRect_.w - 1, stageRect_.h - 1}, 8.0f, theme::ruleStrong);
}

void StageView::applyVolumeFromX(float x) {
  if (!h_.audio || volTrackRect_.w <= 0.0f) return;
  float v = std::clamp((x - volTrackRect_.x) / volTrackRect_.w, 0.0f, 1.0f);
  v = std::round(v * 100.0f) / 100.0f;
  if (v > 0.005f) {
    lastNonZeroVol_ = v;
    h_.audio->setMuted(false);
    h_.audio->setPlaytestVolume(v);
  } else {
    h_.audio->setPlaytestVolume(0.0f);
    h_.audio->setMuted(true);
  }
  if (h_.invalidate) h_.invalidate();
}

void StageView::paintVolumeButton(float& rx, float y, float h, float mouseX, float mouseY) {
  Gfx& g = *h_.gfx;
  float vol = h_.audio ? h_.audio->playtestVolume() : 0.85f;
  bool muted = !h_.audio || h_.audio->muted() || vol <= 0.005f;
  if (!muted && vol > 0.05f) lastNonZeroVol_ = vol;

  float bw = (h >= 27.0f) ? 28.0f : 26.0f;
  RectF r{rx - bw, y, bw, h};
  bool hv = r.contains(mouseX, mouseY);
  g.fillRound(r, 6, volPopupOpen_ ? theme::accentSoft : hv ? theme::paper4 : theme::paper2);
  g.strokeRound(r, 6, volPopupOpen_ ? theme::accent : hv ? theme::ruleStrong : theme::rule);
  DrawGlyph(g, Glyph::Volume, r.x + r.w * 0.5f, r.y + r.h * 0.5f, 13.0f,
            muted ? theme::rose : volPopupOpen_ ? theme::accent : theme::ink2);
  if (muted) g.line(r.x + 6.0f, r.y + r.h - 5.0f, r.x + r.w - 6.0f, r.y + 5.0f, theme::rose, 1.8f);
  volBtnRect_ = r;
  addHit(r, [this] {
    volPopupOpen_ = !volPopupOpen_;
    if (h_.invalidate) h_.invalidate();
  });
  rx = r.x - 5.0f;
}

void StageView::paintOverlay(float viewW, float viewH, float mouseX, float mouseY) {
  if (!volPopupOpen_ || !h_.gfx || volBtnRect_.w <= 0.0f) return;
  (void)viewH;
  Gfx& g = *h_.gfx;
  float vol = h_.audio ? h_.audio->playtestVolume() : 0.85f;
  bool muted = !h_.audio || h_.audio->muted() || vol <= 0.005f;
  float shownVol = muted ? 0.0f : vol;
  if (!muted && vol > 0.05f) lastNonZeroVol_ = vol;

  const float popW = 192.0f;
  const float popH = 38.0f;
  float popX = std::clamp(volBtnRect_.x + volBtnRect_.w * 0.5f - popW * 0.5f, 8.0f, std::max(8.0f, viewW - popW - 8.0f));
  float popY = std::max(4.0f, volBtnRect_.y - popH - 6.0f);
  volPopupRect_ = {popX, popY, popW, popH};

  // Soft shadow + popover card
  g.fillRound({popX, popY + 3.0f, popW, popH}, 8.0f, 0x55000000);
  g.fillRound(volPopupRect_, 8.0f, theme::paper3);
  g.strokeRound({popX + 0.5f, popY + 0.5f, popW - 1.0f, popH - 1.0f}, 8.0f, draggingVol_ ? theme::accent : theme::ruleStrong);

  // Quick mute/unmute icon button on the left inside popover
  volMuteRect_ = {popX + 6.0f, popY + 6.0f, 26.0f, 26.0f};
  bool mhv = volMuteRect_.contains(mouseX, mouseY);
  if (mhv) g.fillRound(volMuteRect_, 6.0f, theme::paper4);
  DrawGlyph(g, Glyph::Volume, volMuteRect_.x + 13.0f, volMuteRect_.y + 13.0f, 13.5f, muted ? theme::rose : theme::ink2);
  if (muted) g.line(volMuteRect_.x + 6.0f, volMuteRect_.y + 20.0f, volMuteRect_.x + 20.0f, volMuteRect_.y + 6.0f, theme::rose, 1.8f);

  // Horizontal volume slider track
  const float trackW = 104.0f;
  volTrackRect_ = {volMuteRect_.right() + 8.0f, popY + popH * 0.5f - 2.0f, trackW, 4.0f};
  g.fillRound(volTrackRect_, 2.0f, theme::paper);
  float fillW = volTrackRect_.w * shownVol;
  if (fillW > 0.5f) g.fillRound({volTrackRect_.x, volTrackRect_.y, fillW, volTrackRect_.h}, 2.0f, muted ? theme::faint : theme::accent);
  bool thv = volPopupRect_.contains(mouseX, mouseY) || draggingVol_;
  g.fillCircle(volTrackRect_.x + fillW, volTrackRect_.y + 2.0f, thv ? 5.5f : 4.5f,
               draggingVol_ ? theme::ink : muted ? theme::muted : theme::accentHi);

  // Percentage readout
  wchar_t pctBuf[16];
  swprintf_s(pctBuf, L"%d%%", static_cast<int>(std::lround(shownVol * 100.0f)));
  g.text(pctBuf, {volTrackRect_.right() + 6.0f, popY, popX + popW - volTrackRect_.right() - 10.0f, popH},
         {11.5f, DWRITE_FONT_WEIGHT_MEDIUM, true}, draggingVol_ ? theme::ink : theme::ink2, TextAlign::Trailing);
}

bool StageView::overlayContains(float x, float y) const {
  if (!volPopupOpen_) return false;
  return volPopupRect_.contains(x, y) || volBtnRect_.contains(x, y);
}

bool StageView::overlayMouseDown(float x, float y) {
  if (!volPopupOpen_) return false;
  if (volPopupRect_.contains(x, y)) {
    if (volMuteRect_.contains(x, y) && h_.audio) {
      bool curMuted = h_.audio->muted() || h_.audio->playtestVolume() <= 0.005f;
      if (curMuted) {
        h_.audio->setMuted(false);
        if (h_.audio->playtestVolume() <= 0.005f) h_.audio->setPlaytestVolume(std::clamp(lastNonZeroVol_, 0.2f, 1.0f));
      } else {
        lastNonZeroVol_ = h_.audio->playtestVolume();
        h_.audio->setMuted(true);
      }
      if (h_.onVolumeChanged) h_.onVolumeChanged();
      if (h_.invalidate) h_.invalidate();
      return true;
    }
    RectF sliderHit{volTrackRect_.x - 6.0f, volPopupRect_.y, volTrackRect_.w + 12.0f, volPopupRect_.h};
    if (sliderHit.contains(x, y)) {
      draggingVol_ = true;
      applyVolumeFromX(x);
      return true;
    }
    return true;
  }
  if (volBtnRect_.contains(x, y)) {
    volPopupOpen_ = false;
    if (h_.invalidate) h_.invalidate();
    return true;
  }
  // Clicked outside popover -> dismiss
  volPopupOpen_ = false;
  if (h_.invalidate) h_.invalidate();
  return false;
}

void StageView::paint(const RectF& bounds, float mouseX, float mouseY) {
  bounds_ = bounds;
  if (!h_.gfx || !h_.doc || !h_.doc->isOpen()) return;
  if (expanded_) {
    // Draw quiet placeholder in dock while theater modal is open so hits stay cleanly in theater.
    h_.gfx->fillRect(bounds, theme::paper2);
    h_.gfx->line(bounds.x + 0.5f, bounds.y, bounds.x + 0.5f, bounds.bottom(), theme::rule);
    h_.gfx->text(tx("확대 게임 화면이 열려 있습니다."), bounds, {13.0f}, theme::muted, TextAlign::Center);
    return;
  }

  hits_.clear();
  tickPlaytest();

  // Trigger animation replay whenever selection changes
  std::string curSel = h_.graph ? h_.graph->primary() : "";
  if (curSel != lastSelId_) {
    lastSelId_ = curSel;
    stagePreviewScreen_.clear();
    animReplaySec_ = AnimNowSec();
  }

  Gfx& g = *h_.gfx;
  g.fillRect(bounds, theme::paper2);
  g.line(bounds.x + 0.5f, bounds.y, bounds.x + 0.5f, bounds.bottom(), theme::rule);
  g.line(bounds.x, bounds.bottom() - 0.5f, bounds.right(), bounds.bottom() - 0.5f, theme::rule);

  // ---- Top Bar (progressive icon-only cascade so zero buttons/labels ever overlap)
  RectF bar{bounds.x, bounds.y, bounds.w, kBarH};
  g.fillRect(bar, theme::paper3);
  g.line(bar.x, bar.bottom() - 0.5f, bar.right(), bar.bottom() - 0.5f, theme::rule);

  std::wstring lblStage = tx("화면 편집");
  std::wstring lblPlay = tx("플레이테스트");
  std::wstring lblTitle = tx("타이틀부터");
  std::wstring lblExpand = tx("크게 보기");
  TextStyle stBold{12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
  TextStyle stMed{12.0f, DWRITE_FONT_WEIGHT_MEDIUM};
  float wStageFull = g.measure(lblStage, stBold) + 28.0f;
  float wPlayFull = g.measure(lblPlay, stBold) + 28.0f;
  float wTitleFull = g.measure(lblTitle, stBold) + 28.0f;
  float wExpandFull = g.measure(lblExpand, stMed) + 26.0f;
  float wRestart = (mode_ == Mode::Play) ? (26.0f + 5.0f) : 0.0f;

  bool iconTitle = false;
  bool iconExpand = false;
  bool iconMode = false;
  float availBarW = std::max(0.0f, bar.w - 20.0f);
  auto neededBarW = [&]() {
    float lw = (iconMode ? 28.0f : wStageFull) + 5.0f + (iconMode ? 28.0f : wPlayFull) + 5.0f + (iconTitle ? 28.0f : wTitleFull);
    float rw = (iconExpand ? 28.0f : wExpandFull) + 5.0f + 26.0f + wRestart;
    return lw + 10.0f + rw;
  };
  if (neededBarW() > availBarW) iconTitle = true;
  if (neededBarW() > availBarW) iconExpand = true;
  if (neededBarW() > availBarW) iconMode = true;

  std::wstring barTip;
  RectF barTipAnchor{};
  auto setBarTip = [&](const RectF& r, const std::wstring& tip) {
    if (!tip.empty() && r.contains(mouseX, mouseY)) {
      barTip = tip;
      barTipAnchor = r;
    }
  };

  g.pushClip(bar);
  float x = bar.x + 10;
  auto leftBtn = [&](const std::wstring& lbl, Glyph glyph, bool active, bool iconOnly, std::function<void()> act) {
    float w = iconOnly ? 28.0f : (g.measure(lbl, {12.0f, active ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM}) + 28.0f);
    RectF r{x, bar.y + 5, w, 24};
    DrawButtonPill(g, r, lbl, glyph, active, false, r.contains(mouseX, mouseY), iconOnly);
    if (iconOnly) setBarTip(r, lbl);
    addHit(r, std::move(act));
    x += w + 5;
  };
  leftBtn(lblStage, Glyph::Eye, mode_ == Mode::Stage, iconMode, [this] { setMode(Mode::Stage); });
  leftBtn(lblPlay, Glyph::Play, mode_ == Mode::Play && !(hasPlay_ && play_.showingTitle), iconMode, [this] { setMode(Mode::Play); });
  leftBtn(lblTitle, Glyph::Flag, mode_ == Mode::Play && hasPlay_ && play_.showingTitle, iconTitle || iconMode, [this] { playFromTitle(); });

  // Right cluster
  float rx = bar.right() - 10;
  {
    float w = iconExpand ? 28.0f : wExpandFull;
    RectF r{rx - w, bar.y + 5, w, 24};
    DrawButtonPill(g, r, lblExpand, Glyph::Maximize, false, true, r.contains(mouseX, mouseY), iconExpand);
    if (iconExpand) setBarTip(r, lblExpand);
    addHit(r, [this] { setExpanded(true); });
    rx -= w + 5;
  }
  paintVolumeButton(rx, bar.y + 5, 24, mouseX, mouseY);
  if (!volPopupOpen_) setBarTip(volBtnRect_, tx("음량 조절"));
  if (mode_ == Mode::Play) {
    RectF r{rx - 26, bar.y + 5, 26, 24};
    bool hv = r.contains(mouseX, mouseY);
    g.fillRound(r, 6, hv ? theme::paper4 : theme::paper2);
    g.strokeRound(r, 6, hv ? theme::ruleStrong : theme::rule);
    DrawGlyph(g, Glyph::RotateCcw, r.x + 13, r.y + 12, 13, hv ? theme::ink : theme::ink2);
    setBarTip(r, tx("처음부터 다시 플레이"));
    addHit(r, [this] { startPlaytest("", false); });
  }
  g.popClip();

  // ---- Stage + Live Variable Chips
  SimState snap = (mode_ == Mode::Play && hasPlay_) ? play_ : buildStageSnapshot(curSel);
  bool shareStrip = mode_ == Mode::Play && (spectating_ || canShare_);
  float varBarH = (mode_ == Mode::Play && (!snap.vars.empty() || shareStrip)) ? 30.0f : 0.0f;
  RectF area{bounds.x + 10, bar.bottom() + 8, bounds.w - 20, std::max(40.0f, bounds.h - kBarH - 16 - varBarH)};
  if (mode_ == Mode::Play && spectating_ && !hasPlay_) {
    g.text(tx("{0}님의 화면을 기다리는 중입니다...", {spectateHost_}), area, {13.0f}, theme::muted, TextAlign::Center);
  } else {
    paintViewport(area, snap, false, mouseX, mouseY);
  }

  float chipsRight = bounds.right() - 10;
  if (shareStrip) {
    RectF strip{bounds.x + 10, bounds.bottom() - 30, bounds.w - 20, 28};
    paintShareStrip(strip, mouseX, mouseY);
    if (spectating_) chipsRight = bounds.x;  // the banner uses the whole strip
    else if (canShare_) chipsRight = hits_.back().rect.x - 8;
  }
  if (varBarH > 0.0f && !snap.vars.empty() && chipsRight > bounds.x + 40) {
    float vx = bounds.x + 10, vy = bounds.bottom() - 27;
    g.pushClip({bounds.x + 8, vy - 2, chipsRight - bounds.x - 8, 24});
    for (const auto& kv : snap.vars) {
      std::wstring k = W(kv.first), v = W(JsonToString(kv.second));
      float kw = g.measure(k, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true});
      float vw = g.measure(v, {11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true});
      float cw = kw + vw + 18;
      if (vx + cw > chipsRight) break;
      RectF chip{vx, vy, cw, 20};
      g.fillRound(chip, 4, theme::paper);
      g.strokeRound(chip, 4, theme::rule);
      g.text(k, {chip.x + 6, chip.y, kw + 2, chip.h}, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::accent2);
      g.text(v, {chip.x + 12 + kw, chip.y, vw + 2, chip.h}, {11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true}, theme::accent);
      vx += cw + 6;
    }
    g.popClip();
  }

  // Hover tooltip for icon-only top bar controls (floats cleanly below bar)
  if (!barTip.empty() && !volPopupOpen_) {
    TextStyle tst{11.5f, DWRITE_FONT_WEIGHT_MEDIUM};
    float tw = g.measure(barTip, tst) + 16.0f;
    float txPos = std::clamp(barTipAnchor.x + barTipAnchor.w * 0.5f - tw * 0.5f, bounds.x + 8.0f,
                             std::max(bounds.x + 8.0f, bounds.right() - tw - 8.0f));
    RectF tr{txPos, barTipAnchor.bottom() + 6.0f, tw, 24.0f};
    g.fillRound({tr.x, tr.y + 2.0f, tr.w, tr.h}, 6.0f, 0x44000000);
    g.fillRound(tr, 6.0f, theme::paper4);
    g.strokeRound({tr.x + 0.5f, tr.y + 0.5f, tr.w - 1.0f, tr.h - 1.0f}, 6.0f, theme::ruleStrong);
    g.text(barTip, tr, tst, theme::ink, TextAlign::Center);
  }
}

void StageView::paintTheater(float viewW, float viewH, float mouseX, float mouseY) {
  if (!expanded_ || !h_.gfx || !h_.doc || !h_.doc->isOpen()) return;
  hits_.clear();
  tickPlaytest();

  Gfx& g = *h_.gfx;
  g.fillRect({0, 0, viewW, viewH}, 0xD406080B);

  float maxW = std::min(1220.0f, viewW - 48);
  float topBarH = 42.0f;
  float availH = viewH - 48 - topBarH - 12;
  float boxW = std::min(maxW, availH * (16.0f / 9.0f));
  float boxH = boxW * (9.0f / 16.0f);
  float ox = (viewW - boxW) / 2;
  float oy = (viewH - (topBarH + 12 + boxH)) / 2;

  // Header row (buttons first so title width never collides with controls)
  float rx = ox + boxW;
  auto hdrBtn = [&](const std::wstring& lbl, Glyph glyph, bool primary, std::function<void()> act) {
    float w = g.measure(lbl, {13.0f, primary ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM}) + 32;
    RectF r{rx - w, oy + 7, w, 28};
    DrawButtonPill(g, r, lbl, glyph, primary, false, r.contains(mouseX, mouseY), false);
    addHit(r, std::move(act));
    rx -= w + 8;
  };
  hdrBtn(tx("닫기"), Glyph::Close, false, [this] { setExpanded(false); });
  hdrBtn(tx("처음부터 플레이"), Glyph::Play, true, [this] {
    mode_ = Mode::Play;
    startPlaytest("", false);
  });
  hdrBtn(tx("타이틀부터"), Glyph::Flag, false, [this] {
    mode_ = Mode::Play;
    startPlaytest("", true);
  });
  paintVolumeButton(rx, oy + 7, 28, mouseX, mouseY);

  std::wstring title = W(h_.doc->json()["settings"]["gameTitle"].str()) + L" — " + tx("확대 게임 화면");
  float titleW = std::max(0.0f, rx - ox - 10.0f);
  if (titleW > 40.0f) g.text(title, {ox, oy, titleW, topBarH}, {15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);

  std::string curSel = h_.graph ? h_.graph->primary() : "";
  SimState snap = (mode_ == Mode::Play && hasPlay_) ? play_ : buildStageSnapshot(curSel);
  paintViewport({ox, oy + topBarH + 10, boxW, boxH}, snap, true, mouseX, mouseY);
  paintOverlay(viewW, viewH, mouseX, mouseY);
}

void StageView::syncEditor() {
  if (inputBoxVisible_ && h_.editor && h_.editor->active() && h_.editor->key() == "stage:input") {
    h_.editor->place(inputBoxRect_, stageRect_);
  }
}

// ---------------------------------------------------------------------------------------------------
// Input

bool StageView::fireHit(float x, float y) {
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
    if (it->rect.contains(x, y)) {
      auto fn = it->act;
      fn();
      if (h_.invalidate) h_.invalidate();
      return true;
    }
  }
  return false;
}

bool StageView::mouseDown(float x, float y) {
  if (volPopupOpen_ && overlayMouseDown(x, y)) return true;
  if (!expanded_ && !bounds_.contains(x, y)) return false;
  if (fireHit(x, y)) return true;
  if (spectating_) return true;  // only the host operates a shared playtest

  if (mode_ == Mode::Play && hasPlay_) {
    if (play_.showingTitle) {
      for (const auto& th : titleHits_) {
        if (th.first.contains(x, y)) {
          if (th.second == "start") startPlaytest("", false);
          return true;
        }
      }
      return expanded_;
    }
    if (play_.hasChoices) {
      for (const auto& ch : choiceHits_) {
        if (ch.first.contains(x, y) && ch.second >= 0 && ch.second < static_cast<int>(play_.choices.size())) {
          selectChoice(play_.choices[static_cast<size_t>(ch.second)].handleId);
          return true;
        }
      }
      return expanded_;
    }
    if (stageRect_.contains(x, y) && !play_.hasInput && play_.videoPath.empty() && play_.ended.empty() &&
        !play_.activePluginCalled && !(!play_.activePluginScreen.empty() && play_.activePluginModal)) {
      advanceDialogue();
      return true;
    }
    if (expanded_ && !stageRect_.contains(x, y)) {
      setExpanded(false);
      return true;
    }
    return expanded_;
  }

  // Stage edit mode: resize handle or character drag
  const Json* editNode = nullptr;
  std::string editCharId;
  if (!expanded_ && isEditableNode(editNode, editCharId)) {
    if (resizeHandleRect_.w > 0 && resizeHandleRect_.contains(x, y)) {
      resizingChar_ = true;
      resizeStartY_ = y;
      resizeStartScale_ = NumOr((*editNode)["data"]["scale"], 1.0);
      h_.doc->breakMerge();
      return true;
    }
    if (editableCharRect_.w > 0 && editableCharRect_.contains(x, y)) {
      draggingChar_ = true;
      h_.doc->breakMerge();
      return true;
    }
  }
  if (expanded_ && !stageRect_.contains(x, y)) {
    setExpanded(false);
    return true;
  }
  return true;
}

bool StageView::mouseMove(float x, float y) {
  if (draggingVol_) {
    applyVolumeFromX(x);
    return true;
  }
  if (resizingChar_ || draggingChar_) {
    const Json* editNode = nullptr;
    std::string editCharId;
    if (!isEditableNode(editNode, editCharId) || stageRect_.w <= 0 || stageRect_.h <= 0) return true;
    std::string nid = (*editNode)["id"].str();
    if (resizingChar_) {
      double dy = (resizeStartY_ - y) / std::max(80.0, static_cast<double>(stageRect_.h) * 0.6);
      double ns = std::clamp(std::round((resizeStartScale_ + dy) * 20.0) / 20.0, 0.2, 2.5);
      h_.doc->pushHistory("stage:" + nid + ":scale");
      if (Json* n = FindNodeMut(h_.doc->json(), nid)) n->find("data")->set("scale", Json::Number(ns));
    } else if (draggingChar_) {
      double xa = std::clamp<double>((x - stageRect_.x) / stageRect_.w, 0.0, 1.0);
      double ya = std::clamp<double>((y - stageRect_.y) / stageRect_.h + 0.35, 0.2, 1.25);
      xa = std::round(xa * 100.0) / 100.0;
      ya = std::round(ya * 100.0) / 100.0;
      h_.doc->pushHistory("stage:" + nid + ":pos");
      if (Json* n = FindNodeMut(h_.doc->json(), nid)) {
        Json* dd = n->find("data");
        dd->set("positionPreset", Json::String("custom"));
        dd->set("xalign", Json::Number(xa));
        dd->set("yalign", Json::Number(ya));
      }
    }
    h_.doc->markDirty();
    if (h_.changed) h_.changed();
    if (h_.invalidate) h_.invalidate();
    return true;
  }

  int nextChoice = -1;
  for (const auto& ch : choiceHits_)
    if (ch.first.contains(x, y)) nextChoice = ch.second;
  hoveredChoice_ = nextChoice;

  std::string nextTitle;
  for (const auto& th : titleHits_)
    if (th.first.contains(x, y)) nextTitle = th.second;
  hoveredTitleAction_ = nextTitle;

  return expanded_ || bounds_.contains(x, y);
}

bool StageView::mouseUp(float, float) {
  if (draggingVol_) {
    draggingVol_ = false;
    if (h_.onVolumeChanged) h_.onVolumeChanged();
    if (h_.invalidate) h_.invalidate();
    return true;
  }
  if (draggingChar_ || resizingChar_) {
    draggingChar_ = false;
    resizingChar_ = false;
    if (h_.doc) h_.doc->breakMerge();
    return true;
  }
  return false;
}

bool StageView::wheel(float x, float y, float delta) {
  bool overVol = (volPopupOpen_ && volPopupRect_.contains(x, y)) || (volBtnRect_.w > 0.0f && volBtnRect_.contains(x, y));
  if (overVol && h_.audio) {
    float cur = h_.audio->muted() ? 0.0f : h_.audio->playtestVolume();
    float next = std::clamp(std::round((cur + (delta > 0 ? 0.05f : -0.05f)) * 100.0f) / 100.0f, 0.0f, 1.0f);
    if (next > 0.005f) {
      lastNonZeroVol_ = next;
      h_.audio->setMuted(false);
      h_.audio->setPlaytestVolume(next);
    } else {
      h_.audio->setPlaytestVolume(0.0f);
      h_.audio->setMuted(true);
    }
    if (h_.onVolumeChanged) h_.onVolumeChanged();
    if (h_.invalidate) h_.invalidate();
    return true;
  }
  if (!bounds_.contains(x, y) || expanded_) return false;
  const Json* editNode = nullptr;
  std::string editCharId;
  if (isEditableNode(editNode, editCharId) && stageRect_.contains(x, y)) {
    std::string nid = (*editNode)["id"].str();
    double cur = NumOr((*editNode)["data"]["scale"], 1.0);
    double step = delta > 0 ? 0.05 : -0.05;
    double ns = std::clamp(std::round((cur + step) * 20.0) / 20.0, 0.2, 2.5);
    h_.doc->pushHistory("stage:" + nid + ":scale");
    if (Json* n = FindNodeMut(h_.doc->json(), nid)) n->find("data")->set("scale", Json::Number(ns));
    h_.doc->markDirty();
    if (h_.changed) h_.changed();
    if (h_.invalidate) h_.invalidate();
    return true;
  }
  return true;
}

bool StageView::key(UINT vk) {
  if (volPopupOpen_ && vk == VK_ESCAPE) {
    volPopupOpen_ = false;
    if (h_.invalidate) h_.invalidate();
    return true;
  }
  if (expanded_ && vk == VK_ESCAPE) {
    setExpanded(false);
    return true;
  }
  if (!spectating_ && mode_ == Mode::Play && hasPlay_ && !play_.hasInput && !play_.showingTitle && !play_.hasChoices && play_.videoPath.empty() && play_.ended.empty()) {
    if (vk == VK_SPACE || vk == VK_RETURN) {
      advanceDialogue();
      return true;
    }
  }
  return false;
}

// ---------------------------------------------------------------------------------------------------
// Shared playtest view. The host serialises its SimState; viewers mirror it and cannot operate it.
// Times are sent as ages so each machine's own animation clock can be used.

Json StageView::exportPlayState(bool withTiming) const {
  Json j = Json::Object();
  if (mode_ != Mode::Play || !hasPlay_) return j;
  const SimState& s = play_;
  double now = AnimNowSec();
  auto str = [&](const char* k, const std::string& v) { j.set(k, Json::String(v)); };
  j.set("showingTitle", Json::Bool(s.showingTitle));
  str("bgId", s.bgId);
  str("bgColor", s.bgColor);
  str("bgTransition", s.bgTransition);
  if (withTiming) j.set("bgAge", Json::Number(now - s.bgStartSec));
  Json order = Json::Array();
  for (const std::string& c : s.charOrder) order.push(Json::String(c));
  j.set("charOrder", std::move(order));
  Json chars = Json::Object();
  for (const auto& [key, c] : s.chars) {
    Json o = Json::Object();
    o.set("characterId", Json::String(c.characterId));
    o.set("spriteId", Json::String(c.spriteId));
    o.set("xalign", Json::Number(c.xalign));
    o.set("yalign", Json::Number(c.yalign));
    o.set("flipX", Json::Bool(c.flipX));
    o.set("scale", Json::Number(c.scale));
    o.set("animType", Json::String(c.animType));
    o.set("animRepeat", Json::Number(c.animRepeat));
    o.set("animDuration", Json::Number(c.animDuration));
    if (withTiming) o.set("animAge", Json::Number(now - c.animStartSec));
    chars.set(key, std::move(o));
  }
  j.set("chars", std::move(chars));
  str("uiPresetId", s.uiPresetId);
  Json vars = Json::Object();
  for (const auto& [k, v] : s.vars) vars.set(k, v);
  j.set("vars", std::move(vars));
  str("bgmId", s.bgmId);
  str("speakerId", s.speakerId);
  str("dialogueText", s.dialogueText);
  j.set("rawText", Json::Bool(s.rawText));
  str("lineFont", s.lineFont);
  j.set("nvlMode", Json::Bool(s.nvlMode));
  j.set("hasChoices", Json::Bool(s.hasChoices));
  Json choices = Json::Array();
  for (const SimChoice& c : s.choices) {
    Json o = Json::Object();
    o.set("id", Json::String(c.id));
    o.set("text", Json::String(c.text));
    o.set("handleId", Json::String(c.handleId));
    choices.push(std::move(o));
  }
  j.set("choices", std::move(choices));
  j.set("hasInput", Json::Bool(s.hasInput));
  Json input = Json::Object();
  input.set("prompt", Json::String(s.input.prompt));
  input.set("variable", Json::String(s.input.variable));
  input.set("defaultValue", Json::String(s.input.defaultValue));
  input.set("maxLength", Json::Number(s.input.maxLength));
  j.set("input", std::move(input));
  str("videoPath", s.videoPath);
  str("notifyMsg", s.notifyMsg);
  str("stageShake", s.stageShake);
  if (withTiming) j.set("shakeAge", Json::Number(now - s.shakeStartSec));
  j.set("stageFlash", Json::Bool(s.stageFlash));
  if (withTiming) j.set("flashAge", Json::Number(now - s.flashStartSec));
  j.set("stageZoom", Json::Number(s.stageZoom));
  str("ended", s.ended);
  str("currentNodeId", s.currentNodeId);
  str("activePluginScreen", s.activePluginScreen);
  j.set("activePluginCalled", Json::Bool(s.activePluginCalled));
  j.set("activePluginModal", Json::Bool(s.activePluginModal));
  Json args = Json::Object();
  for (const auto& [k, v] : s.activePluginArgs) args.set(k, Json::String(v));
  j.set("activePluginArgs", std::move(args));
  return j;
}

void StageView::startSpectating(const std::wstring& hostName) {
  stopMedia();
  spectating_ = true;
  spectateHost_ = hostName;
  mode_ = Mode::Play;
  hasPlay_ = false;  // shows nothing until the host's first state arrives
  if (h_.editor && h_.editor->active() && h_.editor->key() == "stage:input") h_.editor->end();
  if (h_.invalidate) h_.invalidate();
}

void StageView::stopSpectating() {
  if (!spectating_) return;
  spectating_ = false;
  spectateHost_.clear();
  stopMedia();
  hasPlay_ = false;
  mode_ = Mode::Stage;
  if (h_.invalidate) h_.invalidate();
}

void StageView::applyRemotePlayState(const Json& j) {
  if (!spectating_ || !j.isObject() || !h_.doc || !h_.doc->isOpen()) return;
  double now = AnimNowSec();
  const SimState prev = play_;
  bool hadPlay = hasPlay_;
  SimState s;
  auto num = [](const Json& v, double fb) { return v.isNumber() ? v.asNumber() : fb; };
  s.showingTitle = j["showingTitle"].asBool();
  s.bgId = j["bgId"].str();
  s.bgColor = j["bgColor"].str("#111827");
  s.bgTransition = j["bgTransition"].str("none");
  s.bgStartSec = (hadPlay && prev.bgId == s.bgId) ? prev.bgStartSec : now - num(j["bgAge"], 0.0);
  for (const Json& c : j["charOrder"].items()) s.charOrder.push_back(c.str());
  for (const auto& [key, o] : j["chars"].members()) {
    ActiveChar c;
    c.characterId = o["characterId"].str();
    c.spriteId = o["spriteId"].str();
    c.xalign = num(o["xalign"], 0.5);
    c.yalign = num(o["yalign"], 1.0);
    c.flipX = o["flipX"].asBool();
    c.scale = num(o["scale"], 1.0);
    c.animType = o["animType"].str();
    c.animRepeat = static_cast<int>(num(o["animRepeat"], 1));
    c.animDuration = num(o["animDuration"], 0.25);
    auto old = prev.chars.find(key);
    bool sameAnim = hadPlay && old != prev.chars.end() && old->second.animType == c.animType;
    c.animStartSec = sameAnim ? old->second.animStartSec : now - num(o["animAge"], 0.0);
    s.chars[key] = std::move(c);
  }
  s.uiPresetId = j["uiPresetId"].str();
  for (const auto& [k, v] : j["vars"].members()) s.vars[k] = v;
  s.bgmId = j["bgmId"].str();
  s.speakerId = j["speakerId"].str();
  s.dialogueText = j["dialogueText"].str();
  s.rawText = j["rawText"].asBool();
  s.lineFont = j["lineFont"].str();
  s.nvlMode = j["nvlMode"].asBool();
  s.hasChoices = j["hasChoices"].asBool();
  for (const Json& o : j["choices"].items()) s.choices.push_back({o["id"].str(), o["text"].str(), o["handleId"].str()});
  s.hasInput = j["hasInput"].asBool();
  s.input.prompt = j["input"]["prompt"].str();
  s.input.variable = j["input"]["variable"].str();
  s.input.defaultValue = j["input"]["defaultValue"].str();
  s.input.maxLength = static_cast<int>(num(j["input"]["maxLength"], 16));
  s.videoPath = j["videoPath"].str();
  s.notifyMsg = j["notifyMsg"].str();
  s.stageShake = j["stageShake"].str();
  s.shakeStartSec = now - num(j["shakeAge"], 0.0);
  s.stageFlash = j["stageFlash"].asBool();
  s.flashStartSec = now - num(j["flashAge"], 0.0);
  s.stageZoom = num(j["stageZoom"], 1.0);
  s.ended = j["ended"].str();
  s.currentNodeId = j["currentNodeId"].str();
  s.activePluginScreen = j["activePluginScreen"].str();
  s.activePluginCalled = j["activePluginCalled"].asBool();
  s.activePluginModal = j["activePluginModal"].asBool();
  for (const auto& [k, v] : j["activePluginArgs"].members()) s.activePluginArgs[k] = v.str();

  // Typewriter restarts for a new line; choices and prompts show in full like on the host.
  bool newLine = !hadPlay || s.dialogueText != prev.dialogueText || s.currentNodeId != prev.currentNodeId;
  if (s.hasChoices) {
    visibleChars_ = totalChars_ = 999999;
  } else if (newLine) {
    totalChars_ = ParseRichDialogue(s.dialogueText, s.rawText, s.vars, 999999).plain.size();
    visibleChars_ = 0;
    lastCharSec_ = now;
  }
  if (h_.audio && s.bgmId != prev.bgmId) {
    if (!s.bgmId.empty()) playBgmId(s.bgmId, 0.8f, true);
    else h_.audio->stopPlaytest();
  }
  if (s.videoPath != activeVideoPath_) {
    video_.stop();
    activeVideoPath_ = s.videoPath;
    if (!s.videoPath.empty()) video_.open(h_.doc->assetPath(s.videoPath), h_.audio, false, true);
  }
  play_ = std::move(s);
  hasPlay_ = true;
  mode_ = Mode::Play;
  if (h_.invalidate) h_.invalidate();
}

void StageView::paintShareStrip(const RectF& strip, float mouseX, float mouseY) {
  Gfx& g = *h_.gfx;
  TextStyle st{12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
  if (spectating_) {
    std::wstring lbl = tx("나가기");
    float w = g.measure(lbl, st) + 34.0f;
    RectF btn{strip.right() - w, strip.y + 2, w, 24};
    DrawButtonPill(g, btn, lbl, Glyph::Close, false, false, btn.contains(mouseX, mouseY), false);
    addHit(btn, [this] {
      if (onLeaveSpectate) onLeaveSpectate();
    });
    DrawGlyph(g, Glyph::Eye, strip.x + 8, strip.y + 14, 13, theme::accent);
    g.text(tx("{0}님의 플레이테스트를 함께 보는 중 · 조작은 {0}님만 할 수 있습니다", {spectateHost_}),
           {strip.x + 20, strip.y, btn.x - strip.x - 28, 28}, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink2);
    return;
  }
  if (!canShare_) return;
  std::wstring lbl = sharing_ ? tx("함께 보기 종료 ({0}명 시청 중)", {std::to_wstring(shareViewers_)}) : tx("함께 보기");
  float w = g.measure(lbl, st) + 34.0f;
  RectF btn{strip.right() - w, strip.y + 2, w, 24};
  DrawButtonPill(g, btn, lbl, sharing_ ? Glyph::Close : Glyph::Eye, !sharing_, false, btn.contains(mouseX, mouseY), false);
  addHit(btn, [this] {
    if (onShareToggle) onShareToggle();
  });
}
