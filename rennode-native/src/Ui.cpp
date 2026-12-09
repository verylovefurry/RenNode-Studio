#include "Ui.h"

#include <uxtheme.h>

#include <algorithm>
#include <cmath>

#include "Icons.h"
#include "Theme.h"

namespace {
const wchar_t kSelfProp[] = L"RenNodeTextEditor";
constexpr float kPadX = 10, kPadY = 7;  // .studio-input padding (0.45rem 0.65rem)

COLORREF Rgb(uint32_t argb) { return RGB((argb >> 16) & 0xFF, (argb >> 8) & 0xFF, argb & 0xFF); }

// EDIT controls use CRLF; the project stores LF.
std::wstring ToCrlf(const std::wstring& s) {
  std::wstring out;
  out.reserve(s.size());
  for (wchar_t c : s) {
    if (c == L'\n') out += L'\r';
    out += c;
  }
  return out;
}
std::wstring ToLf(const std::wstring& s) {
  std::wstring out;
  out.reserve(s.size());
  for (wchar_t c : s)
    if (c != L'\r') out += c;
  return out;
}
}  // namespace

// ---------------------------------------------------------------------------------------------------
// TextEditor

TextEditor::~TextEditor() {
  end();
  for (auto& kv : fonts_)
    if (kv.second) DeleteObject(kv.second);
  fonts_.clear();
  if (background_) {
    DeleteObject(background_);
    background_ = nullptr;
  }
}

void TextEditor::init(HWND parent, Gfx* gfx) {
  parent_ = parent;
  gfx_ = gfx;
  background_ = CreateSolidBrush(Rgb(theme::paper));
}

HFONT TextEditor::font(float size, bool mono) {
  int px = -static_cast<int>(std::lround(size * gfx_->dpi() / 96.0f));
  std::wstring key = std::to_wstring(px) + (mono ? L"m" : L"u");
  auto it = fonts_.find(key);
  if (it != fonts_.end()) return it->second;
  HFONT f = CreateFontW(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                        DEFAULT_PITCH, (mono ? gfx_->monoFamily() : gfx_->uiFamily()).c_str());
  fonts_[key] = f;
  return f;
}

RECT TextEditor::innerRect(const RectF& box) const {
  const float k = gfx_->dpi() / 96.0f;
  float x = box.x + kPadX, w = box.w - kPadX * 2, y, h;
  if (spec_.multiline) {
    y = box.y + kPadY;
    h = box.h - kPadY * 2;
  } else {
    h = std::ceil(spec_.fontSize * 1.45f);  // one line, centred like the drawn text
    y = box.y + (box.h - h) / 2;
  }
  return {static_cast<LONG>(std::lround(x * k)), static_cast<LONG>(std::lround(y * k)), static_cast<LONG>(std::lround((x + w) * k)),
          static_cast<LONG>(std::lround((y + h) * k))};
}

void TextEditor::begin(const Spec& spec) {
  if (edit_ && spec.key == spec_.key) {
    // Same field again (a button next to it was pressed): keep it, and take focus back so the
    // end posted when focus left is ignored.
    spec_.onChange = spec.onChange;
    spec_.onCommit = spec.onCommit;
    spec_.onCaret = spec.onCaret;
    spec_.onKey = spec.onKey;
    SetFocus(edit_);
    return;
  }
  end();
  spec_ = spec;
  ++generation_;
  DWORD style = WS_CHILD | WS_VISIBLE | ES_LEFT;
  if (spec.multiline) {
    style |= ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL;
    if (spec.code) style |= ES_AUTOHSCROLL | WS_HSCROLL;
  } else {
    style |= ES_AUTOHSCROLL;
    if (spec.password) style |= ES_PASSWORD;
  }
  RECT r = innerRect(spec.box);
  edit_ = CreateWindowExW(0, L"EDIT", nullptr, style, r.left, r.top, r.right - r.left, r.bottom - r.top, parent_, nullptr,
                          reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(parent_, GWLP_HINSTANCE)), nullptr);
  if (!edit_) return;
  SetWindowTheme(edit_, L"DarkMode_Explorer", nullptr);  // dark scrollbars
  SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(font(spec.fontSize, spec.mono)), FALSE);
  SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
  SendMessageW(edit_, EM_SETLIMITTEXT, 0, 0);
  settingText_ = true;
  SetWindowTextW(edit_, ToCrlf(spec.text).c_str());
  settingText_ = false;
  SetPropW(edit_, kSelfProp, this);
  baseProc_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(edit_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditProc)));
  SetFocus(edit_);
  int len = GetWindowTextLengthW(edit_);
  SendMessageW(edit_, EM_SETSEL, len, len);  // caret at the end, like clicking after the text
}

void TextEditor::end() {
  if (!edit_) return;
  HWND e = edit_;
  std::wstring text;
  if (spec_.onCommit) {
    int len = GetWindowTextLengthW(e);
    text.assign(static_cast<size_t>(len), L'\0');
    if (len) GetWindowTextW(e, text.data(), len + 1);
  }
  auto commit = spec_.onCommit;
  bool enter = endedByEnter_;
  endedByEnter_ = false;
  edit_ = nullptr;
  ++generation_;
  if (GetFocus() == e) SetFocus(parent_);
  if (baseProc_) SetWindowLongPtrW(e, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(baseProc_));
  baseProc_ = nullptr;
  RemovePropW(e, kSelfProp);
  DestroyWindow(e);
  spec_ = Spec{};
  if (commit) commit(ToLf(text), enter);
}

void TextEditor::place(const RectF& box, const RectF& visible) {
  if (!edit_) return;
  spec_.box = box;
  bool shown = box.y >= visible.y - 1 && box.bottom() <= visible.bottom() + 1 && box.x >= visible.x - 1 && box.right() <= visible.right() + 1;
  if (!shown) {
    end();  // scrolled out of view: the drawn field shows the text
    return;
  }
  RECT r = innerRect(box);
  RECT cur;
  GetWindowRect(edit_, &cur);
  MapWindowPoints(nullptr, parent_, reinterpret_cast<POINT*>(&cur), 2);
  if (cur.left != r.left || cur.top != r.top || cur.right - cur.left != r.right - r.left || cur.bottom - cur.top != r.bottom - r.top)
    SetWindowPos(edit_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

bool TextEditor::command(WPARAM wp, LPARAM lp) {
  if (!edit_ || reinterpret_cast<HWND>(lp) != edit_) return false;
  switch (HIWORD(wp)) {
    case EN_CHANGE:
      if (!settingText_ && spec_.onChange) {
        int len = GetWindowTextLengthW(edit_);
        std::wstring s(static_cast<size_t>(len), L'\0');
        if (len) GetWindowTextW(edit_, s.data(), len + 1);
        spec_.onChange(ToLf(s));
      }
      if (!settingText_ && edit_ && spec_.onCaret) spec_.onCaret();
      return true;
    case EN_KILLFOCUS:
      // Ended after the click that moved focus has been handled (it may start another field).
      PostMessageW(parent_, kEndMessage, generation_, 0);
      return true;
  }
  return false;
}

bool TextEditor::endMessage(WPARAM generation) {
  if (generation != generation_ || !edit_ || GetFocus() == edit_) return false;
  end();
  return true;
}

LRESULT TextEditor::ctlColor(HDC dc, HWND ctl) {
  (void)ctl;
  SetTextColor(dc, Rgb(theme::ink));
  SetBkColor(dc, Rgb(theme::paper));
  return reinterpret_cast<LRESULT>(background_);
}

LRESULT CALLBACK TextEditor::EditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  auto* self = static_cast<TextEditor*>(GetPropW(h, kSelfProp));
  WNDPROC base = self ? self->baseProc_ : DefWindowProcW;
  if (!self) return CallWindowProcW(base, h, msg, wp, lp);
  bool ctrl = GetKeyState(VK_CONTROL) < 0;
  if (msg == WM_KEYDOWN && self->spec_.onKey) {
    auto onKey = self->spec_.onKey;
    if (onKey(static_cast<UINT>(wp))) {
      self->swallowChar_ = wp == VK_RETURN || wp == VK_TAB || wp == VK_ESCAPE;
      return 0;
    }
  }
  if (msg == WM_CHAR && self->swallowChar_) {
    self->swallowChar_ = false;
    if (wp == 13 || wp == 9 || wp == 27) return 0;  // Enter, Tab, Esc
  }
  if (msg == WM_LBUTTONUP) {
    LRESULT r = CallWindowProcW(base, h, msg, wp, lp);
    if (self->spec_.onCaret) self->spec_.onCaret();
    return r;
  }
  if (msg == WM_KEYDOWN) {
    if (wp == VK_ESCAPE || (wp == VK_RETURN && !self->spec_.multiline)) {
      self->endedByEnter_ = wp == VK_RETURN;
      PostMessageW(self->parent_, kEndMessage, self->generation_, 0);
      SetFocus(self->parent_);
      return 0;
    }
    if (wp == VK_TAB) {
      if (self->spec_.code) {
        SendMessageW(h, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L"    "));  // Ren'Py forbids tab indentation
      } else if (self->onTab) {
        self->onTab(GetKeyState(VK_SHIFT) < 0);
      }
      return 0;
    }
    if (ctrl && wp == 'A') {
      SendMessageW(h, EM_SETSEL, 0, -1);
      return 0;
    }
    if (ctrl && wp == 'S') {
      if (self->onSave) self->onSave();
      return 0;
    }
    if (ctrl && wp == 'F' && self->onFind) {
      auto fn = self->onFind;
      fn();
      return 0;
    }
  }
  if (msg == WM_CHAR) {
    // Swallow the characters of keys handled above so the EDIT does not beep or insert them.
    if (wp == VK_TAB || wp == VK_ESCAPE || (wp == VK_RETURN && !self->spec_.multiline)) return 0;
    if (ctrl && (wp == 1 || wp == 6 || wp == 19)) return 0;  // Ctrl+A, Ctrl+F, Ctrl+S
  }
  return CallWindowProcW(base, h, msg, wp, lp);
}

std::wstring TextEditor::rawText() const {
  if (!edit_) return L"";
  int len = GetWindowTextLengthW(edit_);
  std::wstring s(static_cast<size_t>(len), L'\0');
  if (len) GetWindowTextW(edit_, s.data(), len + 1);
  return s;
}

int TextEditor::caret() const {
  if (!edit_) return 0;
  DWORD a = 0, b = 0;
  SendMessageW(edit_, EM_GETSEL, reinterpret_cast<WPARAM>(&a), reinterpret_cast<LPARAM>(&b));
  return static_cast<int>(a);  // selectionStart
}

void TextEditor::replace(int start, int end, const std::wstring& text) {
  if (!edit_) return;
  SendMessageW(edit_, EM_SETSEL, start, end);
  SendMessageW(edit_, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(text.c_str()));
}

void TextEditor::setCaret(int pos) {
  if (!edit_) return;
  SendMessageW(edit_, EM_SETSEL, pos, pos);
  SendMessageW(edit_, EM_SCROLLCARET, 0, 0);
}

// ---------------------------------------------------------------------------------------------------
// Popup

float Popup::rowHeight() const {
  for (const auto& it : items_)
    if (!it.sub.empty()) return 46;
  return 34;
}

void Popup::open(const RectF& anchor, std::vector<PopupItem> items, std::function<void(int)> onPick, float minWidth) {
  anchor_ = anchor;
  items_ = std::move(items);
  onPick_ = std::move(onPick);
  minWidth_ = minWidth;
  scroll_ = 0;
  hot_ = -1;
  open_ = true;
  // Start scrolled to the current choice.
  for (size_t i = 0; i < items_.size(); ++i)
    if (items_[i].selected) scroll_ = std::max(0.0f, i * rowHeight() - 120);
}

void Popup::paint(Gfx& g, float viewW, float viewH, float mouseX, float mouseY) {
  if (!open_) return;
  const float rh = rowHeight(), pad = 6;
  float w = std::max({anchor_.w, minWidth_, 160.0f});
  float contentH = items_.size() * rh + pad * 2;
  float below = viewH - anchor_.bottom() - 12, above = anchor_.y - 12;
  float h = std::min(contentH, std::max(std::min(360.0f, below), std::min(360.0f, above)));
  float y = (below >= std::min(contentH, 200.0f) || below >= above) ? anchor_.bottom() + 4 : anchor_.y - 4 - h;
  float x = std::min(anchor_.x, viewW - w - 8);
  frame_ = {x, y, w, h};
  scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, contentH - h));
  g.fillRound(frame_, 10, theme::paper2);
  g.strokeRound(frame_, 10, theme::ruleStrong);
  g.pushClip(frame_);
  hot_ = -1;
  for (size_t i = 0; i < items_.size(); ++i) {
    RectF row{x + pad, y + pad + i * rh - scroll_, w - pad * 2, rh - 2};
    if (row.bottom() < y || row.y > frame_.bottom()) continue;
    const PopupItem& it = items_[i];
    bool hover = row.contains(mouseX, mouseY) && frame_.contains(mouseX, mouseY);
    if (hover) hot_ = static_cast<int>(i);
    if (it.selected) g.fillRound(row, 6, theme::accentSoft);
    else if (hover) g.fillRound(row, 6, theme::paper3);
    TextStyle st{13.5f, DWRITE_FONT_WEIGHT_NORMAL, it.mono};
    if (it.sub.empty()) {
      g.text(it.label, {row.x + 10, row.y, row.w - 20, row.h}, st, it.selected ? theme::accent : theme::ink);
    } else {
      g.text(it.label, {row.x + 10, row.y + 5, row.w - 20, 20}, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM, it.mono}, it.selected ? theme::accent : theme::ink);
      g.text(it.sub, {row.x + 10, row.y + 24, row.w - 20, 17}, {12.0f}, theme::muted);
    }
  }
  g.popClip();
}

bool Popup::mouseDown(float x, float y) {
  if (!open_) return false;
  if (!frame_.contains(x, y)) {
    open_ = false;
    return true;
  }
  const float rh = rowHeight();
  int i = static_cast<int>(std::floor((y - frame_.y - 6 + scroll_) / rh));
  if (i >= 0 && i < static_cast<int>(items_.size())) {
    open_ = false;
    auto pick = onPick_;
    if (pick) pick(i);
  }
  return true;
}

bool Popup::wheel(float x, float y, float delta) {
  if (!open_ || !frame_.contains(x, y)) return false;
  scroll_ -= delta * 0.6f;
  return true;
}

bool Popup::key(UINT vk) {
  if (!open_) return false;
  if (vk == VK_ESCAPE) {
    open_ = false;
    return true;
  }
  return false;
}
