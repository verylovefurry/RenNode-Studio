#pragma once
#include <functional>
#include <string>

#include "Form.h"
#include "Project.h"

// "변수 및 설정" tab (rennode-studio/src/components/PluginsVariablesView.tsx): text output and typing
// sound settings, game resolution, event variables and local Ren'Py/Python plugins.
class VariablesView : public Form {
 public:
  struct Host {
    Gfx* gfx = nullptr;
    TextEditor* editor = nullptr;
    Popup* popup = nullptr;
    ProjectDoc* doc = nullptr;
    std::function<void()> invalidate;
    std::function<void()> changed;  // schedule a save
    std::function<void(const std::wstring&)> toast;
  };

  void attach(const Host& host) {
    bind(host.gfx, host.editor, host.popup, host.invalidate);
    h_ = host;
  }
  void projectChanged() { scroll_ = 0; }
  void paint(const RectF& bounds, float mouseX, float mouseY);
  void syncEditor() { Form::syncEditor("vars:"); }
  bool mouseDown(float x, float y);
  bool mouseMove(float x, float y) { return formMouseMove(x, y); }
  bool mouseUp(float, float) { return formMouseUp(); }
  bool wheel(float x, float y, float delta);

 private:
  Json& project() { return h_.doc->json(); }
  Json& settings();
  Json& array(const char* key);
  void touched();
  RectF section(float innerH, Glyph glyph, uint32_t glyphColor, const std::wstring& title, const std::wstring& aside = L"");

  Host h_;
  RectF bounds_;
  float scroll_ = 0, contentH_ = 0;
  bool defaultsSet_ = false;
  std::wstring varName_, varDefault_ = L"false", plugName_, plugDesc_, plugCode_;
  std::string varType_ = "boolean";
  bool varPersistent_ = false;
  bool sysMsgOpen_ = false;
};
