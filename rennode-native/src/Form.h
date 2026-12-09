#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "Gfx.h"
#include "Icons.h"
#include "Ui.h"

// Parses an <input type="number"> value the way Number(e.target.value) does; false while incomplete.
bool ParseJsNumberInput(const std::wstring& raw, double& out);

// Immediate-mode form building blocks shared by the inspector and the asset screens: every paint lays
// controls out again, registering clickable regions and text fields that only count inside the clip
// region they were drawn in. Typing happens in the shared native TextEditor.
class Form {
 public:
  bool capturing() const { return !dragKey_.empty(); }
  bool overClickable(float x, float y) const;
  bool overText(float x, float y) const;
  void focusNext(bool backwards);  // Tab / Shift+Tab from the editor

 protected:
  enum class Btn { Primary, Ghost, Apricot };
  struct Hit {
    RectF rect;
    std::function<void()> act;
    RectF clip;
  };
  struct Field {
    TextEditor::Spec spec;
    RectF clip;
  };
  struct Slider {
    std::string key;
    RectF track;
    double min, max, step;
    std::function<void(double)> set;
    RectF clip;
  };

  void bind(Gfx* gfx, TextEditor* editor, Popup* popup, std::function<void()> invalidate) {
    gfx_ = gfx;
    editor_ = editor;
    popup_ = popup;
    invalidate_ = std::move(invalidate);
  }
  void beginForm(float mouseX, float mouseY);
  void addHit(const RectF& r, std::function<void()> act);
  void syncEditor(const std::string& prefix);
  bool formMouseDown(float x, float y);  // true when something took the click
  bool formMouseMove(float x, float y);
  bool formMouseUp();
  virtual void sliderStarted() {}
  virtual void sliderFinished() {}

  // ---- layout (y_ advances down the column col_)
  RectF take(float h);
  void gap(float g = 16) { y_ += g; }
  RectF field(const std::wstring& label, float h);  // label above a control, full width
  std::vector<RectF> fieldRow(const std::vector<std::wstring>& labels, float h);
  std::vector<RectF> split(const RectF& r, int n, float gap = 8) const;
  void label(const RectF& r, const std::wstring& s);

  // ---- controls
  void textInput(const std::string& key, const RectF& box, const std::wstring& value, std::function<void(const std::wstring&)> onChange,
                 bool mono = false, const std::vector<std::string>* suggestions = nullptr, const std::wstring& placeholder = L"");
  void passwordInput(const std::string& key, const RectF& box, const std::wstring& value, std::function<void(const std::wstring&)> onChange,
                     const std::wstring& placeholder = L"");
  void textArea(const std::string& key, const RectF& box, const std::wstring& value, std::function<void(const std::wstring&)> onChange,
                bool mono, bool code, float fontSize, float lineHeight, const std::wstring& placeholder = L"");
  void numberInput(const std::string& key, const RectF& box, double value, std::function<void(double)> onChange);
  void select(const RectF& box, std::vector<PopupItem> items, const std::wstring& display, std::function<void(int)> onPick, bool mono = false);
  void button(const RectF& box, const std::wstring& label, Btn style, bool active, std::function<void()> act, Glyph glyph = Glyph::File,
              bool withGlyph = false, float fontSize = 13.5f);
  void checkbox(const RectF& row, const std::wstring& label, bool checked, std::function<void(bool)> onToggle, bool quiet = false);
  void slider(const std::string& key, const RectF& box, double value, double min, double max, double step, std::function<void(double)> onChange);
  void iconButton(const RectF& box, Glyph glyph, uint32_t color, bool enabled, std::function<void()> act);
  void note(const std::wstring& text, uint32_t bg, uint32_t fg, uint32_t border = 0);
  void card(const RectF& box, bool selected, std::function<void()> act);
  void drawFrame(const RectF& box, bool focused, bool hover);

  Gfx* gfx_ = nullptr;
  TextEditor* editor_ = nullptr;
  Popup* popup_ = nullptr;
  std::function<void()> invalidate_;
  float mouseX_ = -1, mouseY_ = -1;
  float y_ = 0;
  RectF col_;   // current column (x, w)
  RectF clip_;  // visible region the controls being drawn belong to
  std::vector<Hit> hits_;
  std::vector<Field> fields_;
  std::vector<Slider> sliders_;
  std::string dragKey_;
};
