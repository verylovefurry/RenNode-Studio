#pragma once
#include <windows.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "Gfx.h"
#include "GraphView.h"
#include "Media.h"
#include "Project.h"
#include "Ui.h"

// Live 16:9 Stage Preview & Interactive Playtest Engine (port of LiveStagePreview.tsx).
// - Stage mode: reconstructs scene state up to the selected node; supports drag-to-move and
//   wheel/handle scale editing for character & characterMove nodes, plus BG transition & character
//   animation preview.
// - Playtest mode: runs the node graph interactively with typewriter text, rich text tags,
//   BGM/SFX/Voice/Typing SFX via AudioEngine, choices, variables, if-branching, jump/call,
//   camera effects, notify, input prompt, video cutscenes, NVL mode, title screen, and theater expand.
class StageView {
 public:
  struct Host {
    Gfx* gfx = nullptr;
    TextEditor* editor = nullptr;
    ProjectDoc* doc = nullptr;
    GraphView* graph = nullptr;
    AudioEngine* audio = nullptr;
    std::function<void()> invalidate;
    std::function<void()> changed;
    std::function<void()> onVolumeChanged;
  };

  enum class Mode { Stage, Play };

  void attach(const Host& host) { h_ = host; }
  void projectChanged();
  void stopMedia();

  void setMode(Mode m, const std::string& fromNodeId = "", bool startWithTitle = false);
  Mode mode() const { return mode_; }
  void playFromNode(const std::string& nodeId) { setMode(Mode::Play, nodeId, false); }
  void playFromTitle() { setMode(Mode::Play, "", true); }
  void replayAnim();

  bool expanded() const { return expanded_; }
  void setExpanded(bool on);
  bool capturing() const { return draggingChar_ || resizingChar_ || draggingVol_; }
  bool needsUiTick() const;
  bool contains(float x, float y) const { return bounds_.contains(x, y); }

  void paint(const RectF& bounds, float mouseX, float mouseY);
  void paintOverlay(float viewW, float viewH, float mouseX, float mouseY);
  void paintTheater(float viewW, float viewH, float mouseX, float mouseY);
  void syncEditor();

  bool overlayOpen() const { return volPopupOpen_; }
  bool overlayContains(float x, float y) const;
  bool overlayMouseDown(float x, float y);
  void closeOverlay() { volPopupOpen_ = false; }

  // ---- Shared playtest view (realtime collaboration)
  // Host side: whether the "watch together" button is offered, and the current sharing state.
  void setShareState(bool canShare, bool sharing, int viewers) {
    canShare_ = canShare;
    sharing_ = sharing;
    shareViewers_ = viewers;
  }
  std::function<void()> onShareToggle;  // host pressed "watch together" / "stop sharing"
  bool hasPlayState() const { return mode_ == Mode::Play && hasPlay_; }
  // withTiming=false leaves out animation ages, giving a stable value to detect real changes.
  Json exportPlayState(bool withTiming = true) const;
  // Viewer side: mirrors the host's playtest; only the host can operate it.
  void startSpectating(const std::wstring& hostName);
  void stopSpectating();
  bool spectating() const { return spectating_; }
  void applyRemotePlayState(const Json& state);
  std::function<void()> onLeaveSpectate;  // viewer pressed "leave"

  bool mouseDown(float x, float y);
  bool mouseMove(float x, float y);
  bool mouseUp(float x, float y);
  bool wheel(float x, float y, float delta);
  bool key(UINT vk);

 private:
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

  struct Hit {
    RectF rect;
    std::function<void()> act;
  };

  void addHit(const RectF& r, std::function<void()> act) { hits_.push_back({r, std::move(act)}); }
  bool fireHit(float x, float y);

  SimState buildStageSnapshot(const std::string& selectedNodeId) const;
  SimState makeFreshSimBase() const;
  void runUntilPause(const std::string& startId, SimState st);
  void startPlaytest(const std::string& fromNodeId, bool startWithTitle);
  void advanceDialogue();
  void selectChoice(const std::string& handleId);
  void submitInput();
  void finishVideo();
  void triggerPluginAction(const std::string& action, const std::string& arg, bool fromCalledScreen);

  void playBgmId(const std::string& audioId, float volume, bool loop);
  void playSfxId(const std::string& audioId, float volume);
  void playVoiceId(const std::string& audioId, float volume);
  void playTypingTick(const std::string& speakerId);

  void tickPlaytest();
  void paintViewport(const RectF& container, const SimState& st, bool isTheater, float mouseX, float mouseY);
  void paintVolumeButton(float& rx, float y, float h, float mouseX, float mouseY);
  void applyVolumeFromX(float x);
  bool isEditableNode(const Json*& nodeOut, std::string& charIdOut) const;

  Host h_;
  RectF bounds_;
  RectF stageRect_;
  RectF editableCharRect_;
  RectF resizeHandleRect_;
  RectF inputBoxRect_;
  bool inputBoxVisible_ = false;
  float stageScale_ = 1.0f;
  float gameW_ = 1280.0f, gameH_ = 720.0f;

  Mode mode_ = Mode::Stage;
  bool expanded_ = false;
  SimState play_;
  bool hasPlay_ = false;

  // Stage snapshot cache/replay tracking
  std::string lastSelId_;
  std::string stagePreviewScreen_;
  double animReplaySec_ = 0.0;

  // Typewriter state
  size_t visibleChars_ = 99999;
  size_t totalChars_ = 0;
  double lastCharSec_ = 0.0;

  // Interactive hover/drag state
  int hoveredChoice_ = -1;
  std::string hoveredTitleAction_;
  std::vector<std::pair<RectF, int>> choiceHits_;         // screen DIPs
  std::vector<std::pair<RectF, std::string>> titleHits_;  // screen DIPs
  std::vector<Hit> hits_;

  bool draggingChar_ = false;
  bool resizingChar_ = false;
  bool draggingVol_ = false;
  bool volPopupOpen_ = false;
  double resizeStartY_ = 0.0;
  double resizeStartScale_ = 1.0;
  RectF volBtnRect_;
  RectF volPopupRect_;
  RectF volMuteRect_;
  RectF volTrackRect_;
  float lastNonZeroVol_ = 0.85f;

  // Input prompt draft
  std::wstring inputDraft_;

  bool canShare_ = false;
  bool sharing_ = false;
  int shareViewers_ = 0;
  bool spectating_ = false;
  std::wstring spectateHost_;
  void paintShareStrip(const RectF& strip, float mouseX, float mouseY);

  // Video cutscene player
  VideoPlayer video_;
  std::string activeVideoPath_;
};
