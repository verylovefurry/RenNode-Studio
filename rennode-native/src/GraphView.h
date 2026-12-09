#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Cards.h"
#include "CollabClient.h"
#include "CursorMotion.h"
#include "Gfx.h"
#include "Project.h"
#include "RenpyCompiler.h"

class Popup;

// The node canvas of one chapter: pan/zoom, cards and curved lines, selection, dragging, connecting,
// picking a line up from an input hole, editing commands and the shortcut panel.
class GraphView {
 public:
  enum class ViewMode { Node = 0, Split = 1, Code = 2 };

  void attach(ProjectDoc* doc, Gfx* gfx) {
    doc_ = doc;
    gfx_ = gfx;
  }
  void setScript(const std::string& scriptId);
  const std::string& scriptId() const { return scriptId_; }
  void setBounds(const RectF& r) { bounds_ = r; }
  const RectF& bounds() const { return bounds_; }
  ViewMode viewMode() const { return viewMode_; }
  void setViewMode(ViewMode m);
  void getMinimapSize(float& w, float& h) const {
    w = minimapW_;
    h = minimapH_;
  }
  void setMinimapSize(float w, float h);
  void paint();

  // Mouse/keyboard in client DIPs; each returns true when the view needs repainting.
  bool mouseDown(float x, float y, int button, bool shift, bool ctrl);
  bool rightClick(float x, float y, HWND owner, Popup& popup);
  bool mouseMove(float x, float y);
  bool mouseUp(float x, float y, int button);
  bool wheel(float x, float y, float delta, bool horizontal);
  bool key(UINT vk, bool ctrl, bool shift);
  bool capturing() const { return mode_ != Mode::None; }
  LPCWSTR cursor() const;
  LPCWSTR hoverCursor(float x, float y) const;

  // Commands (also used by the shortcut panel)
  void undo();
  void redo();
  void copy();
  void cut();
  void paste();
  void duplicate();
  void selectAll();
  void deleteSelection();
  void autoLayout();
  void fitView();
  bool hasViewport() const { return !needFit_; }
  void getViewport(float& panX, float& panY, float& zoom) const {
    panX = panX_;
    panY = panY_;
    zoom = zoom_;
  }
  void setViewport(float panX, float panY, float zoom);
  void documentReplaced();  // project switched or changed outside the view
  void invalidateLayouts() {
    layouts_.clear();
    codeDirty_ = true;
  }  // data the cards show changed elsewhere (asset names, paths)

  // Adds a node of `type` (at a world position when given, else next to the selection) and selects it.
  std::string addNode(const std::string& type, const D2D1_POINT_2F* worldPos = nullptr, bool autoLink = true);
  // Node whose properties the inspector shows (last clicked / added).
  const std::string& primary() const { return primary_; }
  void selectOnly(const std::string& id);
  // Switches chapter if needed, selects the node, and centers the canvas on it.
  void focusNode(const std::string& id, bool select = true);
  // Shows a chapter centred on a world point (a teammate's cursor) without changing the selection.
  void centerOn(const std::string& scriptId, float wx, float wy);
  // The inspector edited a node's data: re-measure its card and schedule a save.
  void nodeDataChanged(const std::string& id);
  float worldX(float sx) const { return toWorldX(sx); }
  float worldY(float sy) const { return toWorldY(sy); }

  size_t chapterNodeCount() const;
  std::function<void()> onChanged;                    // the project was edited (schedule a save)
  std::function<void(const std::wstring&)> onToast;  // short status message
  std::function<void()> onSave;                      // Ctrl+S
  std::function<void(const std::string&, float, float, float)> onViewportSave;
  std::function<bool(const std::string&, float&, float&, float&)> onViewportLoad;
  std::function<void()> onPrefsChanged;
  std::function<void(const std::string&)> onPlayFromNode;
  void setRemotePeers(std::vector<RemotePeer> peers);
  // Velocity is in world units per second; it shapes the curve teammates draw between samples.
  std::function<void(float wx, float wy, float vx, float vy, bool hasCursor, const std::string& selectedNodeId)> onLocalPresence;
  // Called on the collab timer: sends a held-back move, and a final zero-velocity sample once the pointer rests.
  void flushPresence();
  bool cursorsAnimating() const { return cursors_.animating(PeerCursorSmoother::NowMs()); }

 private:
  enum class Mode { None, Pan, Box, Drag, Connect, Rewire, MinimapPan, MinimapResize, SplitResize };
  struct Hit {
    enum Kind { None, Node, Target, Source, Edge } kind = None;
    Json* node = nullptr;
    std::string handle;  // source handle id
    Json* edge = nullptr;
  };
  struct Item {
    Json* node;
    const CardLayout* layout;
    RectF rect;  // world
  };
  struct MinimapMap {
    float wx0 = 0, wy0 = 0;
    float ox = 0, oy = 0;
    float scale = 1.0f;
    bool valid = false;
  };
  struct CodeTab {
    std::wstring label;
    std::string content;
  };

  // view helpers
  float toWorldX(float sx) const { return (sx - bounds_.x - panX_) / zoom_; }
  float toWorldY(float sy) const { return (sy - bounds_.y - panY_) / zoom_; }
  void computeRegions();
  void collect();
  const CardLayout& layoutOf(Json& node);
  Hit hitTest(float wx, float wy);
  Json* nodeById(const std::string& id);
  Json* edgeById(const std::string& id);
  const Item* itemById(const std::string& id) const;
  D2D1_POINT_2F sourcePoint(const Item& it, const std::string& handle) const;
  void drawEdge(D2D1_POINT_2F a, D2D1_POINT_2F b, uint32_t color, float width, bool arrow);
  void drawModeSwitcher(float x, float y, float maxW);
  void drawOverlay();
  void drawMinimap();
  void drawCodePanel();
  void refreshCompiledCode();
  MinimapMap computeMinimapMap(const RectF& mm) const;
  void panToMinimapPoint(float x, float y, const MinimapMap& map);
  bool overlayClick(float x, float y);
  void changed(bool layoutAffected);
  bool isSelected(const std::string& id) const { return sel_.count(id) > 0; }
  std::vector<std::string> selectedIds() const;
  void connect(const std::string& source, const std::string& handle, const std::string& target);
  void reconnect(const std::string& edgeId, const std::string& newTarget);
  Json* dropTargetAt(float wx, float wy);

  ProjectDoc* doc_ = nullptr;
  Gfx* gfx_ = nullptr;
  std::string scriptId_;
  RectF bounds_;
  float panX_ = 0, panY_ = 0, zoom_ = 1;
  bool needFit_ = true;

  std::vector<Item> items_;  // chapter nodes, in drawing order
  std::unordered_map<std::string, size_t> itemIndex_;
  std::unordered_map<std::string, CardLayout> layouts_;

  std::unordered_set<std::string> sel_;
  std::string primary_, selEdge_;

  Mode mode_ = Mode::None;
  float downX_ = 0, downY_ = 0, curX_ = 0, curY_ = 0;
  bool moved_ = false, dragPushed_ = false;
  std::unordered_map<std::string, std::pair<double, double>> dragStart_;
  std::string linkFrom_, linkHandle_, rewireEdge_, hoverTarget_;
  float panStartX_ = 0, panStartY_ = 0;
  bool boxAdditive_ = false;

  bool shortcutsOpen_ = true;
  std::vector<std::pair<RectF, std::function<void()>>> overlayButtons_;
  RectF shortcutPanel_;
  int overlayHot_ = -1;

  // View mode, split code viewer, and interactive resizable minimap
  ViewMode viewMode_ = ViewMode::Node;
  RectF canvasRect_, codeRect_, splitBarRect_, modeBarRect_;
  float splitRatio_ = 0.56f;
  bool splitVertical_ = false;

  float minimapW_ = 212.0f;
  float minimapH_ = 138.0f;
  RectF minimapRect_, minimapResizeRect_;
  MinimapMap mmActiveMap_;
  float mmResizeStartW_ = 212.0f, mmResizeStartH_ = 138.0f;

  bool codeDirty_ = true;
  std::vector<CodeTab> codeTabs_;
  int activeCodeTab_ = 0;
  std::vector<std::wstring> codeLines_;
  float codeScrollY_ = 0.0f;
  float codeContentH_ = 0.0f;
  RectF codeBodyRect_;

  std::vector<RemotePeer> remotePeers_;
  void sendPresence(double nowMs, bool stopped);
  double lastPresenceMs_ = 0.0;
  std::string lastSentPrimary_;
  PointerVelocity pointerVel_;
  float presX_ = 0.0f, presY_ = 0.0f;
  bool presOver_ = false;
  bool presPending_ = false;
  bool presStopped_ = true;
  PeerCursorSmoother cursors_;
};
