#pragma once
#include <cstdint>

// Design tokens carried over from rennode-studio/src/index.css (OKLCH converted to sRGB, 0xAARRGGBB).
namespace theme {
  inline constexpr uint32_t paper = 0xFF090C10;
  inline constexpr uint32_t paper2 = 0xFF101319;
  inline constexpr uint32_t paper3 = 0xFF181C23;
  inline constexpr uint32_t paper4 = 0xFF21252D;
  inline constexpr uint32_t ink = 0xFFF2F0EC;
  inline constexpr uint32_t ink2 = 0xFFC5C9D0;
  inline constexpr uint32_t muted = 0xFF8F949D;
  inline constexpr uint32_t faint = 0xFF5F636A;
  inline constexpr uint32_t rule = 0xFF272A31;
  inline constexpr uint32_t ruleStrong = 0xFF3B4048;
  inline constexpr uint32_t accent = 0xFF87C8A7;
  inline constexpr uint32_t accentHi = 0xFFA0DABC;
  inline constexpr uint32_t accentInk = 0xFF03110A;
  inline constexpr uint32_t accentSoft = 0x2487C8A7;
  inline constexpr uint32_t accent2 = 0xFFF1B277;
  inline constexpr uint32_t accent2Soft = 0x24F1B277;
  inline constexpr uint32_t sky = 0xFF76BFE4;
  inline constexpr uint32_t skySoft = 0x2476BFE4;
  inline constexpr uint32_t accent2Border = 0x61F1B277;
  inline constexpr uint32_t accent2Hover = 0x38F1B277;
  inline constexpr uint32_t rose = 0xFFEB8186;
  inline constexpr uint32_t roseSoft = 0x26EB8186;
  inline constexpr uint32_t warn = 0xFFF7D22A;
  inline constexpr uint32_t warnInk = 0xFF0A0905;
  inline constexpr uint32_t stage = 0xFF0A0E17;
  inline constexpr uint32_t closeHover = 0xFFC42B1C;  // Windows caption close-button red

  // Metrics (DIPs).
  inline constexpr float headerHeight = 47.0f;     // same as the Electron title bar overlay
  inline constexpr float captionButtonWidth = 46.0f;
  inline constexpr float radiusCard = 12.0f;
  inline constexpr float radiusInner = 8.0f;
  inline constexpr float resizeBorder = 6.0f;
}
