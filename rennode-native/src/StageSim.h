#pragma once
#include <map>
#include <string>
#include <vector>

#include "Json.h"

// Scene-state simulation shared by the stage preview and the playtest (no UI, audio or GPU code).
// - The preview of a node is rebuilt from the story start along a path that reaches the node, so it never
//   depends on which nodes were previewed before.
// - Node effects follow what the compiled Ren'Py script does: `scene` clears the characters, `show`
//   without `at` keeps the whole transform, `show ... at rn_pos(...)` sets position/zoom/flip, and dialogue
//   lines never touch the characters on screen.
namespace stagesim {

struct ActiveChar {
  std::string characterId;
  std::string spriteId;
  double xalign = 0.5;
  double yalign = 1.0;
  bool flipX = false;
  double scale = 1.0;
  std::string animType;
  int animRepeat = 1;
  double animDuration = 0.25;
  double animStartSec = 0.0;
};

struct SimChoice {
  std::string id;
  std::string text;
  std::string handleId;
};

struct SimInput {
  std::string prompt;
  std::string variable;
  std::string defaultValue;
  int maxLength = 16;
};

struct SimState {
  bool showingTitle = false;
  std::string bgId;
  std::string bgColor = "#111827";
  std::string bgTransition = "none";
  double bgStartSec = 0.0;
  std::vector<std::string> charOrder;
  std::map<std::string, ActiveChar> chars;
  std::string uiPresetId;
  std::map<std::string, Json> vars;
  std::string bgmId;
  double bgmVolume = 0.8;
  bool bgmLoop = true;
  std::string speakerId;
  std::string dialogueText;
  bool rawText = false;
  std::string lineFont;
  bool nvlMode = false;
  bool hasChoices = false;
  std::vector<SimChoice> choices;
  bool hasInput = false;
  SimInput input;
  std::string videoPath;
  std::string notifyMsg;
  std::string stageShake;  // "", "vpunch", "hpunch"
  double shakeStartSec = 0.0;
  bool stageFlash = false;
  double flashStartSec = 0.0;
  double stageZoom = 1.0;
  std::vector<std::string> callStack;
  std::string ended;
  std::string currentNodeId;
  std::string activePluginScreen;
  bool activePluginCalled = false;
  bool activePluginModal = false;
  std::map<std::string, std::string> activePluginArgs;
};

struct ApplyOptions {
  // characterMove/characterAnim on a character that is not on screen adds it with its first sprite.
  // Only the node being edited in the preview uses this, so it can be dragged; Ren'Py itself cannot.
  bool spawnMissing = false;
  // Input nodes store their default value (silent replay); the playtest stores what the player typed.
  bool assignInputDefault = false;
};

// Position presets of character/characterMove nodes (POSITION_PRESET_MAP); labels are UI text keys.
struct PositionPresetDef {
  const char* id;
  const char* label;
  double xalign;
  double yalign;
};
inline constexpr PositionPresetDef kPositionPresets[] = {
    {"left1", "좌측1", 0.10, 1.0},  {"left2", "좌측2", 0.24, 1.0},  {"left3", "좌측3", 0.37, 1.0},
    {"center", "중앙", 0.50, 1.0},  {"right1", "우측1", 0.63, 1.0}, {"right2", "우측2", 0.76, 1.0},
    {"right3", "우측3", 0.90, 1.0},
};
bool LookupPositionPreset(const std::string& id, double& x, double& y);
// Approximate alignment of Ren'Py's built-in positions (left, right, truecenter, ...) for raw `at` text.
bool LookupRawAt(const std::string& raw, double& x, double& y);

// Variable values as the playtest shows and compares them (JS String()/Number() style).
std::string ValueToString(const Json& j);
double ValueToNumber(const Json& j);

// Variables at their defaults and the active UI preset, like a new game.
SimState MakeFreshState(const Json& project);

// The node the game starts at: the entry label, else the first label, else the first non-memo node.
std::string FindEntryNodeId(const Json& project);

// Where an "advance" from a node goes (first outgoing line, optionally from one handle).
std::string NextTargetOf(const Json& project, const std::string& sourceId, const std::string& handle = "");

// Conditions as the playtest evaluates them (variable/operator/value or a raw expression).
bool EvalCondition(const Json& cond, const std::map<std::string, Json>& vars);

// Applies the lasting effect of one node (background, characters, music, camera zoom, UI preset, NVL,
// variables, current line). Timed effects (transitions, shakes, animations, notify) and audio playback are
// left to the caller.
void ApplyNodeState(const Json& project, const Json& node, SimState& st, const ApplyOptions& opt = {});

// Story path that reaches targetId: node ids from the story start (or, for a part that the start never
// reaches, from the beginning of the chain that leads to it) up to and including targetId. Follows lines,
// jump/call labels and script switches; takes the shortest route, so loops and branches stay bounded.
std::vector<std::string> FindStoryPath(const Json& project, const std::string& targetId);

// Replays the story path to targetId into st: every node before it (and the node itself if includeTarget).
// Calls that the path steps over are run through to their return; calls the path enters leave their return
// point on st.callStack, so a playtest started at targetId returns correctly.
void AccumulateStoryState(const Json& project, const std::string& targetId, bool includeTarget, SimState& st);

}  // namespace stagesim
