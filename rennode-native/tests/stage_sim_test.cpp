// Stage preview simulation: the preview of a node must equal playing the story from its start up to that
// node, characters keep their node-set placement until a node changes it, and the compiled script agrees.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/ProjectDefaults.h"
#include "../src/RenpyCompiler.h"
#include "../src/StageSim.h"

using stagesim::SimState;

namespace {
int g_fail = 0;

void Check(bool cond, const std::string& msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg.c_str());
    ++g_fail;
  }
}

Json S(const std::string& s) { return Json::String(s); }
Json N(double v) { return Json::Number(v); }
Json B(bool v) { return Json::Bool(v); }

Json Obj(std::initializer_list<std::pair<const char*, Json>> kv) {
  Json o = Json::Object();
  for (const auto& p : kv) o.set(p.first, p.second);
  return o;
}

struct Proj {
  Json p = Json::Object();
  Proj() {
    p.set("nodes", Json::Array());
    p.set("edges", Json::Array());
    p.set("characters", Json::Array());
    p.set("backgrounds", Json::Array());
    p.set("variables", Json::Array());
    p.set("scripts", Json::Array());
    p.set("settings", Json::Object());
    p.set("uiPresets", Json::Array());
    p.find("scripts")->push(Obj({{"id", S("script_main")}, {"fileName", S("script.rpy")}, {"title", S("main")}}));
    p.find("variables")->push(Obj({{"name", S("score")}, {"defaultValue", N(0)}}));
  }
  void node(const std::string& id, const std::string& type, Json data, const std::string& script = "script_main") {
    p.find("nodes")->push(Obj({{"id", S(id)}, {"type", S(type)}, {"data", std::move(data)}, {"scriptId", S(script)}}));
  }
  void edge(const std::string& a, const std::string& b, const std::string& handle = "") {
    p.find("edges")->push(Obj({{"id", S("e_" + a + "_" + b + handle)}, {"source", S(a)}, {"sourceHandle", handle.empty() ? Json() : S(handle)}, {"target", S(b)}}));
  }
  void chain(const std::vector<std::string>& ids) {
    for (size_t i = 0; i + 1 < ids.size(); ++i) edge(ids[i], ids[i + 1]);
  }
  void start(const std::string& id, const std::string& label, bool entry) {
    node(id, "start", Obj({{"labelName", S(label)}, {"title", S(label)}, {"isEntry", B(entry)}}));
  }
};

Json Dialogue(const std::string& speaker, const std::string& text) { return Obj({{"speakerId", speaker.empty() ? Json() : S(speaker)}, {"text", S(text)}}); }
Json Bg(const std::string& bgId) { return Obj({{"bgId", S(bgId)}, {"fallbackColor", S("#111827")}, {"transition", S("dissolve")}}); }
Json ShowAt(const std::string& cid, const std::string& sprite, const std::string& preset, double x = 0.5, double y = 1.0, double scale = 1.0, bool flip = false) {
  return Obj({{"action", S("show")}, {"characterId", S(cid)}, {"spriteId", S(sprite)}, {"positionPreset", S(preset)}, {"xalign", N(x)},
              {"yalign", N(y)}, {"flipX", B(flip)}, {"scale", N(scale)}, {"transition", S("dissolve")}});
}
Json ShowKeep(const std::string& cid, const std::string& sprite) {
  // Data a "keep current position" node carries: the default preset fields stay, but must not apply.
  Json d = ShowAt(cid, sprite, "center");
  d.set("placement", S("keep"));
  return d;
}

bool Near(double a, double b) { return std::fabs(a - b) < 1e-9; }

std::string Describe(const SimState& s) {
  std::string out = "bg=" + s.bgId + " bgm=" + s.bgmId + " zoom=" + std::to_string(s.stageZoom) + " ui=" + s.uiPresetId +
                    " nvl=" + std::to_string(s.nvlMode) + " say=" + s.speakerId + ":" + s.dialogueText + " chars=[";
  for (const std::string& c : s.charOrder) {
    auto it = s.chars.find(c);
    if (it == s.chars.end()) continue;
    const auto& a = it->second;
    out += c + "/" + a.spriteId + "@" + std::to_string(a.xalign) + "," + std::to_string(a.yalign) + "x" + std::to_string(a.scale) + (a.flipX ? "f" : "") + " ";
  }
  out += "] vars=";
  for (const auto& kv : s.vars) out += kv.first + "=" + kv.second.Dump() + " ";
  out += "calls=" + std::to_string(s.callStack.size());
  return out;
}

const stagesim::ActiveChar* CharOf(const SimState& s, const std::string& cid) {
  auto it = s.chars.find(cid);
  return it == s.chars.end() ? nullptr : &it->second;
}

SimState PreviewAt(const Json& p, const std::string& id) {
  SimState st = stagesim::MakeFreshState(p);
  stagesim::AccumulateStoryState(p, id, true, st);
  return st;
}

// ---- 1. Bug A: preview at node k == playing nodes 1..k, independent of what was previewed before
void TestLinearReplay() {
  Proj pj;
  pj.start("n_start", "start", true);
  std::vector<std::string> ids{"n_start"};
  for (int i = 1; i <= 100; ++i) {
    std::string id = "n" + std::to_string(i);
    ids.push_back(id);
    if (i == 10) pj.node(id, "bg", Bg("bg_park"));
    else if (i == 20) pj.node(id, "character", ShowAt("ch_a", "a_smile", "left1"));
    else if (i == 30) pj.node(id, "bgm", Obj({{"action", S("play")}, {"audioId", S("au_theme")}, {"volume", N(0.6)}, {"loop", B(true)}}));
    else if (i == 40) pj.node(id, "event", Obj({{"operations", Json::Array()}}));
    else if (i == 50) pj.node(id, "character", ShowAt("ch_b", "b_calm", "right2"));
    else if (i == 60) pj.node(id, "cameraEffect", Obj({{"effect", S("zoomIn")}, {"zoom", N(1.3)}}));
    else if (i == 70) pj.node(id, "characterMove", Obj({{"characterId", S("ch_a")}, {"positionPreset", S("custom")}, {"xalign", N(0.3)}, {"yalign", N(1)}, {"flipX", B(false)}, {"scale", N(1)}}));
    else if (i == 80) pj.node(id, "character", Obj({{"action", S("hide")}, {"characterId", S("ch_b")}}));
    else if (i == 90) pj.node(id, "uiChange", Obj({{"presetId", S("preset_two")}}));
    else pj.node(id, "dialogue", Dialogue(i % 2 ? "ch_a" : "ch_b", "line " + std::to_string(i)));
  }
  // event at 40: score += 5
  for (Json& n : pj.p.find("nodes")->items())
    if (n["id"].str() == "n40")
      n.find("data")->find("operations")->push(Obj({{"variable", S("score")}, {"operator", S("+=")}, {"valueType", S("number")}, {"value", N(5)}}));
  pj.chain(ids);
  const Json& p = pj.p;

  SimState played = stagesim::MakeFreshState(p);
  stagesim::ApplyOptions opt;
  opt.assignInputDefault = true;
  for (size_t k = 0; k < ids.size(); ++k) {
    for (const Json& n : p["nodes"].items())
      if (n["id"].str() == ids[k]) stagesim::ApplyNodeState(p, n, played, opt);
    SimState preview = PreviewAt(p, ids[k]);
    Check(Describe(preview) == Describe(played), "preview at " + ids[k] + " equals playing 1.." + ids[k] + "\n  preview: " + Describe(preview) + "\n  played:  " + Describe(played));
  }

  // Previewing nodes 1..9 first and then jumping to 11+ must still show node 10's background.
  for (int i = 1; i <= 9; ++i) Check(PreviewAt(p, "n" + std::to_string(i)).bgId.empty(), "no background before node 10");
  for (int i : {11, 15, 37, 64, 99}) {
    SimState s = PreviewAt(p, "n" + std::to_string(i));
    Check(s.bgId == "bg_park", "node " + std::to_string(i) + " keeps the background set at node 10");
  }
  SimState s95 = PreviewAt(p, "n95");
  const auto* a = CharOf(s95, "ch_a");
  Check(a && Near(a->xalign, 0.3), "node 95 shows A where node 70 moved it");
  Check(!CharOf(s95, "ch_b"), "node 95: B was hidden at node 80");
  Check(s95.bgmId == "au_theme" && Near(s95.bgmVolume, 0.6), "node 95 keeps the music started at node 30");
  Check(Near(s95.stageZoom, 1.3), "node 95 keeps the camera zoom of node 60");
  Check(s95.uiPresetId == "preset_two", "node 95 keeps the UI preset of node 90");
  Check(s95.vars["score"].isNumber() && Near(s95.vars["score"].asNumber(), 5), "node 95 sees score += 5 from node 40");

  std::vector<std::string> path = stagesim::FindStoryPath(p, "n100");
  Check(path.size() == 101 && path.front() == "n_start" && path.back() == "n100", "story path covers every node from the start");
}

// ---- 2. Labels, script switches and calls are followed
void TestLabelsScriptsCalls() {
  Proj pj;
  pj.p.find("scripts")->push(Obj({{"id", S("script_ch2")}, {"fileName", S("ch2.rpy")}, {"title", S("ch2")}}));
  pj.start("n_start", "start", true);
  pj.node("a1", "bg", Bg("bg_room"));
  pj.node("a2", "character", ShowAt("ch_a", "a_smile", "center"));
  pj.node("a3", "scriptSwitch", Obj({{"targetScriptId", S("script_ch2")}}));
  pj.chain({"n_start", "a1", "a2", "a3"});
  pj.node("ss2", "scriptStart", Obj({{"title", S("ch2")}}), "script_ch2");
  pj.node("b1", "dialogue", Dialogue("ch_a", "chapter two"), "script_ch2");
  pj.node("b2", "jump", Obj({{"targetLabel", S("side")}}), "script_ch2");
  pj.chain({"ss2", "b1", "b2"});
  pj.start("s_side", "side", false);
  pj.node("c1", "dialogue", Dialogue("", "side story"));
  pj.node("c2", "call", Obj({{"targetLabel", S("sub")}}));
  pj.node("c3", "dialogue", Dialogue("ch_a", "after the call"));
  pj.chain({"s_side", "c1", "c2", "c3"});
  pj.start("s_sub", "sub", false);
  pj.node("d1", "event", Obj({{"operations", Json::Array()}}));
  pj.node("d2", "bgm", Obj({{"action", S("play")}, {"audioId", S("au_sub")}}));
  pj.node("d3", "dialogue", Dialogue("", "inside the call"));
  pj.node("d4", "end", Obj({}));
  pj.chain({"s_sub", "d1", "d2", "d3", "d4"});
  for (Json& n : pj.p.find("nodes")->items())
    if (n["id"].str() == "d1")
      n.find("data")->find("operations")->push(Obj({{"variable", S("score")}, {"operator", S("=")}, {"valueType", S("number")}, {"value", N(42)}}));
  const Json& p = pj.p;
  // Script switches need the scriptStart node to belong to that script.
  SimState atB1 = PreviewAt(p, "b1");
  Check(atB1.bgId == "bg_room" && CharOf(atB1, "ch_a"), "chapter 2 starts with chapter 1's background and character");

  SimState atC3 = PreviewAt(p, "c3");
  Check(atC3.bgId == "bg_room" && CharOf(atC3, "ch_a"), "a jumped-to label keeps the earlier scene");
  Check(atC3.bgmId == "au_sub" && atC3.vars["score"].isNumber() && Near(atC3.vars["score"].asNumber(), 42),
        "a call the path steps over is played through to its return: " + Describe(atC3));
  Check(atC3.callStack.empty(), "nothing left on the call stack after the call returned");

  SimState atD3 = PreviewAt(p, "d3");
  Check(atD3.callStack.size() == 1 && atD3.callStack[0] == "c3", "entering a called label remembers its return point");
  Check(atD3.bgId == "bg_room" && CharOf(atD3, "ch_a"), "inside the call the caller's scene is kept");

  std::vector<std::string> path = stagesim::FindStoryPath(p, "d3");
  Check(!path.empty() && path.front() == "n_start", "path into a called label starts at the story start");
}

// ---- 3. The route the game takes wins over stray lines and unreachable copies
void TestRouteChoice() {
  Proj pj;
  pj.start("n_start", "start", true);
  // A stray node that the story never reaches, wired into p3 before the real line was drawn.
  pj.node("stray", "character", ShowAt("ch_a", "a_smile", "right3"));
  pj.edge("stray", "p3");
  pj.node("p1", "character", ShowAt("ch_a", "a_smile", "left1"));
  pj.node("p2", "dialogue", Dialogue("ch_a", "A speaks"));
  pj.node("p3", "dialogue", Dialogue("ch_b", "B speaks"));
  pj.chain({"n_start", "p1", "p2", "p3"});
  // A second line out of a plain node is never followed by the game.
  pj.node("dead", "bg", Bg("bg_dead"));
  pj.edge("p1", "dead");
  pj.edge("dead", "p3");
  const Json& p = pj.p;
  SimState s = PreviewAt(p, "p3");
  const auto* a = CharOf(s, "ch_a");
  Check(a && Near(a->xalign, 0.10), "B's line shows A where the story placed it, not where a stray node would");
  Check(s.bgId.empty(), "an extra line from a plain node is not part of the story");

  // A part of the graph the start never reaches still previews its own chain.
  pj.node("o1", "bg", Bg("bg_orphan"));
  pj.node("o2", "character", ShowAt("ch_b", "b_calm", "right1"));
  pj.node("o3", "dialogue", Dialogue("ch_b", "orphan"));
  pj.chain({"o1", "o2", "o3"});
  SimState o = PreviewAt(pj.p, "o3");
  Check(o.bgId == "bg_orphan" && CharOf(o, "ch_b"), "an unreached chain replays from its own beginning");

  // Loops are bounded.
  Proj lp;
  lp.start("n_start", "start", true);
  lp.node("l1", "dialogue", Dialogue("", "loop"));
  lp.node("l2", "if", Obj({{"condition", Obj({{"variable", S("score")}, {"operator", S("<")}, {"valueType", S("number")}, {"value", N(3)}})}}));
  lp.node("l3", "bg", Bg("bg_exit"));
  lp.node("l4", "dialogue", Dialogue("", "out"));
  lp.chain({"n_start", "l1", "l2"});
  lp.edge("l2", "l1", "true");
  lp.edge("l2", "l3", "false");
  lp.edge("l3", "l4");
  std::vector<std::string> path = stagesim::FindStoryPath(lp.p, "l4");
  Check(path == std::vector<std::string>({"n_start", "l1", "l2", "l3", "l4"}), "looping graph yields the short route");
  Check(PreviewAt(lp.p, "l4").bgId == "bg_exit", "looping graph preview");
}

// ---- 4. Bug B: A keeps its node-set placement while B is shown and both speak
void TestPlacementStaysUnderControl() {
  Proj pj;
  pj.start("n_start", "start", true);
  pj.node("r1", "character", ShowAt("ch_a", "a_smile", "custom", 0.18, 0.95, 1.2, true));
  pj.node("r2", "dialogue", Dialogue("ch_a", "A speaks"));
  pj.node("r3", "character", ShowAt("ch_b", "b_calm", "right2"));
  pj.node("r4", "dialogue", Dialogue("ch_b", "B speaks"));
  pj.node("r5", "dialogue", Dialogue("ch_a", "A again"));
  pj.node("r6", "character", ShowKeep("ch_a", "a_angry"));
  pj.node("r7", "dialogue", Dialogue("ch_b", "B again"));
  pj.node("r8", "characterAnim", Obj({{"characterId", S("ch_a")}, {"animation", S("jump")}}));
  pj.node("r9", "dialogue", Dialogue("ch_b", "B last"));
  pj.node("r10", "character", ShowKeep("ch_c", "c_new"));
  pj.chain({"n_start", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10"});
  for (const char* id : {"r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10"}) {
    SimState s = PreviewAt(pj.p, id);
    const auto* a = CharOf(s, "ch_a");
    Check(a && Near(a->xalign, 0.18) && Near(a->yalign, 0.95) && Near(a->scale, 1.2) && a->flipX,
          std::string("A keeps x=0.18 y=0.95 zoom=1.2 flip at ") + id + ": " + Describe(s));
    if (std::string(id) >= "r3" || std::string(id) == "r10") {
      const auto* b = CharOf(s, "ch_b");
      Check(b && Near(b->xalign, 0.76), std::string("B stays at right2 next to A at ") + id);
      Check(s.charOrder.size() >= 2 && s.charOrder[0] == "ch_a" && s.charOrder[1] == "ch_b", std::string("A and B are both on stage at ") + id);
    }
  }
  Check(CharOf(PreviewAt(pj.p, "r6"), "ch_a")->spriteId == "a_angry", "a keep node changes only the sprite");
  const auto* c = CharOf(PreviewAt(pj.p, "r10"), "ch_c");
  Check(c && Near(c->xalign, 0.5) && Near(c->yalign, 1.0) && Near(c->scale, 1.0) && !c->flipX, "a new character shown without position uses Ren'Py's default");

  // `scene` (a background node) clears the stage in Ren'Py; the preview follows it.
  Proj sc;
  sc.start("n_start", "start", true);
  sc.node("s1", "character", ShowAt("ch_a", "a_smile", "left2"));
  sc.node("s2", "bg", Bg("bg_new"));
  sc.node("s3", "dialogue", Dialogue("ch_a", "after scene"));
  sc.node("s4", "character", ShowKeep("ch_a", "a_smile"));
  sc.chain({"n_start", "s1", "s2", "s3", "s4"});
  Check(PreviewAt(sc.p, "s3").chars.empty(), "a background change removes the characters, like Ren'Py's scene");
  const auto* back = CharOf(PreviewAt(sc.p, "s4"), "ch_a");
  Check(back && Near(back->xalign, 0.5), "re-shown after scene without position: Ren'Py default center");
}

// ---- 5. Compiled script: A and B use different image tags and nothing re-places A when B appears
void TestCompiledPlacement() {
  Json project = CreateBlankProject("proj_stagesim", "Stage sim", "2026-12-10T00:00:00.000Z", "");
  NormalizeProject(project);
  auto chr = [](const std::string& id, const std::string& code, const std::string& sprite) {
    Json sprites = Json::Array();
    sprites.push(Obj({{"id", S(sprite)}, {"outfit", S("school")}, {"pose", S("stand")}, {"expression", S("smile")}, {"filePath", S("characters/" + sprite + ".png")}}));
    return Obj({{"id", S(id)}, {"displayName", S(code)}, {"codeId", S(code)}, {"nameColor", S("#ffffff")}, {"sprites", sprites}});
  };
  project.find("characters")->push(chr("ch_a", "aria", "a_smile"));
  project.find("characters")->push(chr("ch_b", "ben", "b_calm"));
  Json nodes = Json::Array();
  std::string sid = project["scripts"][0]["id"].str();
  auto add = [&](const std::string& id, const std::string& type, Json data) {
    nodes.push(Obj({{"id", S(id)}, {"type", S(type)}, {"data", std::move(data)}, {"scriptId", S(sid)}}));
  };
  add("n_start", "start", Obj({{"labelName", S("start")}, {"title", S("start")}, {"isEntry", B(true)}}));
  add("k1", "character", ShowAt("ch_a", "a_smile", "custom", 0.18, 0.95, 1.2, true));
  add("k2", "dialogue", Dialogue("ch_a", "A speaks"));
  add("k3", "character", ShowAt("ch_b", "b_calm", "right2"));
  add("k4", "dialogue", Dialogue("ch_b", "B speaks"));
  add("k5", "dialogue", Dialogue("ch_a", "A again"));
  add("k6", "end", Obj({}));
  project.set("nodes", nodes);
  Json edges = Json::Array();
  const char* order[] = {"n_start", "k1", "k2", "k3", "k4", "k5", "k6"};
  for (int i = 0; i + 1 < 7; ++i)
    edges.push(Obj({{"id", S(std::string("e") + std::to_string(i))}, {"source", S(order[i])}, {"sourceHandle", Json()}, {"target", S(order[i + 1])}}));
  project.set("edges", edges);

  CompiledRenpyBundle bundle = CompileProjectToRenpy(project);
  Check(!bundle.scriptFiles.empty(), "compiled a script file");
  if (bundle.scriptFiles.empty()) return;
  const std::string& rpy = bundle.scriptFiles[0].content;
  std::vector<std::string> lines;
  for (size_t a = 0; a <= rpy.size();) {
    size_t nl = rpy.find('\n', a);
    std::string ln = rpy.substr(a, nl == std::string::npos ? std::string::npos : nl - a);
    size_t f = ln.find_first_not_of(' ');
    lines.push_back(f == std::string::npos ? "" : ln.substr(f));
    if (nl == std::string::npos) break;
    a = nl + 1;
  }
  // Image tags come from the compiler's own identifier map (e.g. "ch_aria" / "ch_ben").
  IdentMaps maps = BuildIdentMaps(project);
  const std::string tagA = maps.charCode["ch_a"], tagB = maps.charCode["ch_b"];
  Check(!tagA.empty() && !tagB.empty() && tagA != tagB, "A and B get different image tags: " + tagA + " / " + tagB);
  int showA = -1, showB = -1, sayB = -1, sayA2 = -1;
  for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
    const std::string& l = lines[static_cast<size_t>(i)];
    if (l.rfind("show " + tagA + " ", 0) == 0) showA = showA < 0 ? i : showA;
    if (l.rfind("show " + tagB + " ", 0) == 0) showB = i;
    if (l == tagB + " \"B speaks\"") sayB = i;
    if (l == tagA + " \"A again\"") sayA2 = i;
  }
  Check(showA >= 0 && lines[static_cast<size_t>(showA)].find(" at rn_pos(xp=0.18, yp=0.95, sc=1.20, xf=-1.0)") != std::string::npos,
        "A is shown with its node position:\n" + rpy);
  Check(showA >= 0 && showB > showA && lines[static_cast<size_t>(showB)].find(" at rn_pos(xp=0.76, yp=1.00, sc=1.00, xf=1.0)") != std::string::npos,
        "B is shown under its own tag at right2:\n" + rpy);
  Check(sayB > showB && sayA2 > sayB, "dialogue order kept");
  for (int i = showA + 1; showA >= 0 && i < static_cast<int>(lines.size()); ++i) {
    const std::string& l = lines[static_cast<size_t>(i)];
    Check(l.rfind("show " + tagA, 0) != 0 && l.rfind("hide " + tagA, 0) != 0 && l.rfind("scene", 0) != 0,
          "nothing after A's show touches A: " + l);
  }
  Check(bundle.charactersRpy.find("image " + tagA + " ") != std::string::npos && bundle.charactersRpy.find("image " + tagB + " ") != std::string::npos,
        "each character's sprites are declared under its own tag");
  Check(bundle.charactersRpy.find("image=") == std::string::npos, "Character() has no image= link, so speaking never changes a sprite");
}

}  // namespace

int main() {
  TestLinearReplay();
  TestLabelsScriptsCalls();
  TestRouteChoice();
  TestPlacementStaysUnderControl();
  TestCompiledPlacement();
  if (g_fail == 0) {
    std::printf("PASS Stage preview: replay from story start, labels/scripts/calls, route choice, placement control, compiled tags\n");
    return 0;
  }
  return 1;
}
