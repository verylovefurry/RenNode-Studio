#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <map>
#include <string>
#include <string_view>
#include <vector>

// Thin Direct2D/DirectWrite layer: everything is drawn in DIPs (the render target carries the window DPI).
struct RectF {
  float x = 0, y = 0, w = 0, h = 0;
  float right() const { return x + w; }
  float bottom() const { return y + h; }
  bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  bool intersects(const RectF& o) const { return x < o.right() && o.x < right() && y < o.bottom() && o.y < bottom(); }
  D2D1_RECT_F d2d() const { return D2D1::RectF(x, y, x + w, y + h); }
};

enum class TextAlign { Leading, Center, Trailing };

struct TextStyle {
  float size = 13.5f;
  DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL;
  bool mono = false;
  bool operator<(const TextStyle& o) const {
    if (size != o.size) return size < o.size;
    if (weight != o.weight) return weight < o.weight;
    return mono < o.mono;
  }
};

// Text in a font the project chooses (game-screen previews): a font file face, or a system family.
struct FontSpec {
  std::wstring file;    // font file (TTF/OTF/TTC); takes precedence over family
  int face = 0;         // face index inside a collection file
  std::wstring family;  // system family; empty = the UI family
};
struct RichText {
  FontSpec font;
  float size = 16;
  bool bold = false;
  float lineHeight = 0;  // multiple of size (CSS line-height); 0 = the font's own spacing
  float wrapWidth = 0;   // wrap lines at this width; 0 = only at line breaks
  TextAlign align = TextAlign::Leading;  // line alignment inside the block
};

// Per-range style override for DirectWrite rich dialogue text ({b}, {i}, {u}, {s}, {color}, {size}, {alpha}).
struct RichSpan {
  UINT32 start = 0;
  UINT32 length = 0;
  bool bold = false;
  bool italic = false;
  bool underline = false;
  bool strike = false;
  uint32_t color = 0;      // 0 = use base color
  float sizeDelta = 0.0f;  // added to base size
  float alpha = 1.0f;      // 0..1
};

class Gfx {
 public:
  ~Gfx() { shutdown(); }
  void shutdown();
  bool init(HWND hwnd);
  void resize(UINT width, UINT height);
  void setDpi(float dpi);
  float dpi() const { return dpi_; }

  // Returns false when the device was lost and the frame should be redrawn.
  bool beginDraw();
  bool endDraw();

  // World transform for the canvas (scale then translate); identity when reset.
  void setTransform(float scale, float dx, float dy);
  void resetTransform();
  void pushClip(const RectF& r);
  void popClip();
  // Everything drawn until popOpacity() is composited at this opacity (CSS opacity on a subtree).
  void pushOpacity(float opacity);
  void popOpacity();

  void clear(uint32_t argb);
  void fillRect(const RectF& r, uint32_t argb);
  void fillRound(const RectF& r, float radius, uint32_t argb);
  void strokeRound(const RectF& r, float radius, uint32_t argb, float width = 1.0f, bool dashed = false);
  void strokeRect(const RectF& r, uint32_t argb, float width = 1.0f, bool dashed = false);
  void line(float x1, float y1, float x2, float y2, uint32_t argb, float width = 1.0f);
  void fillCircle(float cx, float cy, float r, uint32_t argb);
  void strokeCircle(float cx, float cy, float r, uint32_t argb, float width = 1.0f);
  void bezier(D2D1_POINT_2F p0, D2D1_POINT_2F c1, D2D1_POINT_2F c2, D2D1_POINT_2F p1, uint32_t argb, float width = 2.0f);
  void polyline(const std::vector<D2D1_POINT_2F>& pts, uint32_t argb, float width, bool closed = false, bool fill = false);
  void arc(float cx, float cy, float r, float startDeg, float sweepDeg, uint32_t argb, float width);
  // Fills the rectangle with a repeating dot grid anchored at (originX, originY) in the current transform.
  void dotGrid(const RectF& r, float gap, float dotRadius, uint32_t argb, float originX, float originY);

  // Single-line text, vertically centered in r and clipped to it ("…" when too long).
  void text(std::wstring_view s, const RectF& r, const TextStyle& st, uint32_t argb, TextAlign align = TextAlign::Leading);
  // Wrapped text from the top of r, at most maxLines lines of lineHeight.
  void textBlock(std::wstring_view s, const RectF& r, const TextStyle& st, uint32_t argb, float lineHeight, int maxLines);
  float measure(std::wstring_view s, const TextStyle& st);
  int countLines(std::wstring_view s, float width, const TextStyle& st, float lineHeight);

  // Laid-out text block in a project font: its size, and drawing it with the top-left at (x, y).
  D2D1_SIZE_F richSize(std::wstring_view s, const RichText& st);
  void richText(std::wstring_view s, float x, float y, const RichText& st, uint32_t argb);
  void styledRichText(std::wstring_view s, const std::vector<RichSpan>& spans, float x, float y, const RichText& st, uint32_t baseArgb);
  // Family name inside a font file face; empty when the file cannot be read as a font.
  std::wstring fontFamilyOf(const std::wstring& file, int face);

  // Image files decoded with WIC, scaled down to fit maxDim, cached per path; nullptr when unreadable.
  ID2D1Bitmap* image(const std::wstring& path, UINT maxDim = 320);
  // cover: fill dst and crop; otherwise fit inside dst (centred, or resting on the bottom edge).
  void drawImage(ID2D1Bitmap* bmp, const RectF& dst, bool cover, float opacity = 1.0f, bool bottom = false, bool flipX = false);
  // Stretches the whole bitmap over dst (CSS object-fit: fill).
  void drawImageFill(ID2D1Bitmap* bmp, const RectF& dst, float opacity = 1.0f);
  // Pixel size of the image file as stored; false when unreadable.
  bool imageSize(const std::wstring& path, UINT& w, UINT& h);
  void forgetImage(const std::wstring& path);

  const std::wstring& uiFamily() const { return uiFamily_; }
  const std::wstring& monoFamily() const { return monoFamily_; }
  ID2D1HwndRenderTarget* target() const { return target_; }

 private:
  bool createTarget();
  IDWriteTextFormat* format(const TextStyle& st);
  IDWriteTextFormat* wrapFormat(const TextStyle& st);
  ID2D1SolidColorBrush* brush(uint32_t argb);
  ID2D1StrokeStyle* dashStyle();

  HWND hwnd_ = nullptr;
  float dpi_ = 96.0f;
  ID2D1Factory* factory_ = nullptr;
  IDWriteFactory* dwrite_ = nullptr;
  ID2D1HwndRenderTarget* target_ = nullptr;
  ID2D1SolidColorBrush* brush_ = nullptr;
  ID2D1StrokeStyle* dash_ = nullptr;
  ID2D1StrokeStyle* round_ = nullptr;
  std::map<TextStyle, IDWriteTextFormat*> formats_;
  std::map<TextStyle, IDWriteTextFormat*> wrapFormats_;
  struct IWICImagingFactory* wic_ = nullptr;
  std::map<std::wstring, ID2D1Bitmap*> images_;  // key: maxDim|path; nullptr = failed to decode
  void dropImages();
  struct IWICImagingFactory* wicFactory();
  std::map<std::wstring, std::pair<UINT, UINT>> imageSizes_;  // (0, 0) = unreadable
  struct FontFile {
    IDWriteFontCollection* collection = nullptr;
    std::wstring family;
  };
  std::map<std::wstring, FontFile> fontFiles_;  // key: face|path
  std::map<std::wstring, IDWriteTextFormat*> richFormats_;
  const FontFile& fontFile(const std::wstring& file, int face);
  IDWriteTextLayout* richLayout(std::wstring_view s, const RichText& st);
  std::wstring uiFamily_ = L"Malgun Gothic";
  std::wstring monoFamily_ = L"Consolas";
};
