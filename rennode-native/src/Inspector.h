#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "Form.h"
#include "GraphView.h"
#include "Media.h"
#include "Project.h"

// Properties panel of the selected node (rennode-studio/src/components/NodeInspector.tsx).
class Inspector : public Form {
 public:
  struct Host {
    Gfx* gfx = nullptr;
    TextEditor* editor = nullptr;
    Popup* popup = nullptr;
    ProjectDoc* doc = nullptr;
    GraphView* graph = nullptr;
    AudioEngine* audio = nullptr;
    std::function<void()> invalidate;
    std::function<void(const std::wstring&)> toast;
    std::function<void(const std::string&)> playFromNode;
    std::function<void()> replayAnim;
    std::function<void(const std::wstring& title, std::function<void(const std::string& fontId)>)> pickSystemFont;
  };

  void attach(const Host& host) {
    bind(host.gfx, host.editor, host.popup, host.invalidate);
    doc_ = host.doc;
    graph_ = host.graph;
    audio_ = host.audio;
    toast_ = host.toast;
    playFromNode_ = host.playFromNode;
    replayAnim_ = host.replayAnim;
    pickSystemFont_ = host.pickSystemFont;
  }
  void paint(const RectF& bounds, float mouseX, float mouseY);
  void syncEditor() { Form::syncEditor("insp:"); }
  bool mouseDown(float x, float y);
  bool mouseMove(float x, float y) { return formMouseMove(x, y); }
  bool mouseUp(float, float) { return formMouseUp(); }
  bool wheel(float x, float y, float delta);
  bool contains(float x, float y) const { return bounds_.contains(x, y); }

  // @/# tag suggestions of the dialogue text, drawn over everything.
  void paintOverlay(float viewW, float viewH);
  bool overlayContains(float x, float y) const;
  void overlayMouseMove(float x, float y);
  void overlayClick(float x, float y);
  bool overlayWheel(float x, float y, float delta);

 private:
  void sliderStarted() override { doc_->breakMerge(); }
  void sliderFinished() override { doc_->breakMerge(); }

  // ---- data
  Json* node();
  // Mutates the node's data with undo history (typing in one field merges into one step).
  void edit(const std::string& field, bool newStep, const std::function<void(Json&)>& fn);
  void set(const std::string& field, Json value, bool newStep = false);
  std::string key(const std::string& field) const { return "insp:" + id_ + ":" + field; }

  // ---- forms
  void paintHeader(const Json& n);
  void paintBody(const Json& n);
  void formMemo(const Json& d);
  void formDialogue(const Json& d);
  void formChoice(const Json& d);
  void formEvent(const Json& d);
  void formIf(const Json& d);
  void formAudio(const std::string& type, const Json& d);
  void formCharacter(const Json& d);
  void formCharacterAnim(const Json& d);
  void formCharacterMove(const Json& d);
  void formBg(const Json& d);
  void formSimple(const std::string& type, const Json& d);
  void conditionEditor(const std::string& prefix, const Json& cond, std::function<void(std::function<void(Json&)>)> editCond, bool compact);
  void positionPresets(const Json& d);

  void detectTags();
  void openTagMenu(wchar_t trigger);
  void applyTag(size_t index);
  bool tagKey(UINT vk);

  ProjectDoc* doc_ = nullptr;
  GraphView* graph_ = nullptr;
  AudioEngine* audio_ = nullptr;
  std::function<void(const std::wstring&)> toast_;
  std::function<void(const std::string&)> playFromNode_;
  std::function<void()> replayAnim_;
  std::function<void(const std::wstring&, std::function<void(const std::string&)>)> pickSystemFont_;
  bool tagOpen_ = false;
  wchar_t tagTrigger_ = L'@';
  int tagStart_ = 0;
  std::wstring tagQuery_;
  size_t tagActive_ = 0;
  float tagScroll_ = 0;
  RectF tagAnchor_, tagFrame_;
  std::string tagFieldKey_;
  std::vector<std::pair<RectF, size_t>> tagRows_;
  RectF bounds_, body_;
  float scroll_ = 0, contentH_ = 0;
  std::string id_;
  std::vector<std::string> vars_;
};
