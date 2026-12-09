#pragma once
// Shared drawing for realtime collaboration overlays: a teammate's cursor, and the glowing outline plus
// "<name> is editing" label around the node or GUI element that teammate is working on.

#include <string>

#include "App.h"
#include "CollabClient.h"
#include "Gfx.h"
#include "Utf.h"

// Soft outer glow in the teammate's colour, a crisp outline, and a name label centred under the box.
inline void DrawPeerEditGlow(Gfx& g, const RectF& box, float radius, const std::string& hexColor, const std::string& name) {
  static constexpr uint8_t kGlowAlpha[] = {0x14, 0x24, 0x3C, 0x5C};
  for (int i = 0; i < 4; ++i) {
    float out = 9.0f - i * 2.0f;
    g.strokeRound({box.x - out, box.y - out, box.w + out * 2, box.h + out * 2}, radius + out, ParsePeerColorArgb(hexColor, kGlowAlpha[i]), 3.0f);
  }
  uint32_t col = ParsePeerColorArgb(hexColor, 0xFF);
  g.strokeRound({box.x - 2.5f, box.y - 2.5f, box.w + 5.0f, box.h + 5.0f}, radius + 2.5f, col, 2.0f);

  std::wstring label = tx("{0}님이 편집 중", {Widen(name)});
  TextStyle st{11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
  float w = g.measure(label, st) + 16.0f;
  RectF pill{box.x + (box.w - w) / 2, box.bottom() + 8.0f, w, 20.0f};
  g.fillRound(pill, 10.0f, col);
  g.text(label, pill, st, 0xFFFFFFFF, TextAlign::Center);
}

// Arrow cursor with a name badge, in screen coordinates.
inline void DrawPeerCursor(Gfx& g, float x, float y, const std::string& hexColor, const std::string& name) {
  uint32_t col = ParsePeerColorArgb(hexColor, 0xFF);
  g.line(x, y, x + 4.0f, y + 14.0f, col, 2.2f);
  g.line(x, y, x + 12.0f, y + 8.0f, col, 2.2f);
  g.line(x + 4.0f, y + 14.0f, x + 12.0f, y + 8.0f, col, 1.8f);
  g.fillRound({x - 2.5f, y - 2.5f, 5.0f, 5.0f}, 2.5f, col);
  std::wstring nick = Widen(name);
  TextStyle st{11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
  float w = g.measure(nick, st) + 12.0f;
  RectF badge{x + 10.0f, y + 12.0f, w, 19.0f};
  g.fillRound(badge, 5.0f, col);
  g.text(nick, badge, st, 0xFFFFFFFF, TextAlign::Center);
}
