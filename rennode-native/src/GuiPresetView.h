#pragma once
#include <windows.h>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "CollabClient.h"
#include "CursorMotion.h"
#include "Form.h"
#include "GameScreens.h"
#include "GuiModel.h"
#include "Project.h"
#include "Shortcuts.h"

// "GUI 프리셋" tab (rennode-studio/src/components/GuiPresetStudioView.tsx): the preset list, the
// drag-to-position editor for every Ren'Py screen of a preset (guides, alignment, clipboard, zoom) and
// the side panels for the selected element, the screen, fonts and the preset itself.
class GuiPresetView : public Form {
 public:
  struct Host {
    Gfx* gfx = nullptr;
    TextEditor* editor = nullptr;
    Popup* popup = nullptr;
    ProjectDoc* doc = nullptr;
    HWND owner = nullptr;
    std::function<void()> invalidate;
    std::function<void()> changed;  // project data edited: schedule a save
    std::function<bool()> saveNow;
    std::function<void(const std::wstring&)> toast;
    // a font role change would not reach places with their own font: ask (apply(true) clears them)
    std::function<void(const std::wstring& role, const std::vector<std::pair<std::wstring, int>>& groups, std::function<void(bool)> apply)> askFontChange;
    // opens the searchable system font picker and calls back with the added project font id
    std::function<void(const std::wstring& title, std::function<void(const std::string& fontId)>)> pickSystemFont;
  };

  void attach(const Host& host) {
    bind(host.gfx, host.editor, host.popup, host.invalidate);
    h_ = host;
  }
  void projectChanged();
  void paint(const RectF& bounds, float mouseX, float mouseY);
  void syncEditor() { Form::syncEditor("gui:"); }
  bool mouseDown(float x, float y, bool ctrl, bool shift);
  bool mouseMove(float x, float y, bool shift);
  bool mouseUp(float x, float y);
  bool wheel(float x, float y, float delta, bool horizontal);
  bool key(UINT vk, bool ctrl, bool shift);
  bool keyUp(UINT vk);
  bool capturing() const { return drag_ != Drag::None || Form::capturing(); }
  LPCWSTR cursor(float x, float y) const;
  void setRemotePeers(std::vector<RemotePeer> peers);
  // Called on the collab timer: sends a held-back move, and a final zero-velocity sample once the pointer rests.
  void flushPresence();
  bool cursorsAnimating() const { return cursors_.animating(PeerCursorSmoother::NowMs()); }
  // Current location, for collab presence and the team panel.
  std::string currentPresetId() { return presetIdOf(); }
  const std::string& currentScreen() const { return screen_; }
  // Jumps to a preset and screen (a teammate's location); unknown ids keep the current ones.
  void showScreen(const std::string& presetId, const std::string& screen);
  std::function<void(const std::string& presetId, const std::string& screen, const std::string& selectedId,
                     float gx, float gy, float vx, float vy, bool hasCursor)> onLocalPresence;  // velocity: stage units/s

 private:
  enum class Drag { None, Move, Resize, Guide, ScrollX, ScrollY };
  enum class Side { Layout, Fonts, Preset };
  enum class Align { Left, HCenter, Right, Top, VCenter, Bottom };
  struct Frac {  // element rectangle in screen fractions
    std::string id;
    double left, right, top, bottom;
  };

  // ---- data
  Json& project() { return h_.doc->json(); }
  Json* preset();
  std::string presetIdOf();
  // Edits the current preset in place, recording an undo step (merged with recent edits unless newStep).
  void update(const std::function<void(Json&)>& fn, bool newStep = false);
  void touched();
  std::vector<GuiElement> elements();
  std::vector<std::string> liveSel();
  std::optional<GuiBox> boxOf(const Json& p, const std::string& id);
  void select(const std::string& id, bool additive);
  void selectOnly(const std::string& id);
  double W() const { return W_; }
  double H() const { return H_; }

  // ---- commands
  void undo();
  void redo();
  void cmdCopy();
  void cmdCut();
  void cmdPaste();
  void cmdDuplicate();
  void cmdDelete();
  void cmdSelectAll();
  void deselect();
  std::vector<Json> selectedLayers();
  std::vector<Json> cloneLayers(const std::vector<Json>& layers, double offset);
  void placeLayers(const std::vector<Json>& layers);
  void removeLayers(const std::vector<std::string>& ids);
  void addGuide(char axis);
  void deleteGuide(const std::string& id);
  void align(Align mode);
  void distribute(char axis, int ref);
  void spaceEvenly(char axis);
  std::vector<Frac> selectedRects();
  void moveBy(const std::vector<std::pair<std::string, std::pair<double, double>>>& moves);
  void nudge(double dx, double dy);
  void addAsset(const std::string& kind);
  void addImageLayer();
  void resetScreen();
  void duplicatePreset();
  void exportZip();
  void importZip();
  void deletePreset();
  bool pickGuiImage(std::string& rel, std::optional<GuiBox>* natural = nullptr);
  std::optional<std::pair<double, double>> naturalOf(const std::string& rel);

  // ---- painting
  void paintPresetList(const RectF& r);
  void paintScreenBar(const RectF& r);
  float paintToolbar(const RectF& r);  // returns the height used
  void paintCanvas(const RectF& r);
  void paintStageOverlay();
  void paintSide(const RectF& r);
  void paintArrange();
  void paintAssets();
  void paintSelected();
  void paintScreenSettings();
  void paintPresetTab();
  void paintFontsTab();
  // side panel building blocks
  RectF sectionHead(const std::wstring& title, const std::wstring& aside = L"");  // returns the title row
  void toolButton(const RectF& box, Glyph glyph, bool enabled, std::function<void()> act);
  void patchLayer(const std::string& lid, const std::function<void(Json&)>& fn);
  void updateButton(const std::string& bid, const std::function<void(Json&)>& fn);
  void setGm(const std::function<void(Json&)>& fn);
  void setSlots(const std::function<void(Json&)>& fn);
  void fitSlots(Json& gm, const std::string& layout);
  RectF labelled(const std::wstring& label, float h);
  void colorBox(const RectF& box, const std::string& value, std::function<void(const std::string&)> onChange);
  void imageRow(const std::wstring& label, const std::string& path, std::function<void()> onPick, std::function<void()> onClear);
  void fontSelect(const RectF& box, const std::string& value, const std::wstring& inherit, std::function<void(const std::string&)> onChange);
  void segmented(const std::wstring& label, const std::vector<std::pair<std::string, std::wstring>>& options, const std::string& value,
                 std::function<void(const std::string&)> onChange);
  void positionFields(const GuiBox& box, const std::string& id);
  void ghostButton(const std::wstring& label, Glyph glyph, std::function<void()> act, uint32_t color = 0);
  void naturalButton(const std::string& path, std::function<void(double, double)> apply);
  void buttonStyleFields(const std::string& keyBase, const std::string& color, const std::string& hover, double size,
                         std::function<void(const std::string&, const std::string&, double)> onChange);

  // ---- canvas geometry
  float zoom() const { return zoom_ ? *zoom_ : fit_; }
  void zoomAt(float next, float mx, float my);
  float sx(float gx) const { return stage_.x + gx * scale_; }
  float sy(float gy) const { return stage_.y + gy * scale_; }
  RectF screenRect(const RectF& g) const { return {sx(g.x), sy(g.y), g.w * scale_, g.h * scale_}; }
  const ScreenItem* itemAt(float x, float y) const;
  const ScreenItem* itemById(const std::string& id) const;
  int guideAt(float x, float y) const;
  RectF handleRect(const ScreenItem& it) const;
  void applyDrag(float x, float y, bool shift);
  void onChange(const std::string& id, const GuiBox& box);

  Host h_;
  RectF bounds_, canvas_, viewport_, stage_, sideBody_, listBody_;
  double W_ = 1280, H_ = 720;
  std::string presetId_, screen_ = "title";
  std::vector<std::string> sel_;  // last = primary
  std::string guideSel_, refX_, refY_;
  std::optional<float> zoom_;
  float fit_ = 0.5f, scale_ = 0.5f;
  float scrollX_ = 0, scrollY_ = 0, contentW_ = 0, contentH_ = 0;
  bool pendingAnchor_ = false;
  float anchorRatio_ = 1, anchorMx_ = 0, anchorMy_ = 0, anchorSl_ = 0, anchorSt_ = 0;
  bool showChoices_ = true, shortcutsOpen_ = true, addMenuOpen_ = false;
  Side side_ = Side::Layout;
  float sideScroll_[3] = {0, 0, 0}, sideContentH_ = 0, listScroll_ = 0, listContentH_ = 0;
  std::vector<ScreenItem> items_;
  ClickTargets overlay_;  // shortcut panel
  RectF shortcutRect_;
  RectF hScroll_, vScroll_;

  Drag drag_ = Drag::None;
  std::string dragId_;
  float downX_ = 0, downY_ = 0, lastX_ = 0, lastY_ = 0, dragScroll0_ = 0;
  GuiBox dragStart_;
  RectF dragFrame_;  // screen pixels of the element's positioning frame
  float dragAx_ = 0;
  Resize dragResize_ = Resize::None;
  std::map<std::string, GuiBox> dragStartBoxes_;
  bool dragGroup_ = false;
  bool firstSection_ = true;
  std::vector<RemotePeer> remotePeers_;
  void sendPresence(double nowMs, bool stopped);
  double lastPresenceMs_ = 0.0;
  std::string lastSentSel_;
  std::string presSel_;
  PointerVelocity pointerVel_;
  float presX_ = 0.0f, presY_ = 0.0f;
  bool presOver_ = false;
  bool presPending_ = false;
  bool presStopped_ = true;
  PeerCursorSmoother cursors_;
};
