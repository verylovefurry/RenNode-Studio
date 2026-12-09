#pragma once
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

// In-app color picker (replaces the Windows ChooseColor dialog): a hue ring around an HSV triangle
// (hue vertex, white, black) plus HLS sliders, hex entry, the previous color, and recently picked colors.
// ShowColorPicker runs its own modal loop over `owner`, like ChooseColor, and returns false on cancel.
bool ShowColorPicker(HWND owner, const std::string& currentHex, std::string& outHex);

// Pure color math used by the picker (header-only so tests need no window or Direct2D).
namespace colorpick {

struct Rgb {
  double r = 0, g = 0, b = 0;  // 0..1
};
struct Hsv {
  double h = 0, s = 0, v = 0;  // h in [0, 360), s and v 0..1
};
struct Hsl {
  double h = 0, s = 0, l = 0;  // h in [0, 360), s and l 0..1
};

inline double Clamp01(double x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline double WrapHue(double h) {
  h = std::fmod(h, 360.0);
  return h < 0 ? h + 360.0 : h;
}

inline Rgb HsvToRgb(const Hsv& c) {
  double h = WrapHue(c.h) / 60.0, s = Clamp01(c.s), v = Clamp01(c.v);
  int i = static_cast<int>(std::floor(h)) % 6;
  double f = h - std::floor(h), p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  switch (i) {
    case 0: return {v, t, p};
    case 1: return {q, v, p};
    case 2: return {p, v, t};
    case 3: return {p, q, v};
    case 4: return {t, p, v};
    default: return {v, p, q};
  }
}

// `fallbackHue` is kept when the color is gray (hue undefined), so dragging through gray does not reset it.
inline Hsv RgbToHsv(const Rgb& c, double fallbackHue = 0) {
  double mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b}), d = mx - mn;
  Hsv o;
  o.v = mx;
  o.s = mx > 0 ? d / mx : 0;
  if (d <= 1e-9) {
    o.h = fallbackHue;
  } else if (mx == c.r) {
    o.h = WrapHue(60.0 * std::fmod((c.g - c.b) / d, 6.0));
  } else if (mx == c.g) {
    o.h = 60.0 * ((c.b - c.r) / d + 2);
  } else {
    o.h = 60.0 * ((c.r - c.g) / d + 4);
  }
  return o;
}

inline Hsl HsvToHsl(const Hsv& c) {
  double l = c.v * (1 - c.s / 2);
  double m = std::min(l, 1 - l);
  return {c.h, m > 1e-9 ? (c.v - l) / m : 0, l};
}

inline Hsv HslToHsv(const Hsl& c) {
  double l = Clamp01(c.l), s = Clamp01(c.s);
  double v = l + s * std::min(l, 1 - l);
  return {c.h, v > 1e-9 ? 2 * (1 - l / v) : 0, v};
}

// Barycentric weights of the triangle for a saturation/value pair: hue vertex, white vertex, black vertex.
inline void SvToWeights(double s, double v, double& wHue, double& wWhite, double& wBlack) {
  wHue = Clamp01(s) * Clamp01(v);
  wWhite = Clamp01(v) - wHue;
  wBlack = 1 - Clamp01(v);
}

// Inverse of SvToWeights; weights may be slightly outside the triangle and are clamped first.
inline void WeightsToSv(double wHue, double wWhite, double wBlack, double& s, double& v, double keepS) {
  wHue = std::max(0.0, wHue);
  wWhite = std::max(0.0, wWhite);
  wBlack = std::max(0.0, wBlack);
  double sum = wHue + wWhite + wBlack;
  if (sum <= 1e-12) {
    s = keepS;
    v = 0;
    return;
  }
  wHue /= sum;
  wWhite /= sum;
  v = wHue + wWhite;
  s = v > 1e-9 ? wHue / v : keepS;
}

inline int To255(double x) { return static_cast<int>(std::lround(Clamp01(x) * 255.0)); }

inline std::string ToHex(const Rgb& c) {
  char buf[8];
  snprintf(buf, sizeof buf, "#%02x%02x%02x", To255(c.r), To255(c.g), To255(c.b));
  return buf;  // lower-case, like <input type="color">
}

// Accepts "#rrggbb", "rrggbb", "#rgb" or "rgb" (surrounding spaces ignored).
inline bool ParseHex(std::string s, Rgb& out) {
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
  size_t a = s.find_first_not_of(" \t");
  if (a == std::string::npos) return false;
  s = s.substr(a);
  if (!s.empty() && s[0] == '#') s.erase(0, 1);
  for (char ch : s)
    if (!std::isxdigit(static_cast<unsigned char>(ch))) return false;
  if (s.size() == 3) s = std::string{s[0], s[0], s[1], s[1], s[2], s[2]};
  if (s.size() != 6) return false;
  unsigned v = static_cast<unsigned>(std::stoul(s, nullptr, 16));
  out = {((v >> 16) & 0xFF) / 255.0, ((v >> 8) & 0xFF) / 255.0, (v & 0xFF) / 255.0};
  return true;
}

}  // namespace colorpick
