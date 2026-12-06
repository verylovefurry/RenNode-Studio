#include <cstdio>
#include <cstdlib>
#include <string>

#include "../src/GuiModel.h"
#include "../src/NodeDefaults.h"
#include "../src/PluginManifest.h"
#include "../src/ProjectDefaults.h"
#include "../src/RenpyCompiler.h"
#include "../src/Utf.h"

namespace {
int g_fail = 0;

void Check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}
}  // namespace

int main() {
  // 1. Shorthand 1-line node directive
  {
    std::string code = "# @rennode-node \"간단 노드\" emit=\"$ quick_call()\"\ninit python:\n    def quick_call(): pass\n";
    PluginManifest mf = ParsePluginManifest(code, "plug_short", "단축 플러그인");
    Check(mf.nodes.size() == 1, "shorthand node parsed");
    if (mf.nodes.size() == 1) {
      Check(mf.nodes[0].label == "간단 노드", "shorthand node label");
      Check(mf.nodes[0].emitLines.size() == 1 && mf.nodes[0].emitLines[0] == "$ quick_call()", "shorthand emit line");
    }
  }

  // 2. Full integrated sample plugin (GUI button + popup screen + node)
  std::string sampleCode = Narrow(SamplePluginTemplateText());
  PluginManifest mf = ParsePluginManifest(sampleCode, "plug_demo", "");
  Check(mf.pluginName == "테스트 팝업 플러그인", "sample pluginName parsed");
  Check(mf.nodes.size() == 1, "sample node count == 1");
  Check(mf.guiScreens.size() == 1, "sample guiScreen count == 1");
  Check(mf.guiLayers.size() == 1, "sample guiLayer count == 1");
  if (mf.nodes.size() == 1) {
    Check(mf.nodes[0].id == "test_popup", "sample node id");
    Check(mf.nodes[0].label == "테스트 플러그인 팝업", "sample node label");
    Check(mf.nodes[0].fields.size() == 1 && mf.nodes[0].fields[0].key == "message", "sample field parsed");
    Check(mf.nodes[0].fields[0].defaultValue == "테스트용 플러그인입니다", "sample default message");
  }
  if (mf.guiLayers.size() == 1) {
    Check(mf.guiLayers[0].screen == "say", "sample gui layer target screen == say");
    Check(mf.guiLayers[0].kind == "button", "sample gui layer kind == button");
    Check(mf.guiLayers[0].action == "show_screen", "sample gui layer action == show_screen");
    Check(mf.guiLayers[0].actionArg == "rn_test_plugin_popup", "sample gui layer action_arg");
  }

  // 3. End-to-end project integration: register plugin -> sync GUI layer -> place node -> compile Ren'Py
  Json project = CreateBlankProject("proj_plugtest", "플러그인 테스트", "2026-12-05T00:00:00.000Z", "");
  NormalizeProject(project);

  Json pl = Json::Object();
  pl.set("id", Json::String("plug_test1"));
  pl.set("name", Json::String(mf.pluginName));
  pl.set("description", Json::String(mf.pluginDesc));
  pl.set("author", Json::String("Local"));
  pl.set("enabled", Json::Bool(true));
  pl.set("code", Json::String(sampleCode));
  project.find("plugins")->push(pl);

  // Sync GUI layers (and verify idempotency)
  int added1 = SyncPluginGuiLayers(project, pl);
  int added2 = SyncPluginGuiLayers(project, pl);
  Check(added1 >= 1, "SyncPluginGuiLayers created layer in preset");
  Check(added2 == 0, "SyncPluginGuiLayers is idempotent");

  // Verify GUI screen tab label
  auto pscreens = PluginScreens(project);
  Check(pscreens.size() == 1 && pscreens[0].screen == "rn_test_plugin_popup" && pscreens[0].label == "테스트 팝업 화면",
        "PluginScreens honors @rennode-gui-screen label");

  // Collect palette nodes and create a plugin node connected after start
  auto pnodes = CollectPluginNodes(project);
  Check(pnodes.size() == 1, "CollectPluginNodes found 1 node");
  std::string paletteType = MakePluginPaletteType("plug_test1", "test_popup");
  Json nodeData = CreateDefaultNodeData(paletteType, project);
  Check(nodeData["pluginId"].str() == "plug_test1" && nodeData["pluginNodeId"].str() == "test_popup",
        "CreateDefaultNodeData populates plugin metadata");

  std::string startId = project["nodes"][0]["id"].str();
  std::string scriptId = project["scripts"][0]["id"].str();
  Json pnode = Json::Object();
  pnode.set("id", Json::String("n_plugin_test1"));
  pnode.set("type", Json::String("plugin"));
  Json pos = Json::Object();
  pos.set("x", Json::Number(420));
  pos.set("y", Json::Number(180));
  pnode.set("position", pos);
  pnode.set("data", nodeData);
  pnode.set("scriptId", Json::String(scriptId));
  project.find("nodes")->push(pnode);

  // Rewire start -> n_plugin_test1
  Json edges = Json::Array();
  Json e = Json::Object();
  e.set("id", Json::String("e_start_plug"));
  e.set("source", Json::String(startId));
  e.set("sourceHandle", Json());
  e.set("target", Json::String("n_plugin_test1"));
  edges.push(e);
  project.set("edges", edges);

  CompiledRenpyBundle bundle = CompileProjectToRenpy(project);
  Check(!bundle.scriptFiles.empty(), "compiled scriptFiles non-empty");
  if (!bundle.scriptFiles.empty()) {
    const std::string& rpy = bundle.scriptFiles[0].content;
    Check(rpy.find("call screen rn_test_plugin_popup(message=\"테스트용 플러그인입니다\", called=True)") != std::string::npos,
          "compiled script.rpy emits plugin node call screen statement");
  }
  Check(bundle.pluginsRpy.find("screen rn_test_plugin_popup") != std::string::npos,
        "compiled rennode_plugins.rpy includes plugin screen");
  Check(bundle.pluginsRpy.find("use rn_plugin_layers(\"rn_test_plugin_popup\")") != std::string::npos,
        "compiled rennode_plugins.rpy injects rn_plugin_layers hook");
  Check(bundle.uiPresetsRpy.has_value() &&
            bundle.uiPresetsRpy->find("\"action\": \"show_screen\", \"arg\": \"rn_test_plugin_popup\"") != std::string::npos,
        "compiled rennode_ui.rpy includes auto-synced GUI button layer");

  // 4. Clean removal of plugin GUI layers
  int removed = RemovePluginGuiLayers(project, "plug_test1");
  Check(removed == added1, "RemovePluginGuiLayers removed all auto-created layers");

  if (g_fail == 0) {
    std::printf("PASS PluginManifest: shorthand, full popup+button+node sample, compiler emit, GUI layer sync/remove ok\n");
    return 0;
  }
  return 1;
}
