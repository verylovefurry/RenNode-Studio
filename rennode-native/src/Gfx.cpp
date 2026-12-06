#include "Gfx.h"

#include <dwrite_3.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>

namespace {
template <class T>
void Release(T*& p) {
  if (p) {
    p->Release();
    p = nullptr;
  }
}
D2D1_COLOR_F Color(uint32_t argb) {
  return D2D1::ColorF(((argb >> 16) & 0xFF) / 255.0f, ((argb >> 8) & 0xFF) / 255.0f, (argb & 0xFF) / 255.0f, ((argb >> 24) & 0xFF) / 255.0f);
}
bool HasFamily(IDWriteFactory* f, const wchar_t* name) {
  IDWriteFontCollection* fonts = nullptr;
  if (FAILED(f->GetSystemFontCollection(&fonts))) return false;
  UINT32 index = 0;
  BOOL exists = FALSE;
  fonts->FindFamilyName(name, &index, &exists);
  fonts->Release();
  return exists == TRUE;
}

// Repeating dot pattern (one dot per tile), cached per target.
struct DotPattern {
  ID2D1BitmapBrush* brush = nullptr;
  float gap = 0, radius = 0;
  uint32_t color = 0;
};
DotPattern g_dots;
}  // namespace

bool Gfx::init(HWND hwnd) {
  hwnd_ = hwnd;
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory_))) return false;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dwrite_)))) return false;
  // Same preference order as the Electron app's CSS font stacks.
  for (const wchar_t* f : {L"Pretendard Variable", L"Pretendard", L"Malgun Gothic"})
    if (HasFamily(dwrite_, f)) {
      uiFamily_ = f;
      break;
    }
  for (const wchar_t* f : {L"JetBrains Mono", L"Cascadia Code", L"D2Coding", L"Consolas"})
    if (HasFamily(dwrite_, f)) {
      monoFamily_ = f;
      break;
    }
  dpi_ = static_cast<float>(GetDpiForWindow(hwnd));
  D2D1_STROKE_STYLE_PROPERTIES rp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
  factory_->CreateStrokeStyle(rp, nullptr, 0, &round_);
  return createTarget();
}

void Gfx::shutdown() {
  Release(g_dots.brush);
  dropImages();
  imageSizes_.clear();
  for (auto& kv : formats_) Release(kv.second);
  formats_.clear();
  for (auto& kv : wrapFormats_) Release(kv.second);
  wrapFormats_.clear();
  for (auto& kv : richFormats_) Release(kv.second);
  richFormats_.clear();
  for (auto& kv : fontFiles_) Release(kv.second.collection);
  fontFiles_.clear();
  Release(wic_);
  Release(dash_);
  Release(round_);
  Release(brush_);
  Release(target_);
  Release(dwrite_);
  Release(factory_);
}

bool Gfx::createTarget() {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), dpi_, dpi_);
  D2D1_HWND_RENDER_TARGET_PROPERTIES hprops = D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(rc.right - rc.left, rc.bottom - rc.top));
  if (FAILED(factory_->CreateHwndRenderTarget(props, hprops, &target_))) return false;
  target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  if (FAILED(target_->CreateSolidColorBrush(Color(0xFFFFFFFF), &brush_))) {
    Release(target_);
    return false;
  }
  return true;
}

void Gfx::resize(UINT width, UINT height) {
  if (target_) target_->Resize(D2D1::SizeU(width, height));
}

void Gfx::setDpi(float dpi) {
  dpi_ = dpi;
  if (target_) target_->SetDpi(dpi, dpi);
}

bool Gfx::beginDraw() {
  if (!target_ && !createTarget()) return false;
  target_->BeginDraw();
  target_->SetTransform(D2D1::Matrix3x2F::Identity());
  return true;
}

bool Gfx::endDraw() {
  HRESULT hr = target_->EndDraw();
  if (hr == D2DERR_RECREATE_TARGET) {
    Release(g_dots.brush);
    Release(brush_);
    dropImages();  // bitmaps belong to the lost device
    Release(target_);
    return false;
  }
  return SUCCEEDED(hr);
}

void Gfx::setTransform(float scale, float dx, float dy) { target_->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(dx, dy)); }
void Gfx::resetTransform() { target_->SetTransform(D2D1::Matrix3x2F::Identity()); }
void Gfx::pushClip(const RectF& r) { target_->PushAxisAlignedClip(r.d2d(), D2D1_ANTIALIAS_MODE_ALIASED); }
void Gfx::popClip() { target_->PopAxisAlignedClip(); }
void Gfx::pushOpacity(float opacity) {
  // A null layer lets Direct2D manage the layer resource (Windows 8 and later).
  target_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), opacity), nullptr);
}
void Gfx::popOpacity() { target_->PopLayer(); }

ID2D1SolidColorBrush* Gfx::brush(uint32_t argb) {
  brush_->SetColor(Color(argb));
  return brush_;
}

ID2D1StrokeStyle* Gfx::dashStyle() {
  if (!dash_) {
    float dashes[] = {4.0f, 3.0f};
    D2D1_STROKE_STYLE_PROPERTIES p = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER, 10.0f, D2D1_DASH_STYLE_CUSTOM, 0.0f);
    factory_->CreateStrokeStyle(p, dashes, 2, &dash_);
  }
  return dash_;
}

void Gfx::clear(uint32_t argb) { target_->Clear(Color(argb)); }
void Gfx::fillRect(const RectF& r, uint32_t argb) { target_->FillRectangle(r.d2d(), brush(argb)); }
void Gfx::fillRound(const RectF& r, float radius, uint32_t argb) { target_->FillRoundedRectangle(D2D1::RoundedRect(r.d2d(), radius, radius), brush(argb)); }
void Gfx::strokeRound(const RectF& r, float radius, uint32_t argb, float width, bool dashed) {
  // Inset by half the stroke so the border stays inside the rectangle.
  RectF in{r.x + width / 2, r.y + width / 2, r.w - width, r.h - width};
  target_->DrawRoundedRectangle(D2D1::RoundedRect(in.d2d(), radius, radius), brush(argb), width, dashed ? dashStyle() : nullptr);
}
void Gfx::strokeRect(const RectF& r, uint32_t argb, float width, bool dashed) { target_->DrawRectangle(r.d2d(), brush(argb), width, dashed ? dashStyle() : nullptr); }
void Gfx::line(float x1, float y1, float x2, float y2, uint32_t argb, float width) {
  target_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), brush(argb), width, round_);
}
void Gfx::fillCircle(float cx, float cy, float r, uint32_t argb) { target_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), brush(argb)); }
void Gfx::strokeCircle(float cx, float cy, float r, uint32_t argb, float width) { target_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), brush(argb), width); }

void Gfx::bezier(D2D1_POINT_2F p0, D2D1_POINT_2F c1, D2D1_POINT_2F c2, D2D1_POINT_2F p1, uint32_t argb, float width) {
  ID2D1PathGeometry* geo = nullptr;
  ID2D1GeometrySink* sink = nullptr;
  if (FAILED(factory_->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) {
    Release(geo);
    return;
  }
  sink->BeginFigure(p0, D2D1_FIGURE_BEGIN_HOLLOW);
  sink->AddBezier(D2D1::BezierSegment(c1, c2, p1));
  sink->EndFigure(D2D1_FIGURE_END_OPEN);
  sink->Close();
  target_->DrawGeometry(geo, brush(argb), width, round_);
  sink->Release();
  geo->Release();
}

void Gfx::polyline(const std::vector<D2D1_POINT_2F>& pts, uint32_t argb, float width, bool closed, bool fill) {
  if (pts.size() < 2) return;
  ID2D1PathGeometry* geo = nullptr;
  ID2D1GeometrySink* sink = nullptr;
  if (FAILED(factory_->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) {
    Release(geo);
    return;
  }
  sink->BeginFigure(pts[0], fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
  for (size_t i = 1; i < pts.size(); ++i) sink->AddLine(pts[i]);
  sink->EndFigure(closed || fill ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
  sink->Close();
  if (fill) target_->FillGeometry(geo, brush(argb));
  else target_->DrawGeometry(geo, brush(argb), width, round_);
  sink->Release();
  geo->Release();
}

void Gfx::arc(float cx, float cy, float r, float startDeg, float sweepDeg, uint32_t argb, float width) {
  const float k = 3.14159265f / 180.0f;
  D2D1_POINT_2F a = D2D1::Point2F(cx + r * std::cos(startDeg * k), cy + r * std::sin(startDeg * k));
  D2D1_POINT_2F b = D2D1::Point2F(cx + r * std::cos((startDeg + sweepDeg) * k), cy + r * std::sin((startDeg + sweepDeg) * k));
  ID2D1PathGeometry* geo = nullptr;
  ID2D1GeometrySink* sink = nullptr;
  if (FAILED(factory_->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) {
    Release(geo);
    return;
  }
  sink->BeginFigure(a, D2D1_FIGURE_BEGIN_HOLLOW);
  sink->AddArc(D2D1::ArcSegment(b, D2D1::SizeF(r, r), 0, sweepDeg >= 0 ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                                std::fabs(sweepDeg) > 180 ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
  sink->EndFigure(D2D1_FIGURE_END_OPEN);
  sink->Close();
  target_->DrawGeometry(geo, brush(argb), width, round_);
  sink->Release();
  geo->Release();
}

void Gfx::dotGrid(const RectF& r, float gap, float dotRadius, uint32_t argb, float originX, float originY) {
  if (!g_dots.brush || g_dots.gap != gap || g_dots.radius != dotRadius || g_dots.color != argb) {
    Release(g_dots.brush);
    // Tile drawn at 4x so the dots stay round when the canvas is zoomed in.
    const float scale = 4.0f;
    ID2D1BitmapRenderTarget* tile = nullptr;
    if (FAILED(target_->CreateCompatibleRenderTarget(D2D1::SizeF(gap * scale, gap * scale), &tile))) return;
    ID2D1SolidColorBrush* b = nullptr;
    tile->CreateSolidColorBrush(Color(argb), &b);
    tile->BeginDraw();
    tile->Clear(D2D1::ColorF(0, 0, 0, 0));
    tile->FillEllipse(D2D1::Ellipse(D2D1::Point2F(gap * scale / 2, gap * scale / 2), dotRadius * scale, dotRadius * scale), b);
    tile->EndDraw();
    ID2D1Bitmap* bmp = nullptr;
    tile->GetBitmap(&bmp);
    target_->CreateBitmapBrush(bmp, D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR), &g_dots.brush);
    Release(bmp);
    Release(b);
    Release(tile);
    g_dots.gap = gap;
    g_dots.radius = dotRadius;
    g_dots.color = argb;
  }
  if (!g_dots.brush) return;
  g_dots.brush->SetTransform(D2D1::Matrix3x2F::Scale(0.25f, 0.25f) * D2D1::Matrix3x2F::Translation(originX - gap / 2, originY - gap / 2));
  target_->FillRectangle(r.d2d(), g_dots.brush);
}

IDWriteTextFormat* Gfx::format(const TextStyle& st) {
  auto it = formats_.find(st);
  if (it != formats_.end()) return it->second;
  IDWriteTextFormat* f = nullptr;
  dwrite_->CreateTextFormat(st.mono ? monoFamily_.c_str() : uiFamily_.c_str(), nullptr, st.weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, st.size, L"", &f);
  if (f) {
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    // Long labels end in "…" instead of being cut mid-glyph.
    DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    IDWriteInlineObject* ellipsis = nullptr;
    dwrite_->CreateEllipsisTrimmingSign(f, &ellipsis);
    f->SetTrimming(&trim, ellipsis);
    if (ellipsis) ellipsis->Release();
  }
  formats_[st] = f;
  return f;
}

void Gfx::text(std::wstring_view s, const RectF& r, const TextStyle& st, uint32_t argb, TextAlign align) {
  IDWriteTextFormat* f = format(st);
  if (!f || s.empty()) return;
  f->SetTextAlignment(align == TextAlign::Center ? DWRITE_TEXT_ALIGNMENT_CENTER : align == TextAlign::Trailing ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
  target_->DrawText(s.data(), static_cast<UINT32>(s.size()), f, r.d2d(), brush(argb), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

IDWriteTextFormat* Gfx::wrapFormat(const TextStyle& st) {
  auto it = wrapFormats_.find(st);
  if (it != wrapFormats_.end()) return it->second;
  IDWriteTextFormat* f = nullptr;
  dwrite_->CreateTextFormat(st.mono ? monoFamily_.c_str() : uiFamily_.c_str(), nullptr, st.weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, st.size, L"", &f);
  if (f) {
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
  }
  wrapFormats_[st] = f;
  return f;
}

void Gfx::textBlock(std::wstring_view s, const RectF& r, const TextStyle& st, uint32_t argb, float lineHeight, int maxLines) {
  if (s.empty()) return;
  IDWriteTextFormat* f = wrapFormat(st);
  if (!f) return;
  f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lineHeight, lineHeight * 0.8f);
  RectF box{r.x, r.y, r.w, lineHeight * maxLines};
  target_->DrawText(s.data(), static_cast<UINT32>(s.size()), f, box.d2d(), brush(argb), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

float Gfx::measure(std::wstring_view s, const TextStyle& st) {
  IDWriteTextFormat* f = format(st);
  if (!f || s.empty()) return 0;
  IDWriteTextLayout* layout = nullptr;
  if (FAILED(dwrite_->CreateTextLayout(s.data(), static_cast<UINT32>(s.size()), f, 10000.0f, 100.0f, &layout))) return 0;
  DWRITE_TEXT_METRICS m{};
  layout->GetMetrics(&m);
  layout->Release();
  return m.widthIncludingTrailingWhitespace;
}

int Gfx::countLines(std::wstring_view s, float width, const TextStyle& st, float lineHeight) {
  if (s.empty()) return 0;
  IDWriteTextFormat* f = wrapFormat(st);
  if (!f) return 1;
  f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lineHeight, lineHeight * 0.8f);
  IDWriteTextLayout* layout = nullptr;
  if (FAILED(dwrite_->CreateTextLayout(s.data(), static_cast<UINT32>(s.size()), f, width, 10000.0f, &layout))) return 1;
  DWRITE_TEXT_METRICS m{};
  layout->GetMetrics(&m);
  layout->Release();
  return static_cast<int>(m.lineCount);
}

// ---- Images ----------------------------------------------------------------------------------

void Gfx::dropImages() {
  for (auto& kv : images_)
    if (kv.second) kv.second->Release();
  images_.clear();
}

void Gfx::forgetImage(const std::wstring& path) {
  imageSizes_.erase(path);
  for (auto it = images_.begin(); it != images_.end();) {
    size_t bar = it->first.find(L'|');
    if (bar != std::wstring::npos && it->first.compare(bar + 1, std::wstring::npos, path) == 0) {
      if (it->second) it->second->Release();
      it = images_.erase(it);
    } else {
      ++it;
    }
  }
}

ID2D1Bitmap* Gfx::image(const std::wstring& path, UINT maxDim) {
  if (path.empty()) return nullptr;
  std::wstring key = std::to_wstring(maxDim) + L"|" + path;
  auto it = images_.find(key);
  if (it != images_.end()) return it->second;
  // Bound GPU texture cache both by count and estimated VRAM (~192 MiB).
  size_t estBytes = 0;
  for (const auto& kv : images_) {
    if (kv.second) {
      D2D1_SIZE_U sz = kv.second->GetPixelSize();
      estBytes += static_cast<size_t>(sz.width) * sz.height * 4;
    }
  }
  if (images_.size() > 350 || estBytes > 192u * 1024u * 1024u) dropImages();
  ID2D1Bitmap* result = nullptr;
  wicFactory();
  IWICBitmapDecoder* dec = nullptr;
  IWICBitmapFrameDecode* frame = nullptr;
  IWICBitmapScaler* scaler = nullptr;
  IWICFormatConverter* conv = nullptr;
  if (wic_ && target_ && SUCCEEDED(wic_->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
      SUCCEEDED(dec->GetFrame(0, &frame))) {
    UINT w = 0, h = 0;
    frame->GetSize(&w, &h);
    IWICBitmapSource* src = frame;
    if (w > 0 && h > 0 && (w > maxDim || h > maxDim)) {
      double k = static_cast<double>(maxDim) / (w > h ? w : h);
      UINT sw = static_cast<UINT>(w * k + 0.5), sh = static_cast<UINT>(h * k + 0.5);
      if (sw < 1) sw = 1;
      if (sh < 1) sh = 1;
      if (SUCCEEDED(wic_->CreateBitmapScaler(&scaler)) && SUCCEEDED(scaler->Initialize(frame, sw, sh, WICBitmapInterpolationModeFant))) src = scaler;
    }
    if (SUCCEEDED(wic_->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(src, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
      target_->CreateBitmapFromWicBitmap(conv, nullptr, &result);
  }
  Release(conv);
  Release(scaler);
  Release(frame);
  Release(dec);
  images_[key] = result;
  return result;
}

void Gfx::drawImage(ID2D1Bitmap* bmp, const RectF& dst, bool cover, float opacity, bool bottom, bool flipX) {
  if (!bmp || dst.w <= 0 || dst.h <= 0) return;
  D2D1_SIZE_F sz = bmp->GetSize();
  if (sz.width <= 0 || sz.height <= 0) return;
  D2D1_MATRIX_3X2_F saved;
  target_->GetTransform(&saved);
  if (flipX)  // mirrored around the box centre, like CSS transform: scaleX(-1)
    target_->SetTransform(D2D1::Matrix3x2F::Scale(-1, 1, D2D1::Point2F(dst.x + dst.w / 2, dst.y)) * saved);
  float sx = dst.w / sz.width, sy = dst.h / sz.height;
  if (cover) {
    float k = sx > sy ? sx : sy;
    float cw = dst.w / k, ch = dst.h / k;
    D2D1_RECT_F src = D2D1::RectF((sz.width - cw) / 2, (sz.height - ch) / 2, (sz.width + cw) / 2, (sz.height + ch) / 2);
    target_->DrawBitmap(bmp, dst.d2d(), opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
  } else {
    float k = sx < sy ? sx : sy;
    float w = sz.width * k, h = sz.height * k;
    RectF r{dst.x + (dst.w - w) / 2, bottom ? dst.bottom() - h : dst.y + (dst.h - h) / 2, w, h};
    target_->DrawBitmap(bmp, r.d2d(), opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
  }
  target_->SetTransform(saved);
}

void Gfx::drawImageFill(ID2D1Bitmap* bmp, const RectF& dst, float opacity) {
  if (!bmp || dst.w <= 0 || dst.h <= 0) return;
  target_->DrawBitmap(bmp, dst.d2d(), opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
}

IWICImagingFactory* Gfx::wicFactory() {
  if (!wic_) CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic_));
  return wic_;
}

bool Gfx::imageSize(const std::wstring& path, UINT& w, UINT& h) {
  auto it = imageSizes_.find(path);
  if (it == imageSizes_.end()) {
    UINT iw = 0, ih = 0;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    if (wicFactory() && SUCCEEDED(wic_->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &frame)))
      frame->GetSize(&iw, &ih);
    Release(frame);
    Release(dec);
    it = imageSizes_.emplace(path, std::make_pair(iw, ih)).first;
  }
  w = it->second.first;
  h = it->second.second;
  return w > 0 && h > 0;
}

// ---- Project fonts ---------------------------------------------------------------------------

const Gfx::FontFile& Gfx::fontFile(const std::wstring& file, int face) {
  std::wstring key = std::to_wstring(face) + L"|" + file;
  auto it = fontFiles_.find(key);
  if (it != fontFiles_.end()) return it->second;
  FontFile out;
  // One face of the file in its own collection, so the family it names is exactly that face.
  IDWriteFactory3* f3 = nullptr;
  IDWriteFontFile* fontFile = nullptr;
  IDWriteFontFaceReference* ref = nullptr;
  IDWriteFontSetBuilder* builder = nullptr;
  IDWriteFontSet* set = nullptr;
  IDWriteFontCollection1* coll = nullptr;
  if (SUCCEEDED(dwrite_->QueryInterface(__uuidof(IDWriteFactory3), reinterpret_cast<void**>(&f3))) &&
      SUCCEEDED(dwrite_->CreateFontFileReference(file.c_str(), nullptr, &fontFile)) &&
      SUCCEEDED(f3->CreateFontFaceReference(fontFile, static_cast<UINT32>(face < 0 ? 0 : face), DWRITE_FONT_SIMULATIONS_NONE, &ref)) &&
      SUCCEEDED(f3->CreateFontSetBuilder(&builder)) && SUCCEEDED(builder->AddFontFaceReference(ref)) && SUCCEEDED(builder->CreateFontSet(&set)) &&
      SUCCEEDED(f3->CreateFontCollectionFromFontSet(set, &coll)) && coll->GetFontFamilyCount() > 0) {
    IDWriteFontFamily* fam = nullptr;
    IDWriteLocalizedStrings* names = nullptr;
    if (SUCCEEDED(coll->GetFontFamily(0, &fam)) && SUCCEEDED(fam->GetFamilyNames(&names)) && names->GetCount() > 0) {
      UINT32 index = 0;
      BOOL exists = FALSE;
      names->FindLocaleName(L"en-us", &index, &exists);
      if (!exists) index = 0;
      UINT32 len = 0;
      names->GetStringLength(index, &len);
      std::wstring name(len + 1, L'\0');
      names->GetString(index, name.data(), len + 1);
      name.resize(len);
      out.family = name;
      out.collection = coll;
      coll = nullptr;
    }
    Release(names);
    Release(fam);
  }
  Release(coll);
  Release(set);
  Release(builder);
  Release(ref);
  Release(fontFile);
  Release(f3);
  return fontFiles_[key] = out;
}

std::wstring Gfx::fontFamilyOf(const std::wstring& file, int face) { return fontFile(file, face).family; }

IDWriteTextLayout* Gfx::richLayout(std::wstring_view s, const RichText& st) {
  IDWriteFontCollection* coll = nullptr;
  std::wstring family = st.font.family.empty() ? uiFamily_ : st.font.family;
  if (!st.font.file.empty()) {
    const FontFile& ff = fontFile(st.font.file, st.font.face);
    if (ff.collection) {
      coll = ff.collection;
      family = ff.family;
    } else {
      family = uiFamily_;  // unreadable file: the UI font, like a CSS fallback
    }
  }
  float size = st.size > 0.5f ? st.size : 0.5f;
  std::wstring key = std::to_wstring(st.font.face) + L"|" + st.font.file + L"|" + family + L"|" + std::to_wstring(size) + (st.bold ? L"|b" : L"|n");
  IDWriteTextFormat* fmt = nullptr;
  auto it = richFormats_.find(key);
  if (it != richFormats_.end()) {
    fmt = it->second;
  } else {
    if (richFormats_.size() > 300) {
      for (auto& kv : richFormats_)
        if (kv.second) kv.second->Release();
      richFormats_.clear();
    }
    dwrite_->CreateTextFormat(family.c_str(), coll, st.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                              DWRITE_FONT_STRETCH_NORMAL, size, L"", &fmt);
    richFormats_[key] = fmt;
  }
  if (!fmt) return nullptr;
  fmt->SetWordWrapping(st.wrapWidth > 0 ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
  fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
  fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
  if (st.lineHeight > 0) {
    float lh = st.lineHeight * size;
    // CSS centres the glyph box in the line: baseline ≈ half the line plus half of (ascent - descent).
    fmt->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lh, lh * 0.5f + size * 0.38f);
  } else {
    fmt->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_DEFAULT, 0, 0);
  }
  IDWriteTextLayout* layout = nullptr;
  if (FAILED(dwrite_->CreateTextLayout(s.data(), static_cast<UINT32>(s.size()), fmt, st.wrapWidth > 0 ? st.wrapWidth : 100000.0f, 100000.0f, &layout)))
    return nullptr;
  if (st.wrapWidth <= 0) {
    // Unwrapped block: as wide as its longest line, so alignment applies line by line.
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    layout->SetMaxWidth(m.widthIncludingTrailingWhitespace > 0 ? m.widthIncludingTrailingWhitespace : 1);
  }
  layout->SetTextAlignment(st.align == TextAlign::Center ? DWRITE_TEXT_ALIGNMENT_CENTER : st.align == TextAlign::Trailing ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                                                                                         : DWRITE_TEXT_ALIGNMENT_LEADING);
  return layout;
}

D2D1_SIZE_F Gfx::richSize(std::wstring_view s, const RichText& st) {
  if (s.empty()) {
    float lh = st.lineHeight > 0 ? st.lineHeight * st.size : st.size * 1.33f;
    return D2D1::SizeF(0, lh);
  }
  IDWriteTextLayout* layout = richLayout(s, st);
  if (!layout) return D2D1::SizeF(0, 0);
  DWRITE_TEXT_METRICS m{};
  layout->GetMetrics(&m);
  layout->Release();
  return D2D1::SizeF(st.wrapWidth > 0 ? m.widthIncludingTrailingWhitespace : m.layoutWidth, m.height);
}

void Gfx::richText(std::wstring_view s, float x, float y, const RichText& st, uint32_t argb) {
  if (s.empty()) return;
  IDWriteTextLayout* layout = richLayout(s, st);
  if (!layout) return;
  target_->DrawTextLayout(D2D1::Point2F(x, y), layout, brush(argb), D2D1_DRAW_TEXT_OPTIONS_NONE);
  layout->Release();
}

void Gfx::styledRichText(std::wstring_view s, const std::vector<RichSpan>& spans, float x, float y, const RichText& st, uint32_t baseArgb) {
  if (s.empty()) return;
  if (spans.empty()) {
    richText(s, x, y, st, baseArgb);
    return;
  }
  IDWriteTextLayout* layout = richLayout(s, st);
  if (!layout) return;
  std::vector<ID2D1SolidColorBrush*> tempBrushes;
  for (const RichSpan& sp : spans) {
    if (sp.length == 0 || sp.start >= s.size()) continue;
    UINT32 len = std::min(sp.length, static_cast<UINT32>(s.size()) - sp.start);
    DWRITE_TEXT_RANGE range{sp.start, len};
    if (sp.bold) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, range);
    if (sp.italic) layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, range);
    if (sp.underline) layout->SetUnderline(TRUE, range);
    if (sp.strike) layout->SetStrikethrough(TRUE, range);
    if (std::fabs(sp.sizeDelta) > 0.01f) {
      float sz = std::max(8.0f, st.size + sp.sizeDelta * 0.45f);
      layout->SetFontSize(sz, range);
    }
    if (sp.color != 0 || sp.alpha < 0.999f) {
      uint32_t c = sp.color ? sp.color : baseArgb;
      float baseA = ((c >> 24) & 0xFF) / 255.0f;
      float a = std::clamp(baseA * sp.alpha, 0.0f, 1.0f);
      D2D1_COLOR_F cf = D2D1::ColorF(((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f, a);
      ID2D1SolidColorBrush* sb = nullptr;
      if (SUCCEEDED(target_->CreateSolidColorBrush(cf, &sb)) && sb) {
        layout->SetDrawingEffect(sb, range);
        tempBrushes.push_back(sb);
      }
    }
  }
  target_->DrawTextLayout(D2D1::Point2F(x, y), layout, brush(baseArgb), D2D1_DRAW_TEXT_OPTIONS_NONE);
  layout->Release();
  for (ID2D1SolidColorBrush* sb : tempBrushes) sb->Release();
}
