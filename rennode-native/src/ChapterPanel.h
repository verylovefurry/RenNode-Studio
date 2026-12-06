#pragma once
#include <functional>
#include <string>
#include <vector>

#include "Form.h"
#include "GraphView.h"
#include "Project.h"

// The chapter script list at the top of the node editor's sidebar (NodeGraphWorkspace.tsx ChapterPanel):
// one .rpy file per chapter; add, rename, delete, and .rpy files brought in as chapters.
class ChapterPanel : public Form {
 public:
  struct Host {
    Gfx* gfx = nullptr;
    TextEditor* editor = nullptr;
    Popup* popup = nullptr;
    ProjectDoc* doc = nullptr;
    GraphView* graph = nullptr;
    HWND owner = nullptr;
    std::function<void()> invalidate;
    std::function<void()> changed;     // project data edited: schedule a save
    std::function<void()> importRpy;   // the .rpy import button
  };
  void attach(const Host& h) {
    bind(h.gfx, h.editor, h.popup, h.invalidate);
    h_ = h;
  }
  void projectChanged();  // another project opened: drop the open editor row
  // Height the list wants for its rows (the open editor row is taller).
  float contentHeight() const;
  // `head` is the title row, `list` the scrolling rows under it.
  void paint(const RectF& head, const RectF& list, float mouseX, float mouseY);
  bool mouseDown(float x, float y, bool dblclk);
  bool rightClick(float x, float y);
  bool mouseMove(float x, float y) { return formMouseMove(x, y); }
  bool mouseUp(float, float) { return formMouseUp(); }
  bool wheel(float x, float y, float delta);
  bool contains(float x, float y) const { return area_.contains(x, y); }
  void syncEditor() { Form::syncEditor("chap:"); }

 private:
  struct Editing {
    bool open = false;
    std::string id;  // empty: a new chapter
    std::wstring title, fileName, error;
  };
  struct Row {
    RectF rect;
    std::string id;
  };
  void startCreate();
  void startEdit(const std::string& id);
  void submit();
  void confirmDelete(const std::string& id);
  void paintEditor(const RectF& box);
  void wireKeys();
  float editorHeight() const;
  size_t nodeCount(const std::string& scriptId) const;

  Host h_;
  Editing edit_;
  RectF area_, list_;
  float scroll_ = 0;
  bool escPending_ = false;
  std::vector<Row> rows_;
};
