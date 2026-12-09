// Color math behind the in-app color picker: HSV/HSL round trips, the HSV triangle mapping, and hex parsing.
#include <cmath>
#include <cstdio>

#include "../src/ColorPicker.h"

using namespace colorpick;

namespace {
int g_failures = 0;

void Check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_failures;
  }
}

bool Near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) <= eps; }
}  // namespace

int main() {
  // Hex parsing and formatting.
  Rgb c;
  Check(ParseHex("#87c8a7", c) && ToHex(c) == "#87c8a7", "hex round trip");
  Check(ParseHex(" FFF ", c) && ToHex(c) == "#ffffff", "short hex with spaces");
  Check(ParseHex("00ff00", c) && ToHex(c) == "#00ff00", "hex without #");
  Check(!ParseHex("#12345", c) && !ParseHex("#zzzzzz", c) && !ParseHex("", c), "invalid hex rejected");

  // Every 8-bit-per-channel sample survives RGB -> HSV -> RGB and RGB -> HSV -> HSL -> HSV -> RGB.
  bool roundTrip = true;
  for (int r = 0; r < 256; r += 17)
    for (int g = 0; g < 256; g += 17)
      for (int b = 0; b < 256; b += 17) {
        Rgb in{r / 255.0, g / 255.0, b / 255.0};
        Hsv hsv = RgbToHsv(in);
        Rgb back = HsvToRgb(hsv);
        Rgb viaHsl = HsvToRgb(HslToHsv(HsvToHsl(hsv)));
        if (To255(back.r) != r || To255(back.g) != g || To255(back.b) != b) roundTrip = false;
        if (To255(viaHsl.r) != r || To255(viaHsl.g) != g || To255(viaHsl.b) != b) roundTrip = false;
      }
  Check(roundTrip, "RGB/HSV/HSL round trips");

  // Known values.
  Hsv red = RgbToHsv({1, 0, 0});
  Check(Near(red.h, 0) && Near(red.s, 1) && Near(red.v, 1), "red is h0 s1 v1");
  Hsl redHsl = HsvToHsl(red);
  Check(Near(redHsl.l, 0.5) && Near(redHsl.s, 1), "red is L 50% S 100%");
  Check(Near(RgbToHsv({0, 0, 1}).h, 240), "blue hue 240");
  Check(Near(RgbToHsv({0.5, 0.5, 0.5}, 123).h, 123), "gray keeps the fallback hue");

  // Triangle: vertices map to pure hue, white and black; weights invert back to the same S/V.
  double w0, w1, w2, s, v;
  SvToWeights(1, 1, w0, w1, w2);
  Check(Near(w0, 1) && Near(w1, 0) && Near(w2, 0), "s1 v1 is the hue vertex");
  SvToWeights(0, 1, w0, w1, w2);
  Check(Near(w1, 1), "s0 v1 is the white vertex");
  SvToWeights(0.3, 0, w0, w1, w2);
  Check(Near(w2, 1), "v0 is the black vertex");
  SvToWeights(0.35, 0.8, w0, w1, w2);
  WeightsToSv(w0, w1, w2, s, v, 0);
  Check(Near(s, 0.35) && Near(v, 0.8), "triangle weights invert");
  WeightsToSv(1.2, -0.1, -0.1, s, v, 0);
  Check(Near(s, 1) && Near(v, 1), "outside points clamp onto the triangle");
  WeightsToSv(0, 0, 1, s, v, 0.42);
  Check(Near(v, 0) && Near(s, 0.42), "black keeps the previous saturation");

  std::printf(g_failures ? "color_picker_test: %d failure(s)\n" : "color_picker_test: OK\n", g_failures);
  return g_failures ? 1 : 0;
}
