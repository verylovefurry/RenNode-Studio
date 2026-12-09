#include "StageSim.h"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <unordered_map>

#include "Js.h"

namespace stagesim {

namespace {

// Hard limits so a malformed or huge project can never stall a repaint.
constexpr int kMaxCalleeSteps = 4000;
constexpr int kMaxCallDepth = 16;

double NumOr(const Json& j, double fallback) { return j.isNumber() ? j.asNumber() : fallback; }

std::string Trimmed(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}

void PutChar(SimState& st, const ActiveChar& ac) {
  if (!st.chars.count(ac.characterId)) st.charOrder.push_back(ac.characterId);
  st.chars[ac.characterId] = ac;
}

void RemoveChar(SimState& st, const std::string& cid) {
  st.chars.erase(cid);
  st.charOrder.erase(std::remove(st.charOrder.begin(), st.charOrder.end(), cid), st.charOrder.end());
}

const Json* FindCharById(const Json& project, const std::string& id) {
  if (id.empty()) return nullptr;
  for (const Json& c : project["characters"].items())
    if (c["id"].str() == id) return &c;
  return nullptr;
}

std::string FirstSpriteId(const Json& ch) { return ch["sprites"].size() ? ch["sprites"][0]["id"].str() : ""; }

// The story graph as the compiled game runs it: only the lines a node really follows (first plain line,
// one line per if/menu branch) plus the label/script links of jump, call and scriptSwitch nodes. Memo
// nodes are not part of the story, like in the compiler.
struct Flow {
  struct Out {
    std::string handle;
    size_t target;
  };
  const Json& project;
  std::vector<const Json*> nodes;
  std::unordered_map<std::string, size_t> index;
  std::vector<std::vector<Out>> outs;  // every line from a node, in project order
  std::vector<std::vector<size_t>> succ;
  std::vector<std::vector<size_t>> pred;
  std::unordered_map<std::string, std::string> labelByName, labelById, scriptStartById;
  std::string mainEntry;

  explicit Flow(const Json& p) : project(p) {
    for (const Json& n : p["nodes"].items()) {
      std::string id = n["id"].str();
      std::string type = n["type"].str();
      if (id.empty() || type == "memo" || index.count(id)) continue;
      index[id] = nodes.size();
      nodes.push_back(&n);
      if (type == "start") {
        labelByName.emplace(n["data"]["labelName"].str(), id);
        labelById.emplace(id, id);
        if (mainEntry.empty() && n["data"]["isEntry"].asBool()) mainEntry = id;
      } else if (type == "scriptStart") {
        scriptStartById.emplace(n["scriptId"].str(), id);
      }
    }
    outs.resize(nodes.size());
    succ.resize(nodes.size());
    pred.resize(nodes.size());
    for (const Json& e : p["edges"].items()) {
      auto s = index.find(e["source"].str());
      auto t = index.find(e["target"].str());
      if (s != index.end() && t != index.end()) outs[s->second].push_back({e["sourceHandle"].str(), t->second});
    }
    auto link = [&](size_t a, const std::string& targetId) {
      auto t = index.find(targetId);
      if (t == index.end() || std::find(succ[a].begin(), succ[a].end(), t->second) != succ[a].end()) return;
      succ[a].push_back(t->second);
      pred[t->second].push_back(a);
    };
    for (size_t i = 0; i < nodes.size(); ++i) {
      const Json& n = *nodes[i];
      std::string type = n["type"].str();
      if (type == "choice") {
        for (const Json& o : n["data"]["options"].items()) link(i, next(i, "opt-" + o["id"].str()));
      } else if (type == "if") {
        link(i, next(i, "true"));
        link(i, next(i, "false"));
      } else if (type == "jump" || type == "scriptSwitch") {
        link(i, linkTargetOf(n));
      } else if (type == "call") {
        link(i, linkTargetOf(n));
        link(i, next(i, ""));
      } else if (type != "end") {
        link(i, next(i, ""));
      }
    }
  }

  const Json* node(const std::string& id) const {
    auto it = index.find(id);
    return it == index.end() ? nullptr : nodes[it->second];
  }

  // The compiler's getNextTarget: the line from that handle, or the first plain line (else the first line).
  std::string next(size_t i, const std::string& handle) const {
    const std::vector<Out>& o = outs[i];
    if (!handle.empty()) {
      for (const Out& e : o)
        if (e.handle == handle) return (*nodes[e.target])["id"].str();
      return "";
    }
    for (const Out& e : o)
      if (e.handle.empty()) return (*nodes[e.target])["id"].str();
    return o.empty() ? "" : (*nodes[o[0].target])["id"].str();
  }
  std::string next(const std::string& id, const std::string& handle) const {
    auto it = index.find(id);
    return it == index.end() ? "" : next(it->second, handle);
  }

  // Start node of a label, matched like the playtest (label name) with the compiler's id fallback.
  std::string labelStart(const std::string& label) const {
    if (label.empty()) return "";
    auto it = labelByName.find(label);
    if (it != labelByName.end()) return it->second;
    it = labelById.find(label);
    return it != labelById.end() ? it->second : "";
  }

  // Like the playtest's scriptSwitch: the first script continues at the entry label.
  std::string scriptEntry(const std::string& scriptId) const {
    bool isMain = project["scripts"].size() && project["scripts"][0]["id"].str() == scriptId;
    if (isMain) return mainEntry;
    auto it = scriptStartById.find(scriptId);
    return it != scriptStartById.end() ? it->second : "";
  }

  // Where a jump/call/scriptSwitch node transfers control (not its plain outgoing line).
  std::string linkTargetOf(const Json& n) const {
    std::string type = n["type"].str();
    if (type == "jump" || type == "call") return labelStart(n["data"]["targetLabel"].str());
    if (type == "scriptSwitch") return scriptEntry(n["data"]["targetScriptId"].str());
    return "";
  }
};

// Shortest story route to the target, as node indexes (see FindStoryPath).
std::vector<size_t> StoryPathIdx(const Flow& f, const std::string& targetId) {
  auto tIt = f.index.find(targetId);
  if (tIt == f.index.end()) return {};
  const size_t n = f.nodes.size();
  const size_t kNone = static_cast<size_t>(-1);
  // Breadth-first search backwards from the target: dist = steps to the target, next = the hop toward it.
  std::vector<size_t> dist(n, kNone), next(n, kNone);
  std::deque<size_t> queue{tIt->second};
  dist[tIt->second] = 0;
  while (!queue.empty()) {
    size_t cur = queue.front();
    queue.pop_front();
    for (size_t p : f.pred[cur]) {
      if (dist[p] != kNone) continue;
      dist[p] = dist[cur] + 1;
      next[p] = cur;
      queue.push_back(p);
    }
  }
  // Prefer the real story start; otherwise the beginning of the longest chain that leads here.
  size_t root = kNone;
  auto entry = f.index.find(FindEntryNodeId(f.project));
  if (entry != f.index.end() && dist[entry->second] != kNone) {
    root = entry->second;
  } else {
    int bestScore = -1;
    for (size_t i = 0; i < n; ++i) {
      if (dist[i] == kNone) continue;
      std::string type = (*f.nodes[i])["type"].str();
      int score = (f.pred[i].empty() ? 2 : 0) + (type == "start" || type == "scriptStart" ? 1 : 0);
      if (root == kNone || score > bestScore || (score == bestScore && dist[i] > dist[root])) {
        root = i;
        bestScore = score;
      }
    }
  }
  std::vector<size_t> path;
  for (size_t cur = root; cur != kNone && path.size() <= n; cur = next[cur]) path.push_back(cur);
  return path;
}

// Runs a called label to its return without pausing: lines are followed, conditions evaluated against the
// replayed variables, menus take their first available option. Used for calls the story path steps over.
void RunCallee(const Flow& f, const std::string& startId, SimState& st, int depth, int& budget) {
  if (depth > kMaxCallDepth) return;
  ApplyOptions opt;
  opt.assignInputDefault = true;
  std::string cur = startId;
  while (!cur.empty() && budget-- > 0) {
    const Json* n = f.node(cur);
    if (!n) return;
    std::string type = (*n)["type"].str();
    const Json& d = (*n)["data"];
    ApplyNodeState(f.project, *n, st, opt);
    if (type == "end") return;
    if (type == "if") {
      cur = f.next(cur, EvalCondition(d["condition"], st.vars) ? "true" : "false");
    } else if (type == "choice") {
      std::string target;
      for (const Json& o : d["options"].items()) {
        if (o["hasCondition"].asBool() && o["condition"].isObject() && !EvalCondition(o["condition"], st.vars)) continue;
        target = f.next(cur, "opt-" + o["id"].str());
        if (!target.empty()) break;
      }
      cur = target;
    } else if (type == "jump" || type == "scriptSwitch") {
      cur = f.linkTargetOf(*n);
    } else if (type == "call") {
      std::string callee = f.linkTargetOf(*n);
      if (!callee.empty()) RunCallee(f, callee, st, depth + 1, budget);
      cur = f.next(cur, "");
    } else {
      cur = f.next(cur, "");
    }
  }
}

}  // namespace

std::string ValueToString(const Json& j) {
  switch (j.type()) {
    case Json::Type::String: return j.asString();
    case Json::Type::Bool: return j.asBool() ? "true" : "false";
    case Json::Type::Number: return NumStr(j.asNumber());
    default: return "";
  }
}

double ValueToNumber(const Json& j) {
  if (j.isNumber()) return j.asNumber();
  if (j.type() == Json::Type::Bool) return j.asBool() ? 1.0 : 0.0;
  if (j.isString()) {
    char* end = nullptr;
    double v = strtod(j.asString().c_str(), &end);
    if (end && end != j.asString().c_str()) return v;
  }
  return 0.0;
}

bool LookupPositionPreset(const std::string& id, double& x, double& y) {
  for (const auto& p : kPositionPresets) {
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
  std::string t = Trimmed(raw);
  for (const auto& kv : kRaw) {
    if (t == kv.first) {
      x = kv.second.first;
      y = kv.second.second;
      return true;
    }
  }
  return false;
}

SimState MakeFreshState(const Json& project) {
  SimState st;
  for (const Json& v : project["variables"].items()) {
    std::string nm = v["name"].str();
    if (!nm.empty()) st.vars[nm] = v["defaultValue"];
  }
  st.bgColor = "#0f172a";
  st.uiPresetId = project["settings"]["activeUiPresetId"].str();
  if (st.uiPresetId.empty() && project["uiPresets"].size()) st.uiPresetId = project["uiPresets"][0]["id"].str();
  return st;
}

std::string FindEntryNodeId(const Json& project) {
  for (const Json& n : project["nodes"].items())
    if (n["type"].str() == "start" && n["data"]["isEntry"].asBool()) return n["id"].str();
  for (const Json& n : project["nodes"].items())
    if (n["type"].str() == "start") return n["id"].str();
  for (const Json& n : project["nodes"].items())
    if (n["type"].str() != "memo") return n["id"].str();
  return "";
}

std::string NextTargetOf(const Json& project, const std::string& sourceId, const std::string& handle) {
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

bool EvalCondition(const Json& cond, const std::map<std::string, Json>& vars) {
  if (!cond.isObject()) return false;
  if (const Json* expr = cond.find("expression"); expr && expr->isString()) {
    std::string e = Trimmed(expr->asString());
    if (e.empty()) return true;
    return e != "False";
  }
  std::string varName = cond["variable"].str();
  std::string vt = cond["valueType"].str();
  std::string op = cond["operator"].str();
  Json actual = vt == "boolean" ? Json::Bool(false) : vt == "number" ? Json::Number(0) : Json::String("");
  auto it = vars.find(varName);
  if (it != vars.end()) actual = it->second;
  const Json& expected = cond["value"];
  if (op == "==" || op == "!=") {
    bool eq;
    if (actual.type() == expected.type() &&
        (actual.type() == Json::Type::Bool || actual.isNumber() || actual.isString())) {
      if (actual.type() == Json::Type::Bool) eq = actual.asBool() == expected.asBool();
      else if (actual.isNumber()) eq = actual.asNumber() == expected.asNumber();
      else eq = actual.asString() == expected.asString();
    } else {
      eq = ValueToString(actual) == ValueToString(expected);
    }
    return op == "==" ? eq : !eq;
  }
  double a = ValueToNumber(actual), b = ValueToNumber(expected);
  if (op == ">") return a > b;
  if (op == ">=") return a >= b;
  if (op == "<") return a < b;
  if (op == "<=") return a <= b;
  return false;
}

void ApplyNodeState(const Json& project, const Json& node, SimState& st, const ApplyOptions& opt) {
  std::string type = node["type"].str();
  const Json& d = node["data"];
  if (type == "bg") {
    // `scene` replaces the whole master layer in Ren'Py, so the characters on it leave with the old background.
    st.bgId = d["bgId"].str();
    st.bgColor = d["fallbackColor"].str().empty() ? "#111827" : d["fallbackColor"].str();
    st.bgTransition = "none";
    st.chars.clear();
    st.charOrder.clear();
  } else if (type == "bgm") {
    if (d["action"].str() == "stop") {
      st.bgmId.clear();
    } else if (!d["audioId"].str().empty()) {
      st.bgmId = d["audioId"].str();
      st.bgmVolume = NumOr(d["volume"], 0.8);
      st.bgmLoop = !(d["loop"].type() == Json::Type::Bool && !d["loop"].asBool());
    }
  } else if (type == "character") {
    std::string cid = d["characterId"].str();
    if (cid.empty()) return;
    if (d["action"].str() == "hide") {
      RemoveChar(st, cid);
      return;
    }
    auto prevIt = st.chars.find(cid);
    bool shown = prevIt != st.chars.end();
    // A character that is not on screen starts from Ren'Py's default transform (center, bottom, no zoom).
    ActiveChar ac = shown ? prevIt->second : ActiveChar{};
    ac.characterId = cid;
    ac.spriteId = d["spriteId"].str();
    ac.animType.clear();
    std::string placement = d["placement"].str();
    if (placement == "keep") {
      // `show tag attrs` without `at` keeps the current transform: position, zoom and flip all stay.
    } else if (placement == "raw") {
      // A raw `at` expression replaces the position; zoom/flip carry over through Ren'Py's take_state.
      double x = ac.xalign, y = ac.yalign;
      if (LookupRawAt(d["rawAt"].str(), x, y)) {
        ac.xalign = x;
        ac.yalign = y;
      }
    } else {
      // `at rn_pos(xp, yp, sc, xf)` sets every value from the node.
      double x = 0.5, y = 1.0;
      std::string preset = d["positionPreset"].str();
      if (preset == "custom" || !LookupPositionPreset(preset, x, y)) {
        x = NumOr(d["xalign"], 0.5);
        y = NumOr(d["yalign"], 1.0);
      }
      ac.xalign = x;
      ac.yalign = y;
      ac.flipX = d["flipX"].asBool();
      ac.scale = NumOr(d["scale"], 1.0);
    }
    PutChar(st, ac);
  } else if (type == "characterMove") {
    std::string cid = d["characterId"].str();
    auto prevIt = st.chars.find(cid);
    ActiveChar ac;
    if (prevIt != st.chars.end()) {
      ac = prevIt->second;
    } else {
      const Json* ch = opt.spawnMissing ? FindCharById(project, cid) : nullptr;
      if (!ch) return;
      ac.characterId = cid;
      ac.spriteId = FirstSpriteId(*ch);
    }
    // rn_move_*: eases xalign/yalign/zoom/xzoom to the node's values.
    double x = ac.xalign, y = ac.yalign;
    std::string preset = d["positionPreset"].str();
    if (preset == "custom" || !LookupPositionPreset(preset, x, y)) {
      x = NumOr(d["xalign"], ac.xalign);
      y = NumOr(d["yalign"], ac.yalign);
    }
    ac.xalign = x;
    ac.yalign = y;
    ac.flipX = d["flipX"].asBool();
    ac.scale = NumOr(d["scale"], 1.0);
    PutChar(st, ac);
  } else if (type == "characterAnim") {
    // rn_anim_* only offsets the sprite for a moment; the position is kept (Ren'Py take_state).
    std::string cid = d["characterId"].str();
    if (!st.chars.count(cid) && opt.spawnMissing) {
      if (const Json* ch = FindCharById(project, cid)) {
        ActiveChar ac;
        ac.characterId = cid;
        ac.spriteId = FirstSpriteId(*ch);
        PutChar(st, ac);
      }
    }
  } else if (type == "cameraEffect") {
    std::string eff = d["effect"].str();
    if (eff == "zoomIn") st.stageZoom = NumOr(d["zoom"], 1.25);
    else if (eff != "vpunch" && eff != "hpunch" && eff != "flash") st.stageZoom = 1.0;  // compiled as a zoom reset
  } else if (type == "uiChange") {
    st.uiPresetId = d["presetId"].str();
  } else if (type == "nvlMode") {
    st.nvlMode = d["action"].str() == "show";
  } else if (type == "event") {
    for (const Json& op : d["operations"].items()) {
      std::string var = op["variable"].str();
      if (var.empty()) continue;
      std::string opStr = op["operator"].str();
      std::string vt = op["valueType"].str();
      if (opStr == "=" || vt != "number") {
        st.vars[var] = op["value"];
      } else {
        double lhs = st.vars.count(var) ? ValueToNumber(st.vars[var]) : 0.0;
        double rhs = ValueToNumber(op["value"]);
        if (opStr == "+=") st.vars[var] = Json::Number(lhs + rhs);
        else if (opStr == "-=") st.vars[var] = Json::Number(lhs - rhs);
        else if (opStr == "*=") st.vars[var] = Json::Number(lhs * rhs);
        else if (opStr == "/=") st.vars[var] = Json::Number(rhs != 0.0 ? lhs / rhs : lhs);
      }
    }
  } else if (type == "input") {
    if (opt.assignInputDefault && !d["variable"].str().empty()) st.vars[d["variable"].str()] = Json::String(d["defaultValue"].str());
  } else if (type == "dialogue") {
    // Only the text box changes: who speaks never shows, hides or moves a character.
    st.speakerId = d["speakerId"].str();
    st.dialogueText = d["text"].str();
    st.rawText = d["rawText"].asBool();
    st.lineFont = d["font"].str();
    st.nvlMode = d["nvl"].asBool();
    st.hasChoices = false;
    st.choices.clear();
  } else if (type == "choice") {
    st.hasChoices = false;
    st.choices.clear();
  }
}

std::vector<std::string> FindStoryPath(const Json& project, const std::string& targetId) {
  Flow f(project);
  std::vector<std::string> ids;
  for (size_t idx : StoryPathIdx(f, targetId)) ids.push_back((*f.nodes[idx])["id"].str());
  return ids;
}

void AccumulateStoryState(const Json& project, const std::string& targetId, bool includeTarget, SimState& st) {
  Flow f(project);
  std::vector<size_t> path = StoryPathIdx(f, targetId);
  ApplyOptions opt;
  opt.assignInputDefault = true;
  int budget = kMaxCalleeSteps;
  for (size_t i = 0; i < path.size(); ++i) {
    bool isTarget = i + 1 == path.size();
    if (isTarget && !includeTarget) break;
    const Json& node = *f.nodes[path[i]];
    ApplyNodeState(project, node, st, opt);
    if (isTarget || node["type"].str() != "call") continue;
    std::string callee = f.linkTargetOf(node);
    if (callee.empty()) continue;
    if ((*f.nodes[path[i + 1]])["id"].str() == callee) {
      // The path enters the label: remember where it returns.
      std::string ret = NextTargetOf(project, node["id"].str());
      if (!ret.empty()) st.callStack.push_back(ret);
    } else {
      RunCallee(f, callee, st, 1, budget);  // the path steps over the call: play the label through
    }
  }
}

}  // namespace stagesim

