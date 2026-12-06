#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Gfx.h"

// The keyboard shortcut panel shown at the top-right of the node editor and the GUI editor canvas.
struct ShortcutCmd {
  const char* label;               // Korean source text (translated when drawn)
  std::vector<std::wstring> keys;  // keycaps, already translated where they are words
  std::function<void()> run;       // nullptr: a gesture described, not a command
  bool enabled = true;
};
struct ShortcutGroup {
  const char* title;
  std::vector<ShortcutCmd> cmds;
};
using ClickTargets = std::vector<std::pair<RectF, std::function<void()>>>;

// Draws the panel (or its collapsed button) at the top-right of `area`, appends the clickable rows
// to `targets`, and returns the rectangle it covers. `open` is flipped by the collapse control.
RectF DrawShortcutPanel(Gfx& g, const RectF& area, bool& open, const std::vector<ShortcutGroup>& groups, ClickTargets& targets, float mouseX, float mouseY);
