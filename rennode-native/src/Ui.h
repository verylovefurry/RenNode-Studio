#pragma once
#include <windows.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "Gfx.h"

// Text entry uses a real Win32 EDIT control so Korean/Japanese/Chinese IME, selection, clipboard and
// caret behave natively. Fields are drawn with Direct2D; one EDIT is laid over the field being edited.
class TextEditor {
 public:
  struct Spec {
    std::string key;  // identifies the field; the same key keeps the same editor across repaints
    RectF box;        // field frame in client DIPs (the EDIT sits inside its padding)
    std::wstring text;
    bool multiline = false;
    bool mono = false;
    bool code = false;  // multiline without wrapping; Tab inserts four spaces
    bool password = false;
    float fontSize = 14.0f;
    std::function<void(const std::wstring&)> onChange;
    // Editing ended; `enter` is true when it ended with Enter (single-line fields).
    std::function<void(const std::wstring&, bool enter)> onCommit;
    std::function<void()> onCaret;           // text changed or the caret was placed with the mouse
    std::function<bool(UINT vk)> onKey;      // first look at a key press; true = handled (not typed)
  };

  ~TextEditor();
  void init(HWND parent, Gfx* gfx);
  void begin(const Spec& spec);
  void end();
  bool active() const { return edit_ != nullptr; }
  const std::string& key() const { return spec_.key; }
  // Text and caret of the open editor, in the EDIT's own terms (CRLF line breaks, UTF-16 offsets).
  std::wstring rawText() const;
  int caret() const;
  void replace(int start, int end, const std::wstring& text);  // as a typed edit (undoable in the EDIT)
  void setCaret(int pos);
  // Moves the editor with its field (scrolling, resizing); hides it when the field is not visible.
  void place(const RectF& box, const RectF& visible);

  // Parent window plumbing: WM_COMMAND, WM_CTLCOLOREDIT, the deferred end message.
  bool command(WPARAM wp, LPARAM lp);
  LRESULT ctlColor(HDC dc, HWND ctl);
  bool endMessage(WPARAM generation);
  static constexpr UINT kEndMessage = WM_APP + 1;

  std::function<void(bool backwards)> onTab;  // Tab / Shift+Tab: move to the next field
  std::function<void()> onSave;               // Ctrl+S while typing
  std::function<void()> onFind;               // Ctrl+F while typing

 private:
  static LRESULT CALLBACK EditProc(HWND, UINT, WPARAM, LPARAM);
  HFONT font(float size, bool mono);
  RECT innerRect(const RectF& box) const;

  HWND parent_ = nullptr;
  Gfx* gfx_ = nullptr;
  HWND edit_ = nullptr;
  WNDPROC baseProc_ = nullptr;
  Spec spec_;
  bool settingText_ = false;
  bool endedByEnter_ = false;
  bool swallowChar_ = false;
  WPARAM generation_ = 0;
  HBRUSH background_ = nullptr;
  std::map<std::wstring, HFONT> fonts_;
};

// Dropdown list drawn over everything (selects, the project picker, variable suggestions).
struct PopupItem {
  std::wstring label;
  std::wstring sub;  // second line (muted), optional
  bool selected = false;
  bool mono = false;
};

class Popup {
 public:
  void open(const RectF& anchor, std::vector<PopupItem> items, std::function<void(int)> onPick, float minWidth = 0);
  void close() { open_ = false; }
  bool isOpen() const { return open_; }
  void paint(Gfx& g, float viewW, float viewH, float mouseX, float mouseY);
  // Returns true when the popup consumed the click (a pick, or a click outside that closes it).
  bool mouseDown(float x, float y);
  bool wheel(float x, float y, float delta);
  bool contains(float x, float y) const { return open_ && frame_.contains(x, y); }
  bool key(UINT vk);

 private:
  float rowHeight() const;
  bool open_ = false;
  RectF anchor_, frame_;
  std::vector<PopupItem> items_;
  std::function<void(int)> onPick_;
  float minWidth_ = 0, scroll_ = 0;
  int hot_ = -1;
};
