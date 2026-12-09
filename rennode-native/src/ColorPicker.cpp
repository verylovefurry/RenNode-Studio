#include "ColorPicker.h"

#include <windowsx.h>

#include "AssetFiles.h"

#include <vector>

#include "App.h"
#include "Gfx.h"
#include "Icons.h"
#include "Theme.h"
#include "Utf.h"

using namespace colorpick;

namespace {

// Layout in DIPs.
constexpr float kW = 328.0f;
constexpr float kH = 566.0f;
constexpr float kTitleH = 42.0f;
constexpr float kWheelSize = 232.0f;
constexpr float kWheelX = (kW - kWheelSize) / 2.0f;
constexpr float kWheelY = 50.0f;
constexpr float kRingOuter = 114.0f;
constexpr float kRingInner = 94.0f;
constexpr float kTriRadius = 88.0f;  // circumradius of the triangle inside the ring
constexpr float kSwatchY = 296.0f;
constexpr float kSliderY = 348.0f;
constexpr float kSliderRowH = 36.0f;
constexpr float kRecentY = 462.0f;
constexpr int kMaxRecent = 10;
constexpr wchar_t kClassName[] = L"RenNodeColorPicker";

std::vector<std::string>& RecentColors() {
  static std::vector<std::string> recent;  // most recent first, this session
  return recent;
}

D2D1_COLOR_F ToD2D(const Rgb& c, float a = 1.0f) {
  return D2D1::ColorF(static_cast<float>(c.r), static_cast<float>(c.g), static_cast<float>(c.b), a);
}

uint32_t ToArgb(const Rgb& c) {
  return 0xFF000000u | (static_cast<uint32_t>(To255(c.r)) << 16) | (static_cast<uint32_t>(To255(c.g)) << 8) |
         static_cast<uint32_t>(To255(c.b));
}

// Triangle vertices relative to the wheel center (DIPs, y down): hue at 0°, white at 120°, black at 240°.
struct Tri {
  double x[3], y[3];
  explicit Tri(double r) {
    for (int i = 0; i < 3; ++i) {
      double a = i * 2.0 * 3.14159265358979323846 / 3.0;
      x[i] = r * std::cos(a);
      y[i] = -r * std::sin(a);
    }
  }
  void weights(double px, double py, double& w0, double& w1, double& w2) const {
    double d = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2]);
    w0 = ((y[1] - y[2]) * (px - x[2]) + (x[2] - x[1]) * (py - y[2])) / d;
    w1 = ((y[2] - y[0]) * (px - x[2]) + (x[0] - x[2]) * (py - y[2])) / d;
    w2 = 1 - w0 - w1;
  }
};

class PickerWindow {
 public:
  bool run(HWND owner, const Rgb& initial, Rgb& out);

 private:
  enum class Drag { None, Ring, Tri, SlH, SlL, SlS };
  enum class Press { None, Ok, Cancel, Close };

  static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
  void paint();
  void buildWheel();
  void finish(bool accept);

  float scale() const { return gfx_.dpi() / 96.0f; }
  float cx() const { return kWheelX + kWheelSize / 2.0f; }
  float cy() const { return kWheelY + kWheelSize / 2.0f; }
  RectF closeRect() const { return {kW - 44.0f, 5.0f, 36.0f, 32.0f}; }
  RectF okRect() const { return {kW - 16.0f - 100.0f, kH - 54.0f, 100.0f, 36.0f}; }
  RectF cancelRect() const { return {kW - 16.0f - 208.0f, kH - 54.0f, 100.0f, 36.0f}; }
  RectF newSwatch() const { return {16.0f, kSwatchY, 36.0f, 36.0f}; }
  RectF oldSwatch() const { return {52.0f, kSwatchY, 36.0f, 36.0f}; }
  RectF hexRect() const { return {98.0f, kSwatchY, 100.0f, 36.0f}; }
  RectF rgbRect() const { return {206.0f, kSwatchY, kW - 222.0f, 36.0f}; }
  RectF sliderTrack(int row) const { return {40.0f, kSliderY + row * kSliderRowH + 11.0f, 186.0f, 14.0f}; }
  RectF sliderRow(int row) const { return {16.0f, kSliderY + row * kSliderRowH, kW - 32.0f, kSliderRowH}; }
  RectF spinUp(int row) const { return {kW - 16.0f - 22.0f, kSliderY + row * kSliderRowH + 4.0f, 22.0f, 14.0f}; }
  RectF spinDown(int row) const { return {kW - 16.0f - 22.0f, kSliderY + row * kSliderRowH + 18.0f, 22.0f, 14.0f}; }
  RectF recentRect(int i) const { return {16.0f + i * 30.0f, kRecentY + 22.0f, 24.0f, 24.0f}; }

  Rgb current() const { return HsvToRgb(hsv_); }
  Hsl currentHsl() const {
    Hsl c = HsvToHsl(hsv_);
    if (c.l <= 0.0005 || c.l >= 0.9995) c.s = hslS_;  // saturation is undefined at black/white: keep the last one
    return c;
  }
  void setHsv(const Hsv& v) {
    hsv_ = v;
    hsv_.h = WrapHue(hsv_.h);
    Hsl c = HsvToHsl(hsv_);
    if (c.l > 0.0005 && c.l < 0.9995) hslS_ = c.s;
    if (!hexFocus_) hexText_ = Widen(ToHex(current()));
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
  void setHsl(const Hsl& c) {
    Hsl k{WrapHue(c.h), Clamp01(c.s), Clamp01(c.l)};
    hslS_ = k.s;
    Hsv v = HslToHsv(k);
    if (v.v <= 1e-9) v.s = hsv_.s;  // black: keep the triangle saturation
    hsv_ = v;
    if (!hexFocus_) hexText_ = Widen(ToHex(current()));
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
  void setRgb(const Rgb& c) { setHsv(RgbToHsv(c, hsv_.h)); }
  void applyHexText() {
    Rgb c;
    if (ParseHex(Narrow(hexText_), c)) setRgb(c);
    hexFocus_ = false;
    hexText_ = Widen(ToHex(current()));
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
  void dragTo(float x, float y);
  void stepSlider(int row, int dir);

  HWND hwnd_ = nullptr;
  HWND owner_ = nullptr;
  Gfx gfx_;
  bool done_ = false, accepted_ = false;
  Hsv hsv_;
  double hslS_ = 1.0;
  Rgb original_;
  Drag drag_ = Drag::None;
  Press press_ = Press::None;
  float mx_ = -1, my_ = -1;
  bool tracking_ = false;
  bool hexFocus_ = false;
  std::wstring hexText_;
  ID2D1Bitmap* wheel_ = nullptr;
  ID2D1RenderTarget* wheelTarget_ = nullptr;
  double wheelHue_ = -1;
  float wheelDpi_ = 0;
};

void PickerWindow::buildWheel() {
  ID2D1RenderTarget* rt = gfx_.target();
  if (!rt) return;
  if (wheel_ && wheelTarget_ == rt && wheelHue_ == hsv_.h && wheelDpi_ == gfx_.dpi()) return;
  if (wheel_) {
    wheel_->Release();
    wheel_ = nullptr;
  }
  const double s = scale();
  const UINT px = static_cast<UINT>(std::ceil(kWheelSize * s));
  const double c = px / 2.0, outer = kRingOuter * s, inner = kRingInner * s, tr = kTriRadius * s;
  const double triH = 1.5 * tr;  // equilateral height for circumradius tr
  Tri tri(tr);
  Rgb hue = HsvToRgb({hsv_.h, 1, 1});
  std::vector<uint32_t> buf(static_cast<size_t>(px) * px, 0);
  for (UINT y = 0; y < px; ++y) {
    for (UINT x = 0; x < px; ++x) {
      double dx = x + 0.5 - c, dy = y + 0.5 - c, d = std::sqrt(dx * dx + dy * dy);
      Rgb col;
      double a = 0;
      double ringA = std::min(d - inner, outer - d) + 0.5;
      if (ringA > 0) {
        double ang = std::atan2(-dy, dx) * 180.0 / 3.14159265358979323846;
        col = HsvToRgb({WrapHue(ang), 1, 1});
        a = Clamp01(ringA);
      } else if (d < inner) {
        double w0, w1, w2;
        tri.weights(dx, dy, w0, w1, w2);
        double edge = std::min({w0, w1, w2}) * triH + 0.5;
        if (edge > 0) {
          a = Clamp01(edge);
          w0 = std::max(0.0, w0), w1 = std::max(0.0, w1), w2 = std::max(0.0, w2);
          double sum = w0 + w1 + w2;
          w0 /= sum, w1 /= sum;
          col = {w0 * hue.r + w1, w0 * hue.g + w1, w0 * hue.b + w1};
        }
      }
      if (a <= 0) continue;
      auto ch = [a](double v) { return static_cast<uint32_t>(std::lround(Clamp01(v) * a * 255.0)); };
      buf[static_cast<size_t>(y) * px + x] = (static_cast<uint32_t>(std::lround(a * 255.0)) << 24) | (ch(col.r) << 16) |
                                             (ch(col.g) << 8) | ch(col.b);
    }
  }
  D2D1_BITMAP_PROPERTIES props =
      D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), gfx_.dpi(), gfx_.dpi());
  if (SUCCEEDED(rt->CreateBitmap(D2D1::SizeU(px, px), buf.data(), px * 4, props, &wheel_))) {
    wheelTarget_ = rt;
    wheelHue_ = hsv_.h;
    wheelDpi_ = gfx_.dpi();
  }
}

void PickerWindow::paint() {
  if (!gfx_.beginDraw()) return;
  Gfx& g = gfx_;
  ID2D1RenderTarget* rt = g.target();
  g.clear(theme::paper2);
  g.strokeRect({0.5f, 0.5f, kW - 1.0f, kH - 1.0f}, theme::ruleStrong);

  // Title bar (drag to move) and close button.
  g.text(tx("색 선택"), {16.0f, 0, kW - 70.0f, kTitleH}, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  RectF cr = closeRect();
  bool closeHot = cr.contains(mx_, my_);
  if (closeHot) g.fillRound(cr, 6.0f, theme::closeHover);
  DrawGlyph(g, Glyph::Close, cr.x + cr.w / 2, cr.y + cr.h / 2, 14, closeHot ? 0xFFFFFFFF : theme::ink2);
  g.line(0, kTitleH, kW, kTitleH, theme::rule);

  // Hue ring + triangle.
  buildWheel();
  if (wheel_) rt->DrawBitmap(wheel_, D2D1::RectF(kWheelX, kWheelY, kWheelX + kWheelSize, kWheelY + kWheelSize));
  {
    double a = hsv_.h * 3.14159265358979323846 / 180.0, rm = (kRingOuter + kRingInner) / 2.0;
    float hx = cx() + static_cast<float>(rm * std::cos(a)), hy = cy() - static_cast<float>(rm * std::sin(a));
    g.strokeCircle(hx, hy, 9.0f, 0xFF000000, 3.0f);
    g.strokeCircle(hx, hy, 9.0f, 0xFFFFFFFF, 1.5f);
    double w0, w1, w2;
    SvToWeights(hsv_.s, hsv_.v, w0, w1, w2);
    Tri tri(kTriRadius);
    float px = cx() + static_cast<float>(w0 * tri.x[0] + w1 * tri.x[1] + w2 * tri.x[2]);
    float py = cy() + static_cast<float>(w0 * tri.y[0] + w1 * tri.y[1] + w2 * tri.y[2]);
    uint32_t ring = hsv_.v > 0.55 && hsv_.s < 0.6 ? 0xFF101319 : 0xFFFFFFFF;
    g.strokeCircle(px, py, 6.5f, ring, 2.0f);
  }

  // New / previous color, hex entry, RGB readout.
  Rgb cur = current();
  RectF ns = newSwatch(), os = oldSwatch();
  g.fillRect(ns, ToArgb(cur));
  g.fillRect(os, ToArgb(original_));
  g.strokeRect({ns.x + 0.5f, ns.y + 0.5f, ns.w + os.w - 1.0f, ns.h - 1.0f}, theme::ruleStrong);
  if (os.contains(mx_, my_)) DrawGlyph(g, Glyph::RotateCcw, os.x + os.w / 2, os.y + os.h / 2, 13, To255(original_.r) + To255(original_.g) + To255(original_.b) > 380 ? 0xFF101319 : 0xFFFFFFFF);
  RectF hr = hexRect();
  g.fillRound(hr, theme::radiusInner, theme::paper);
  g.strokeRound({hr.x + 0.5f, hr.y + 0.5f, hr.w - 1, hr.h - 1}, theme::radiusInner, hexFocus_ ? theme::accent : theme::rule);
  g.text(hexText_, {hr.x + 10.0f, hr.y, hr.w - 20.0f, hr.h}, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM, true}, theme::ink);
  if (hexFocus_) {
    float tw = g.measure(hexText_, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM, true});
    g.line(hr.x + 11.0f + tw, hr.y + 10.0f, hr.x + 11.0f + tw, hr.bottom() - 10.0f, theme::accent, 1.5f);
  }
  RectF rr = rgbRect();
  // Two lines so all three channels fit in the narrow column next to the hex field.
  wchar_t rgbBuf[32];
  swprintf_s(rgbBuf, L"%d  %d  %d", To255(cur.r), To255(cur.g), To255(cur.b));
  g.text(L"RGB", {rr.x, rr.y + 1.0f, rr.w, 16.0f}, {10.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true}, theme::muted, TextAlign::Trailing);
  g.text(rgbBuf, {rr.x, rr.y + 17.0f, rr.w, 18.0f}, {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink2, TextAlign::Trailing);

  // HLS sliders.
  Hsl hsl = currentHsl();
  const wchar_t* labels[3] = {L"H", L"L", L"S"};
  for (int row = 0; row < 3; ++row) {
    RectF tr = sliderTrack(row);
    RectF lr = sliderRow(row);
    g.text(labels[row], {lr.x, lr.y, 20.0f, lr.h}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true}, theme::ink2);
    std::vector<D2D1_GRADIENT_STOP> stops;
    if (row == 0) {
      for (int i = 0; i <= 6; ++i) stops.push_back({i / 6.0f, ToD2D(HsvToRgb({i * 60.0, 1, 1}))});
    } else if (row == 1) {
      stops.push_back({0.0f, D2D1::ColorF(0, 0, 0)});
      stops.push_back({0.5f, ToD2D(HsvToRgb(HslToHsv({hsl.h, hsl.s, 0.5})))});
      stops.push_back({1.0f, D2D1::ColorF(1, 1, 1)});
    } else {
      stops.push_back({0.0f, ToD2D(HsvToRgb(HslToHsv({hsl.h, 0, hsl.l})))});
      stops.push_back({1.0f, ToD2D(HsvToRgb(HslToHsv({hsl.h, 1, hsl.l})))});
    }
    ID2D1GradientStopCollection* coll = nullptr;
    ID2D1LinearGradientBrush* br = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(stops.data(), static_cast<UINT32>(stops.size()), &coll)) &&
        SUCCEEDED(rt->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(tr.x, 0), D2D1::Point2F(tr.right(), 0)), coll, &br))) {
      rt->FillRoundedRectangle(D2D1::RoundedRect(tr.d2d(), 4.0f, 4.0f), br);
    }
    if (br) br->Release();
    if (coll) coll->Release();
    g.strokeRound({tr.x + 0.5f, tr.y + 0.5f, tr.w - 1, tr.h - 1}, 4.0f, theme::ruleStrong);

    double t = row == 0 ? hsl.h / 360.0 : (row == 1 ? hsl.l : hsl.s);
    float kx = tr.x + static_cast<float>(Clamp01(t)) * tr.w;
    RectF knob{kx - 4.0f, tr.y - 4.0f, 8.0f, tr.h + 8.0f};
    g.fillRound(knob, 3.0f, 0xFFFFFFFF);
    g.strokeRound({knob.x + 0.5f, knob.y + 0.5f, knob.w - 1, knob.h - 1}, 3.0f, 0xFF101319);

    wchar_t vb[16];
    if (row == 0) swprintf_s(vb, L"%d", static_cast<int>(std::lround(hsl.h)) % 360);
    else swprintf_s(vb, L"%d%%", static_cast<int>(std::lround((row == 1 ? hsl.l : hsl.s) * 100)));
    g.text(vb, {tr.right() + 6.0f, lr.y, spinUp(row).x - tr.right() - 10.0f, lr.h}, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM, true},
           theme::ink, TextAlign::Trailing);
    for (int k = 0; k < 2; ++k) {
      RectF sb = k == 0 ? spinUp(row) : spinDown(row);
      bool hot = sb.contains(mx_, my_);
      g.fillRound(sb, 3.0f, hot ? theme::paper4 : theme::paper3);
      DrawGlyph(g, k == 0 ? Glyph::ChevronUp : Glyph::ChevronDown, sb.x + sb.w / 2, sb.y + sb.h / 2, 10,
                hot ? theme::ink : theme::muted);
    }
  }

  // Recently picked colors (this session).
  g.text(tx("최근 색"), {16.0f, kRecentY, kW - 32.0f, 18.0f}, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::muted);
  const auto& recent = RecentColors();
  for (int i = 0; i < kMaxRecent; ++i) {
    RectF r = recentRect(i);
    Rgb c;
    if (i < static_cast<int>(recent.size()) && ParseHex(recent[static_cast<size_t>(i)], c)) {
      g.fillRound(r, 4.0f, ToArgb(c));
      g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, 4.0f, r.contains(mx_, my_) ? theme::ink : theme::ruleStrong);
    } else {
      g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, 4.0f, theme::rule, 1.0f, true);
    }
  }

  // Cancel / OK.
  RectF cb = cancelRect(), ob = okRect();
  bool cHot = cb.contains(mx_, my_), oHot = ob.contains(mx_, my_);
  g.fillRound(cb, theme::radiusInner, cHot ? theme::paper4 : theme::paper3);
  g.strokeRound({cb.x + 0.5f, cb.y + 0.5f, cb.w - 1, cb.h - 1}, theme::radiusInner, cHot ? theme::ruleStrong : theme::rule);
  g.text(tx("취소"), cb, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink2, TextAlign::Center);
  g.fillRound(ob, theme::radiusInner, oHot ? theme::accentHi : theme::accent);
  g.text(tx("확인"), ob, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accentInk, TextAlign::Center);

  if (!gfx_.endDraw()) {
    if (wheel_) {
      wheel_->Release();
      wheel_ = nullptr;
    }
    wheelTarget_ = nullptr;
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void PickerWindow::dragTo(float x, float y) {
  switch (drag_) {
    case Drag::Ring: {
      double ang = std::atan2(-(y - cy()), x - cx()) * 180.0 / 3.14159265358979323846;
      setHsv({WrapHue(ang), hsv_.s, hsv_.v});
      break;
    }
    case Drag::Tri: {
      Tri tri(kTriRadius);
      double w0, w1, w2, s, v;
      tri.weights(x - cx(), y - cy(), w0, w1, w2);
      WeightsToSv(w0, w1, w2, s, v, hsv_.s);
      setHsv({hsv_.h, s, v});
      break;
    }
    case Drag::SlH:
    case Drag::SlL:
    case Drag::SlS: {
      int row = drag_ == Drag::SlH ? 0 : (drag_ == Drag::SlL ? 1 : 2);
      RectF tr = sliderTrack(row);
      double t = Clamp01((x - tr.x) / tr.w);
      Hsl c = currentHsl();
      if (row == 0) c.h = std::min(t * 360.0, 359.999);
      else if (row == 1) c.l = t;
      else c.s = t;
      if (row == 0) setHsv({c.h, hsv_.s, hsv_.v});  // hue alone keeps the triangle position
      else setHsl(c);
      break;
    }
    case Drag::None: break;
  }
}

void PickerWindow::stepSlider(int row, int dir) {
  Hsl c = currentHsl();
  if (row == 0) {
    setHsv({WrapHue(std::lround(hsv_.h) + dir), hsv_.s, hsv_.v});
    return;
  }
  double& f = row == 1 ? c.l : c.s;
  f = Clamp01((std::lround(f * 100) + dir) / 100.0);
  setHsl(c);
}

void PickerWindow::finish(bool accept) {
  if (hexFocus_ && accept) applyHexText();
  accepted_ = accept;
  done_ = true;
}

LRESULT CALLBACK PickerWindow::Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  PickerWindow* self = reinterpret_cast<PickerWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    self = static_cast<PickerWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    self->hwnd_ = hwnd;
  }
  return self ? self->handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT PickerWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
  auto dipX = [this](LPARAM l) { return GET_X_LPARAM(l) / scale(); };
  auto dipY = [this](LPARAM l) { return GET_Y_LPARAM(l) / scale(); };
  switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      BeginPaint(hwnd_, &ps);
      paint();
      EndPaint(hwnd_, &ps);
      return 0;
    }
    case WM_SIZE: gfx_.resize(LOWORD(lp), HIWORD(lp)); return 0;
    case WM_DPICHANGED: {
      gfx_.setDpi(static_cast<float>(HIWORD(wp)));
      const RECT* r = reinterpret_cast<const RECT*>(lp);
      SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    }
    case WM_NCHITTEST: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd_, &pt);
      float x = pt.x / scale(), y = pt.y / scale();
      if (y < kTitleH && !closeRect().contains(x, y)) return HTCAPTION;
      return HTCLIENT;
    }
    case WM_MOUSEMOVE: {
      mx_ = dipX(lp);
      my_ = dipY(lp);
      if (!tracking_) {
        TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd_, 0};
        tracking_ = TrackMouseEvent(&tme) != 0;
      }
      if (drag_ != Drag::None) dragTo(mx_, my_);
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    }
    case WM_MOUSELEAVE:
      tracking_ = false;
      if (drag_ == Drag::None) mx_ = my_ = -1;
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    case WM_LBUTTONDOWN: {
      float x = dipX(lp), y = dipY(lp);
      mx_ = x, my_ = y;
      press_ = Press::None;
      bool wasHex = hexFocus_;
      if (hexRect().contains(x, y)) {
        if (!hexFocus_) {
          hexFocus_ = true;
          hexText_ = Widen(ToHex(current()));
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
      }
      if (wasHex) applyHexText();
      if (closeRect().contains(x, y)) press_ = Press::Close;
      else if (okRect().contains(x, y)) press_ = Press::Ok;
      else if (cancelRect().contains(x, y)) press_ = Press::Cancel;
      if (press_ != Press::None) return 0;
      if (oldSwatch().contains(x, y)) {
        setRgb(original_);
        return 0;
      }
      for (int i = 0; i < kMaxRecent && i < static_cast<int>(RecentColors().size()); ++i) {
        Rgb c;
        if (recentRect(i).contains(x, y) && ParseHex(RecentColors()[static_cast<size_t>(i)], c)) {
          setRgb(c);
          return 0;
        }
      }
      for (int row = 0; row < 3; ++row) {
        if (spinUp(row).contains(x, y)) return stepSlider(row, +1), 0;
        if (spinDown(row).contains(x, y)) return stepSlider(row, -1), 0;
        RectF tr = sliderTrack(row);
        if (RectF{tr.x - 6.0f, tr.y - 8.0f, tr.w + 12.0f, tr.h + 16.0f}.contains(x, y)) {
          drag_ = row == 0 ? Drag::SlH : (row == 1 ? Drag::SlL : Drag::SlS);
          break;
        }
      }
      if (drag_ == Drag::None) {
        double dx = x - cx(), dy = y - cy(), d = std::sqrt(dx * dx + dy * dy);
        if (d >= kRingInner - 4.0 && d <= kRingOuter + 4.0) {
          drag_ = Drag::Ring;
        } else if (d < kRingInner) {
          double w0, w1, w2;
          Tri(kTriRadius).weights(dx, dy, w0, w1, w2);
          if (std::min({w0, w1, w2}) > -0.08) drag_ = Drag::Tri;
        }
      }
      if (drag_ != Drag::None) {
        SetCapture(hwnd_);
        dragTo(x, y);
      }
      return 0;
    }
    case WM_LBUTTONUP: {
      float x = dipX(lp), y = dipY(lp);
      if (drag_ != Drag::None) {
        drag_ = Drag::None;
        ReleaseCapture();
      }
      Press p = press_;
      press_ = Press::None;
      if (p == Press::Ok && okRect().contains(x, y)) finish(true);
      else if (p == Press::Cancel && cancelRect().contains(x, y)) finish(false);
      else if (p == Press::Close && closeRect().contains(x, y)) finish(false);
      return 0;
    }
    case WM_CAPTURECHANGED:
      drag_ = Drag::None;
      return 0;
    case WM_MOUSEWHEEL: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd_, &pt);
      float x = pt.x / scale(), y = pt.y / scale();
      int dir = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1;
      for (int row = 0; row < 3; ++row)
        if (sliderRow(row).contains(x, y)) return stepSlider(row, dir), 0;
      double dx = x - cx(), dy = y - cy();
      if (std::sqrt(dx * dx + dy * dy) <= kRingOuter) setHsv({WrapHue(std::lround(hsv_.h) + dir), hsv_.s, hsv_.v});
      return 0;
    }
    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        if (hexFocus_) {
          hexFocus_ = false;
          hexText_ = Widen(ToHex(current()));
          InvalidateRect(hwnd_, nullptr, FALSE);
        } else {
          finish(false);
        }
        return 0;
      }
      if (wp == VK_RETURN) {
        if (hexFocus_) applyHexText();
        else finish(true);
        return 0;
      }
      if (hexFocus_ && wp == VK_BACK && !hexText_.empty()) {
        hexText_.pop_back();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
      }
      if (hexFocus_ && wp == 'V' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        std::wstring clip;
        if (OpenClipboard(hwnd_)) {
          if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
            if (const wchar_t* t = static_cast<const wchar_t*>(GlobalLock(h))) {
              clip.assign(t, wcsnlen(t, 64));
              GlobalUnlock(h);
            }
          }
          CloseClipboard();
        }
        Rgb c;
        if (ParseHex(Narrow(clip), c)) {
          hexText_ = Widen(ToHex(c));
          applyHexText();
        }
        return 0;
      }
      return 0;
    case WM_CHAR:
      if (hexFocus_) {
        wchar_t ch = static_cast<wchar_t>(wp);
        bool hex = (ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'f') || (ch >= L'A' && ch <= L'F');
        if ((hex || (ch == L'#' && hexText_.empty())) && hexText_.size() < 7) {
          hexText_.push_back(static_cast<wchar_t>(towlower(ch)));
          Rgb c;
          std::string t = Narrow(hexText_);
          if ((t.size() == 7 || (t.size() == 6 && t[0] != '#')) && ParseHex(t, c)) {
            hsv_ = RgbToHsv(c, hsv_.h);  // live preview while typing; the text stays as typed
            Hsl l = HsvToHsl(hsv_);
            if (l.l > 0.0005 && l.l < 0.9995) hslS_ = l.s;
          }
          InvalidateRect(hwnd_, nullptr, FALSE);
        }
      }
      return 0;
    case WM_CLOSE:
      finish(false);
      return 0;
    default: break;
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}

bool PickerWindow::run(HWND owner, const Rgb& initial, Rgb& out) {
  owner_ = owner;
  original_ = initial;
  hsv_ = RgbToHsv(initial, 0);
  Hsl l = HsvToHsl(hsv_);
  hslS_ = (l.l > 0.0005 && l.l < 0.9995) ? l.s : 1.0;
  hexText_ = Widen(ToHex(initial));

  HINSTANCE inst = GetModuleHandleW(nullptr);
  static bool registered = false;
  if (!registered) {
    WNDCLASSEXW wc{sizeof wc};
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = &PickerWindow::Proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    registered = RegisterClassExW(&wc) != 0;
    if (!registered) return false;
  }

  UINT dpi = owner ? GetDpiForWindow(owner) : 96;
  if (dpi == 0) dpi = 96;
  int w = MulDiv(static_cast<int>(kW), static_cast<int>(dpi), 96), h = MulDiv(static_cast<int>(kH), static_cast<int>(dpi), 96);
  // Centered on the cursor's side of the owner, kept inside the monitor's work area.
  POINT cur{};
  GetCursorPos(&cur);
  MONITORINFO mi{sizeof mi};
  GetMonitorInfoW(MonitorFromPoint(cur, MONITOR_DEFAULTTONEAREST), &mi);
  int x = cur.x - w / 2, y = cur.y - h / 3;
  x = std::clamp(x, static_cast<int>(mi.rcWork.left) + 8, std::max(static_cast<int>(mi.rcWork.left) + 8, static_cast<int>(mi.rcWork.right) - w - 8));
  y = std::clamp(y, static_cast<int>(mi.rcWork.top) + 8, std::max(static_cast<int>(mi.rcWork.top) + 8, static_cast<int>(mi.rcWork.bottom) - h - 8));

  HWND hwnd = CreateWindowExW(0, kClassName, tx("색 선택").c_str(), WS_POPUP, x, y, w, h, owner, nullptr, inst, this);
  if (!hwnd) return false;
  if (!gfx_.init(hwnd)) {
    DestroyWindow(hwnd);
    return false;
  }
  gfx_.setDpi(static_cast<float>(GetDpiForWindow(hwnd) ? GetDpiForWindow(hwnd) : dpi));

  if (owner) EnableWindow(owner, FALSE);
  ShowWindow(hwnd, SW_SHOW);
  SetForegroundWindow(hwnd);
  MSG msg;
  bool quit = false;
  int quitCode = 0;
  while (!done_) {
    BOOL r = GetMessageW(&msg, nullptr, 0, 0);
    if (r <= 0) {
      quit = r == 0;
      quitCode = static_cast<int>(msg.wParam);
      break;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (owner) {
    EnableWindow(owner, TRUE);  // before destroying, so activation returns to the owner
    SetActiveWindow(owner);
  }
  if (wheel_) wheel_->Release();
  wheel_ = nullptr;
  gfx_.shutdown();
  DestroyWindow(hwnd);
  if (quit) PostQuitMessage(quitCode);
  if (!accepted_) return false;
  out = current();
  return true;
}

}  // namespace

bool ShowColorPicker(HWND owner, const std::string& currentHex, std::string& outHex) {
  Rgb init{0x86 / 255.0, 0xef / 255.0, 0xac / 255.0};
  ParseHex(currentHex, init);
  PickerWindow win;
  Rgb picked;
  if (!win.run(owner, init, picked)) return false;
  outHex = ToHex(picked);
  auto& recent = RecentColors();
  recent.erase(std::remove(recent.begin(), recent.end(), outHex), recent.end());
  recent.insert(recent.begin(), outHex);
  if (recent.size() > kMaxRecent) recent.resize(kMaxRecent);
  return true;
}

// Every color field in the app opens the in-app picker (no Windows ChooseColor dialog).
bool PickColor(HWND owner, const std::string& current, std::string& out) { return ShowColorPicker(owner, current, out); }
