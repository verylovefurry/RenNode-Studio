#include "Form.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "Js.h"
#include "Theme.h"
#include "Utf.h"

namespace {
constexpr float kLabelGap = 6;
std::wstring W(const std::string& s) { return Widen(s); }
}  // namespace

bool ParseJsNumberInput(const std::wstring& raw, double& out) {
  std::wstring s = raw;
  while (!s.empty() && iswspace(s.back())) s.pop_back();
  size_t start = 0;
  while (start < s.size() && iswspace(s[start])) ++start;
  s = s.substr(start);
  if (s.empty()) {
    out = 0;
    return true;
  }
  wchar_t* end = nullptr;
  double v = std::wcstod(s.c_str(), &end);
  if (!end || *end != L'\0' || !std::isfinite(v)) return false;
  out = v;
  return true;
}

void Form::beginForm(float mouseX, float mouseY) {
  mouseX_ = mouseX;
  mouseY_ = mouseY;
  hits_.clear();
  fields_.clear();
  sliders_.clear();
}

void Form::addHit(const RectF& r, std::function<void()> act) { hits_.push_back({r, std::move(act), clip_}); }

// ---------------------------------------------------------------------------------------------------
// Layout helpers

RectF Form::take(float h) {
  RectF r{col_.x, y_, col_.w, h};
  y_ += h;
  return r;
}

std::vector<RectF> Form::split(const RectF& r, int n, float g) const {
  std::vector<RectF> out;
  float w = (r.w - g * (n - 1)) / n;
  for (int i = 0; i < n; ++i) out.push_back({r.x + i * (w + g), r.y, w, r.h});
  return out;
}

void Form::label(const RectF& r, const std::wstring& s) { gfx_->text(s, r, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::muted); }

RectF Form::field(const std::wstring& text, float h) {
  // Long labels wrap instead of being cut off.
  int lines = std::max(1, gfx_->countLines(text, col_.w, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, 18));
  RectF l = take(18.0f * lines);
  if (lines == 1) label(l, text);
  else gfx_->textBlock(text, l, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::muted, 18, lines);
  y_ += kLabelGap;
  RectF c = take(h);
  gap();
  return c;
}

std::vector<RectF> Form::fieldRow(const std::vector<std::wstring>& labels, float h) {
  RectF row = take(18 + kLabelGap + h);
  gap();
  std::vector<RectF> out;
  auto cols = split(row, static_cast<int>(labels.size()));
  for (size_t i = 0; i < cols.size(); ++i) {
    label({cols[i].x, cols[i].y, cols[i].w, 18}, labels[i]);
    out.push_back({cols[i].x, cols[i].y + 18 + kLabelGap, cols[i].w, h});
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------
// Controls

void Form::drawFrame(const RectF& box, bool focused, bool hover) {
  gfx_->fillRound(box, theme::radiusInner, theme::paper);
  gfx_->strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, focused ? theme::accent : hover ? theme::ruleStrong : theme::rule);
}

void Form::textInput(const std::string& k, const RectF& box, const std::wstring& value, std::function<void(const std::wstring&)> onChange, bool mono,
                          const std::vector<std::string>* suggestions, const std::wstring& placeholder) {
  bool editing = editor_->active() && editor_->key() == k;
  bool hover = box.contains(mouseX_, mouseY_);
  drawFrame(box, editing, hover);
  RectF textBox = box;
  if (suggestions && !suggestions->empty()) {
    // Same suggestions as the browser datalist: a chevron opens the project's variable names.
    RectF chev{box.right() - 30, box.y, 30, box.h};
    DrawGlyph(*gfx_, Glyph::ChevronDown, chev.x + 14, chev.y + box.h / 2, 13, chev.contains(mouseX_, mouseY_) ? theme::ink : theme::muted);
    std::vector<std::string> list = *suggestions;
    auto set = onChange;
    addHit(chev, [this, box, list, set, value] {
                       std::vector<PopupItem> items;
                       for (const auto& v : list) items.push_back({W(v), L"", W(v) == value, false});
                       popup_->open(box, items, [list, set](int i) { set(W(list[static_cast<size_t>(i)])); });
                     });
    textBox.w -= 26;
  }
  if (!editing) {
    TextStyle st{14.0f, DWRITE_FONT_WEIGHT_NORMAL, mono};
    if (value.empty() && !placeholder.empty()) gfx_->text(placeholder, {textBox.x + 10, textBox.y, textBox.w - 20, textBox.h}, st, theme::faint);
    else gfx_->text(value, {textBox.x + 10, textBox.y, textBox.w - 20, textBox.h}, st, theme::ink);
  }
  TextEditor::Spec spec;
  spec.key = k;
  spec.box = textBox;
  spec.text = value;
  spec.mono = mono;
  spec.onChange = std::move(onChange);
  fields_.push_back({spec, clip_});
}

void Form::passwordInput(const std::string& k, const RectF& box, const std::wstring& value, std::function<void(const std::wstring&)> onChange,
                         const std::wstring& placeholder) {
  bool editing = editor_->active() && editor_->key() == k;
  bool hover = box.contains(mouseX_, mouseY_);
  drawFrame(box, editing, hover);
  if (!editing) {
    TextStyle st{14.0f, DWRITE_FONT_WEIGHT_NORMAL, false};
    if (value.empty() && !placeholder.empty()) {
      gfx_->text(placeholder, {box.x + 10, box.y, box.w - 20, box.h}, st, theme::faint);
    } else {
      std::wstring masked(value.size(), L'•');
      gfx_->text(masked, {box.x + 10, box.y, box.w - 20, box.h}, st, theme::ink);
    }
  }
  TextEditor::Spec spec;
  spec.key = k;
  spec.box = box;
  spec.text = value;
  spec.password = true;
  spec.onChange = std::move(onChange);
  fields_.push_back({spec, clip_});
}

void Form::textArea(const std::string& k, const RectF& box, const std::wstring& value, std::function<void(const std::wstring&)> onChange, bool mono, bool code,
                         float fontSize, float lineHeight, const std::wstring& placeholder) {
  bool editing = editor_->active() && editor_->key() == k;
  drawFrame(box, editing, box.contains(mouseX_, mouseY_));
  if (!editing) {
    TextStyle st{fontSize, DWRITE_FONT_WEIGHT_NORMAL, mono};
    RectF inner{box.x + 10, box.y + 7, box.w - 20, box.h - 14};
    int maxLines = std::max(1, static_cast<int>(inner.h / lineHeight));
    gfx_->pushClip(inner);
    if (value.empty()) gfx_->textBlock(placeholder, inner, st, theme::faint, lineHeight, maxLines);
    else gfx_->textBlock(value, inner, st, theme::ink, lineHeight, maxLines);
    gfx_->popClip();
  }
  TextEditor::Spec spec;
  spec.key = k;
  spec.box = box;
  spec.text = value;
  spec.multiline = true;
  spec.mono = mono;
  spec.code = code;
  spec.fontSize = fontSize;
  spec.onChange = std::move(onChange);
  fields_.push_back({spec, clip_});
}

void Form::numberInput(const std::string& k, const RectF& box, double value, std::function<void(double)> onChange) {
  textInput(
      k, box, W(FormatJsNumber(value)),
      [onChange](const std::wstring& s) {
        double v;
        if (ParseJsNumberInput(s, v)) onChange(v);
      },
      true);
}

void Form::select(const RectF& box, std::vector<PopupItem> items, const std::wstring& display, std::function<void(int)> onPick, bool mono) {
  bool open = popup_->isOpen() && box.contains(mouseX_, mouseY_);
  drawFrame(box, false, box.contains(mouseX_, mouseY_) || open);
  gfx_->text(display, {box.x + 10, box.y, box.w - 40, box.h}, {14.0f, DWRITE_FONT_WEIGHT_NORMAL, mono}, theme::ink);
  DrawGlyph(*gfx_, Glyph::ChevronDown, box.right() - 16, box.y + box.h / 2, 13, theme::muted);
  addHit(box, [this, box, items, onPick] { popup_->open(box, items, onPick); });
}

void Form::button(const RectF& box, const std::wstring& text, Btn style, bool active, std::function<void()> act, Glyph glyph, bool withGlyph, float fontSize) {
  Gfx& g = *gfx_;
  bool hover = box.contains(mouseX_, mouseY_);
  uint32_t fg;
  DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_MEDIUM;
  if (style == Btn::Primary || (active && style != Btn::Apricot)) {
    // .btn-primary: accent pill
    g.fillRound(box, std::min(box.h / 2, 999.0f), hover ? theme::accentHi : theme::accent);
    fg = theme::accentInk;
    weight = DWRITE_FONT_WEIGHT_SEMI_BOLD;
  } else if (style == Btn::Apricot && active) {
    g.fillRound(box, theme::radiusInner, hover ? theme::accent2Hover : 0x1FF1B277);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, theme::accent2);
    fg = theme::accent2;
    weight = DWRITE_FONT_WEIGHT_SEMI_BOLD;
  } else if (style == Btn::Apricot) {
    if (hover) g.fillRound(box, theme::radiusInner, theme::accent2Hover);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, hover ? theme::accent2 : theme::accent2Border);
    fg = theme::accent2;
    weight = DWRITE_FONT_WEIGHT_SEMI_BOLD;
  } else {
    // .btn-ghost
    g.fillRound(box, theme::radiusInner, hover ? theme::paper4 : theme::paper3);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, hover ? theme::ruleStrong : theme::rule);
    fg = hover ? theme::ink : theme::ink2;
  }
  TextStyle st{fontSize, weight};
  if (withGlyph) {
    float tw = text.empty() ? 0 : g.measure(text, st);
    float total = 12 + (text.empty() ? 0 : 6 + tw);
    float x = box.x + (box.w - total) / 2;
    DrawGlyph(g, glyph, x + 6, box.y + box.h / 2, 12, fg);
    if (!text.empty()) g.text(text, {x + 18, box.y, tw + 2, box.h}, st, fg);
  } else {
    g.text(text, {box.x + 4, box.y, box.w - 8, box.h}, st, fg, TextAlign::Center);
  }
  addHit(box, std::move(act));
}

void Form::checkbox(const RectF& row, const std::wstring& text, bool checked, std::function<void(bool)> onToggle, bool quiet) {
  Gfx& g = *gfx_;
  bool hover = row.contains(mouseX_, mouseY_);
  RectF box{row.x, row.y + (row.h - 16) / 2, 16, 16};
  if (checked) {
    g.fillRound(box, 4, theme::accent);
    DrawGlyph(g, Glyph::Check, box.x + 8, box.y + 8, 12, theme::accentInk);
  } else {
    g.fillRound(box, 4, theme::paper);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, 15, 15}, 4, hover ? theme::muted : theme::ruleStrong);
  }
  TextStyle st{quiet ? 12.5f : 13.5f};
  float tx0 = row.x + 24, tw = row.w - 24;
  int lines = std::max(1, g.countLines(text, tw, st, 18));
  if (lines == 1) g.text(text, {tx0, row.y, tw, row.h}, st, quiet ? theme::muted : theme::ink2);
  else g.textBlock(text, {tx0, row.y + (row.h - lines * 18) / 2, tw, lines * 18.0f}, st, quiet ? theme::muted : theme::ink2, 18, lines);
  addHit(row, [onToggle, checked] { onToggle(!checked); });
}

void Form::slider(const std::string& k, const RectF& box, double value, double mn, double mx, double step, std::function<void(double)> onChange) {
  Gfx& g = *gfx_;
  double span = mx - mn;
  float t = span > 0 ? static_cast<float>(std::clamp((value - mn) / span, 0.0, 1.0)) : 0.0f;
  RectF track{box.x + 7, box.y + box.h / 2 - 2, box.w - 14, 4};
  g.fillRound(track, 2, theme::paper4);
  g.fillRound({track.x, track.y, track.w * t, 4}, 2, theme::accent);
  bool hot = dragKey_ == k || box.contains(mouseX_, mouseY_);
  g.fillCircle(track.x + track.w * t, track.y + 2, hot ? 8.0f : 7.0f, theme::ink);
  sliders_.push_back({k, track, mn, mx, step, std::move(onChange), clip_});
}

void Form::iconButton(const RectF& box, Glyph glyph, uint32_t color, bool enabled, std::function<void()> act) {
  bool hover = enabled && box.contains(mouseX_, mouseY_);
  if (hover) gfx_->fillRound(box, 6, 0x14FFFFFF);
  DrawGlyph(*gfx_, glyph, box.x + box.w / 2, box.y + box.h / 2, 14, enabled ? color : (color & 0x00FFFFFF) | 0x4D000000);
  if (enabled) addHit(box, std::move(act));
}

void Form::note(const std::wstring& text, uint32_t bg, uint32_t fg, uint32_t border) {
  TextStyle st{12.5f};
  int lines = std::max(1, gfx_->countLines(text, col_.w - 24, st, 20));
  RectF r = take(lines * 20.0f + 16);
  gfx_->fillRound(r, theme::radiusInner, bg);
  if (border) gfx_->strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, border);
  gfx_->textBlock(text, {r.x + 12, r.y + 8, r.w - 24, lines * 20.0f}, st, fg, 20, lines);
  gap();
}

void Form::card(const RectF& box, bool selected, std::function<void()> act) {
  bool hover = box.contains(mouseX_, mouseY_);
  gfx_->fillRound(box, theme::radiusInner, selected ? theme::accentSoft : theme::paper);
  gfx_->strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner,
                      selected ? theme::accent : hover ? theme::ruleStrong : theme::rule);
  addHit(box, std::move(act));
}

// ---------------------------------------------------------------------------------------------------
// Input

void Form::syncEditor(const std::string& prefix) {
  TextEditor& ed = *editor_;
  if (!ed.active() || ed.key().rfind(prefix, 0) != 0) return;
  for (const Field& f : fields_)
    if (f.spec.key == ed.key()) {
      ed.place(f.spec.box, f.clip);
      return;
    }
  ed.end();  // the field is gone (another selection, another form)
}

bool Form::formMouseDown(float x, float y) {
  mouseX_ = x;
  mouseY_ = y;
  for (const Slider& s : sliders_)
    if (s.clip.contains(x, y) && x >= s.track.x - 8 && x <= s.track.right() + 8 && std::fabs(y - (s.track.y + 2)) <= 12) {
      dragKey_ = s.key;
      sliderStarted();
      formMouseMove(x, y);
      return true;
    }
  // Text fields first: they can sit inside a clickable card (asset cards, audio rows).
  for (const Field& f : fields_)
    if (f.clip.contains(x, y) && f.spec.box.contains(x, y)) {
      TextEditor::Spec spec = f.spec;
      editor_->begin(spec);
      return true;
    }
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
    if (it->rect.contains(x, y) && it->clip.contains(x, y)) {
      auto act = it->act;  // the action may repaint and rebuild hits_
      act();
      return true;
    }
  return false;
}

bool Form::formMouseMove(float x, float y) {
  mouseX_ = x;
  mouseY_ = y;
  if (dragKey_.empty()) return false;
  for (const Slider& s : sliders_)
    if (s.key == dragKey_) {
      if (s.track.w <= 0 || s.max <= s.min) return true;
      double t = std::clamp(static_cast<double>((x - s.track.x) / s.track.w), 0.0, 1.0);
      double v = s.min + t * (s.max - s.min);
      if (s.step > 0) v = std::round(v / s.step) * s.step;
      v = std::round(v * 10000.0) / 10000.0;
      s.set(v);
      return true;
    }
  return false;
}

bool Form::formMouseUp() {
  if (dragKey_.empty()) return false;
  dragKey_.clear();
  sliderFinished();
  return true;
}

bool Form::overClickable(float x, float y) const {
  for (const Slider& s : sliders_)
    if (s.clip.contains(x, y) && x >= s.track.x - 8 && x <= s.track.right() + 8 && std::fabs(y - (s.track.y + 2)) <= 12) return true;
  for (const Hit& hit : hits_)
    if (hit.rect.contains(x, y) && hit.clip.contains(x, y)) return true;
  return false;
}

bool Form::overText(float x, float y) const {
  for (const Field& f : fields_)
    if (f.clip.contains(x, y) && f.spec.box.contains(x, y)) return true;
  return false;
}

void Form::focusNext(bool backwards) {
  TextEditor& ed = *editor_;
  for (size_t i = 0; i < fields_.size(); ++i)
    if (fields_[i].spec.key == ed.key()) {
      size_t n = fields_.size();
      for (size_t step = 1; step < n; ++step) {
        size_t j = backwards ? (i + n - step) % n : (i + step) % n;
        const RectF& b = fields_[j].spec.box;
        const RectF& c = fields_[j].clip;
        if (b.y >= c.y && b.bottom() <= c.bottom()) {
          TextEditor::Spec spec = fields_[j].spec;
          ed.begin(spec);
          return;
        }
      }
      return;
    }
}
