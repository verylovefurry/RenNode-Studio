#pragma once
#include <functional>
#include <string>
#include <vector>

#include "CodeDoctor.h"
#include "Gfx.h"
#include "GraphView.h"
#include "Project.h"

// Floating Code Doctor panel over the node graph canvas (port of CodeDoctorPanel.tsx).
class CodeDoctorPanel {
 public:
  struct Host {
    Gfx* gfx = nullptr;
    ProjectDoc* doc = nullptr;
    GraphView* graph = nullptr;
    std::function<void()> invalidate;
    std::function<void()> changed;
    std::function<void(const std::wstring&)> toast;
    std::function<void(const std::string&)> focusNode;
  };

  void attach(const Host& host) { h_ = host; }
  void projectChanged();
  void refresh();

  bool isOpen() const { return open_; }
  void setOpen(bool on);
  void toggle() { setOpen(!open_); }
  int activeCount() const;
  bool hasActiveErrors() const;

  void paint(const RectF& graphBounds, float mouseX, float mouseY);
  bool contains(float x, float y) const { return open_ && frame_.contains(x, y); }
  bool mouseDown(float x, float y);
  bool wheel(float x, float y, float delta);

 private:
  enum class Tab { Active, Deferred, Ignored };
  struct Hit {
    RectF rect;
    std::function<void()> act;
  };

  void addHit(const RectF& r, std::function<void()> act) { hits_.push_back({r, std::move(act)}); }
  std::wstring nodeLabel(const std::string& nodeId) const;
  std::wstring scriptTitle(const std::string& scriptId) const;
  void applyFix(const DoctorIssue& issue);
  void setDecision(const std::string& issueId, const std::string& decision);

  Host h_;
  bool open_ = false;
  Tab tab_ = Tab::Active;
  bool chapterOnly_ = false;
  RectF frame_;
  float scroll_ = 0.0f;
  float contentH_ = 0.0f;
  std::vector<DoctorIssue> issues_;
  std::vector<Hit> hits_;
};
