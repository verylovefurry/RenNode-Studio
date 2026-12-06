#include "Shortcuts.h"

#include <algorithm>

#include "App.h"
#include "Icons.h"
#include "Theme.h"

RectF DrawShortcutPanel(Gfx& g, const RectF& area, bool& open, const std::vector<ShortcutGroup>& groups, ClickTargets& targets, float mouseX, float mouseY) {
  const float pw = 248;
  float px = area.right() - pw - 14, py = area.y + 14;
  bool* flag = &open;
  if (!open) {  // collapses to a small button instead of closing
    std::wstring label = tx("단축키");
    float w = g.measure(label, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 58;
    RectF r{area.right() - 14 - w, py, w, 32};
    bool hot = r.contains(mouseX, mouseY);
    g.fillRound({r.x, r.y + 2.0f, r.w, r.h}, 8, 0x44000000);
    g.fillRound(r, 8, hot ? theme::paper3 : 0xF2101319);
    g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f}, 8, hot ? theme::ruleStrong : theme::rule, 1);
    DrawGlyph(g, Glyph::Keyboard, r.x + 17, r.y + 16, 14, hot ? theme::ink : theme::ink2);
    g.text(label, {r.x + 30, r.y, w - 52, 32}, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, hot ? theme::ink : theme::ink2);
    DrawGlyph(g, Glyph::ChevronDown, r.right() - 16, r.y + 16, 14, hot ? theme::ink : theme::muted);
    targets.push_back({r, [flag] { *flag = true; }});
    return r;
  }
  float h = 36 + 6;
  for (const auto& gr : groups) h += 24 + gr.cmds.size() * 28.0f + 4;
  RectF panel{px, py, pw, h};
  g.fillRound({panel.x, panel.y + 2.0f, panel.w, panel.h}, 10, 0x44000000);
  g.fillRound(panel, 10, 0xF2101319);
  g.strokeRound({panel.x + 0.5f, panel.y + 0.5f, panel.w - 1.0f, panel.h - 1.0f}, 10, theme::rule, 1);
  DrawGlyph(g, Glyph::Keyboard, px + 18, py + 18, 14, theme::accent);
  g.text(tx("단축키"), {px + 32, py, 150, 36}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  RectF collapse{panel.right() - 34, py + 5, 26, 26};
  if (collapse.contains(mouseX, mouseY)) g.fillRound(collapse, 6, theme::paper3);
  DrawGlyph(g, Glyph::ChevronUp, collapse.x + 13, collapse.y + 13, 14, theme::ink2);
  targets.push_back({collapse, [flag] { *flag = false; }});
  g.line(px, py + 36, panel.right(), py + 36, theme::rule);
  float y = py + 42;
  for (const auto& gr : groups) {
    g.text(tx(gr.title), {px + 12, y, pw - 24, 24}, {11.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::faint);
    y += 24;
    for (const ShortcutCmd& c : gr.cmds) {
      RectF row{px + 6, y, pw - 12, 28};
      bool clickable = c.run && c.enabled;
      if (clickable && row.contains(mouseX, mouseY)) g.fillRound(row, 6, theme::paper3);
      uint32_t fg = !c.enabled ? theme::faint : c.run ? theme::ink2 : theme::muted;
      // keycaps, right-aligned
      float kx = row.right() - 6;
      for (int k = static_cast<int>(c.keys.size()) - 1; k >= 0; --k) {
        const std::wstring& key = c.keys[static_cast<size_t>(k)];
        float kw = std::max(20.0f, g.measure(key, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}) + 10);
        RectF cap{kx - kw, y + 4, kw, 20};
        g.fillRound(cap, 4, theme::paper4);
        g.strokeRound(cap, 4, theme::ruleStrong, 1);
        g.text(key, cap, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, c.enabled ? theme::ink2 : theme::faint, TextAlign::Center);
        kx -= kw + 3;
      }
      g.text(tx(c.label), {row.x + 6, y, kx - row.x - 10, 28}, {12.5f}, fg);
      if (clickable) targets.push_back({row, c.run});
      y += 28;
    }
    y += 4;
  }
  return panel;
}
