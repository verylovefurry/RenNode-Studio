#include "Icons.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

namespace {
struct Pen {
  Gfx& g;
  float ox, oy, k, w;
  uint32_t c;
  D2D1_POINT_2F P(float x, float y) const { return D2D1::Point2F(ox + x * k, oy + y * k); }
  void line(float x1, float y1, float x2, float y2) const { g.line(ox + x1 * k, oy + y1 * k, ox + x2 * k, oy + y2 * k, c, w); }
  void poly(std::initializer_list<float> xy, bool closed = false) const {
    std::vector<D2D1_POINT_2F> pts;
    for (auto it = xy.begin(); it != xy.end(); it += 2) pts.push_back(P(*it, *(it + 1)));
    g.polyline(pts, c, w, closed);
  }
  void circle(float x, float y, float r) const { g.strokeCircle(ox + x * k, oy + y * k, r * k, c, w); }
  void dot(float x, float y, float r) const { g.fillCircle(ox + x * k, oy + y * k, r * k, c); }
  void rect(float x, float y, float rw, float rh, float rad = 2) const { g.strokeRound({ox + x * k, oy + y * k, rw * k, rh * k}, rad * k, c, w); }
  void arc(float x, float y, float r, float start, float sweep) const { g.arc(ox + x * k, oy + y * k, r * k, start, sweep, c, w); }
  void curve(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) const { g.bezier(P(x0, y0), P(x1, y1), P(x2, y2), P(x3, y3), c, w); }
};
}  // namespace

void DrawGlyph(Gfx& g, Glyph glyph, float cx, float cy, float size, uint32_t argb) {
  const float k = size / 24.0f;
  Pen p{g, cx - 12 * k, cy - 12 * k, k, std::max(1.0f, 2.0f * k), argb};
  switch (glyph) {
    case Glyph::Play: p.poly({8, 5, 19, 12, 8, 19}, true); break;
    case Glyph::Lock:
      p.rect(5, 11, 14, 10, 2);
      p.arc(12, 11, 4, 180, 180);
      break;
    case Glyph::Message:
      p.rect(3, 4, 18, 13, 3);
      p.poly({8, 17, 7, 21, 12, 17});
      break;
    case Glyph::Fork:
      p.line(12, 21, 12, 13);
      p.poly({5, 4, 5, 8, 12, 13, 19, 8, 19, 4});
      break;
    case Glyph::Zap: p.poly({13, 2, 5, 13, 12, 13, 11, 22, 19, 10, 12, 10}, true); break;
    case Glyph::Branch:
      p.line(7, 3, 7, 21);
      p.circle(17, 6, 2.5f);
      p.curve(7, 16, 7, 11, 17, 13, 17, 8.5f);
      break;
    case Glyph::Music:
      p.poly({9, 18, 9, 5, 20, 3, 20, 16});
      p.circle(6.5f, 18, 2.5f);
      p.circle(17.5f, 16, 2.5f);
      break;
    case Glyph::Volume:
      p.poly({3, 9, 7, 9, 12, 4, 12, 20, 7, 15, 3, 15}, true);
      p.arc(12, 12, 4, -50, 100);
      p.arc(12, 12, 8, -50, 100);
      break;
    case Glyph::Mic:
      p.rect(9, 2, 6, 12, 3);
      p.arc(12, 10, 7, 0, 180);
      p.line(12, 17, 12, 22);
      break;
    case Glyph::User:
      p.circle(12, 8, 4.5f);
      p.arc(12, 22, 8, 180, 180);
      break;
    case Glyph::Sparkles: p.poly({12, 3, 14, 10, 21, 12, 14, 14, 12, 21, 10, 14, 3, 12, 10, 10}, true); break;
    case Glyph::MoveH:
      p.line(3, 12, 21, 12);
      p.poly({7, 8, 3, 12, 7, 16});
      p.poly({17, 8, 21, 12, 17, 16});
      break;
    case Glyph::Image:
      p.rect(3, 4, 18, 16, 2);
      p.circle(8.5f, 9.5f, 1.8f);
      p.poly({21, 16, 15, 10.5f, 4, 20});
      break;
    case Glyph::Camera:
      p.rect(2, 7, 20, 13, 2);
      p.poly({7.5f, 7, 9, 4, 15, 4, 16.5f, 7});
      p.circle(12, 13.5f, 3.5f);
      break;
    case Glyph::Clock:
      p.circle(12, 12, 9);
      p.poly({12, 7, 12, 12, 15.5f, 14});
      break;
    case Glyph::Cursor:
      p.line(12, 4, 12, 20);
      p.line(8.5f, 4, 15.5f, 4);
      p.line(8.5f, 20, 15.5f, 20);
      break;
    case Glyph::Bell:
      p.arc(12, 10, 6, 180, 180);
      p.line(6, 10, 6, 16);
      p.line(18, 10, 18, 16);
      p.line(4, 16.5f, 20, 16.5f);
      p.arc(12, 18.5f, 2.2f, 0, 180);
      break;
    case Glyph::Film:
      p.rect(3, 3, 18, 18, 2);
      p.line(8, 3, 8, 21);
      p.line(16, 3, 16, 21);
      p.line(3, 12, 21, 12);
      break;
    case Glyph::Book:
      p.line(12, 6, 12, 20);
      p.poly({12, 6, 3, 4.5f, 3, 18.5f, 12, 20});
      p.poly({12, 6, 21, 4.5f, 21, 18.5f, 12, 20});
      break;
    case Glyph::Layout:
      p.rect(3, 3, 18, 18, 2);
      p.line(3, 9, 21, 9);
      p.line(9, 9, 9, 21);
      break;
    case Glyph::CornerUpRight:
      p.poly({5, 21, 5, 11, 20, 11});
      p.poly({15, 6, 20, 11, 15, 16});
      break;
    case Glyph::CornerDownRight:
      p.poly({5, 3, 5, 13, 20, 13});
      p.poly({15, 8, 20, 13, 15, 18});
      break;
    case Glyph::Shuffle:
      p.poly({2, 7, 7, 7, 16, 17, 21, 17});
      p.poly({2, 17, 7, 17, 16, 7, 21, 7});
      p.poly({18, 4, 21, 7, 18, 10});
      p.poly({18, 14, 21, 17, 18, 20});
      break;
    case Glyph::Braces:
      p.poly({9, 3, 7, 3, 6, 5, 6, 10, 3.5f, 12, 6, 14, 6, 19, 7, 21, 9, 21});
      p.poly({15, 3, 17, 3, 18, 5, 18, 10, 20.5f, 12, 18, 14, 18, 19, 17, 21, 15, 21});
      break;
    case Glyph::Flag:
      p.line(5, 22, 5, 3);
      p.poly({5, 4, 19, 4, 15.5f, 8.5f, 19, 13, 5, 13});
      break;
    case Glyph::Note:
      p.poly({4, 3, 20, 3, 20, 14, 14, 21, 4, 21}, true);
      p.poly({14, 21, 14, 14, 20, 14});
      break;
    case Glyph::Keyboard:
      p.rect(2, 6, 20, 13, 2);
      for (float x : {6.0f, 10.0f, 14.0f, 18.0f}) p.dot(x, 10.5f, 1.0f);
      p.line(7, 15, 17, 15);
      break;
    case Glyph::ChevronDown: p.poly({6, 9, 12, 15, 18, 9}); break;
    case Glyph::ChevronUp: p.poly({6, 15, 12, 9, 18, 15}); break;
    case Glyph::Undo:
      p.poly({8, 5, 3, 10, 8, 15});
      p.curve(3, 10, 14, 10, 21, 10, 21, 19);
      break;
    case Glyph::Redo:
      p.poly({16, 5, 21, 10, 16, 15});
      p.curve(21, 10, 10, 10, 3, 10, 3, 19);
      break;
    case Glyph::Plus:
      p.line(12, 5, 12, 19);
      p.line(5, 12, 19, 12);
      break;
    case Glyph::Close:
      p.line(6, 6, 18, 18);
      p.line(18, 6, 6, 18);
      break;
    case Glyph::Boxes:
      p.rect(3, 12, 8, 8, 1.5f);
      p.rect(13, 12, 8, 8, 1.5f);
      p.rect(8, 3, 8, 8, 1.5f);
      break;
    case Glyph::File:
      p.poly({6, 2, 14, 2, 19, 7, 19, 22, 6, 22}, true);
      p.poly({14, 2, 14, 7, 19, 7});
      break;
    case Glyph::Copy:
      p.rect(9, 9, 12, 12, 2);
      p.poly({5, 15, 3, 15, 3, 3, 15, 3, 15, 5});
      break;
    case Glyph::Trash:
      p.line(3, 6, 21, 6);
      p.poly({8, 6, 8, 3, 16, 3, 16, 6});
      p.poly({5, 6, 6, 21, 18, 21, 19, 6});
      p.line(10, 11, 10, 17);
      p.line(14, 11, 14, 17);
      break;
    case Glyph::ArrowUp:
      p.line(12, 20, 12, 4);
      p.poly({5, 11, 12, 4, 19, 11});
      break;
    case Glyph::ArrowDown:
      p.line(12, 4, 12, 20);
      p.poly({5, 13, 12, 20, 19, 13});
      break;
    case Glyph::Check: p.poly({4, 12, 10, 18, 20, 6}); break;
    case Glyph::FlipH:
      p.line(12, 2, 12, 22);
      p.poly({8, 6, 3, 18, 8, 18}, true);
      p.poly({16, 6, 21, 18, 16, 18}, true);
      break;
    case Glyph::Folder: p.poly({2, 6, 2, 20, 22, 20, 22, 8, 12, 8, 10, 5, 2, 5}, true); break;
    case Glyph::Pencil:
      p.poly({4, 20, 5, 15, 16, 4, 20, 8, 9, 19}, true);
      p.line(13, 7, 17, 11);
      break;
    case Glyph::Warning:
      p.poly({12, 3, 22, 20, 2, 20}, true);
      p.line(12, 9, 12, 14);
      p.dot(12, 17, 1.2f);
      break;
    case Glyph::Minus: p.line(5, 12, 19, 12); break;
    case Glyph::ChevronRight: p.poly({9, 5, 16, 12, 9, 19}); break;
    case Glyph::Search:
      p.circle(11, 11, 7);
      p.line(16, 16, 21, 21);
      break;
    case Glyph::Upload:
      p.line(12, 15, 12, 3);
      p.poly({7, 8, 12, 3, 17, 8});
      p.poly({3, 15, 3, 21, 21, 21, 21, 15});
      break;
    case Glyph::Package:
      p.poly({12, 2, 21, 7, 21, 17, 12, 22, 3, 17, 3, 7}, true);
      p.poly({3, 7, 12, 12, 21, 7});
      p.line(12, 12, 12, 22);
      p.line(7.5f, 4.5f, 16.5f, 9.5f);
      break;
    case Glyph::Gear:
      p.circle(12, 12, 3);
      for (int i = 0; i < 8; ++i) {
        float a = i * 3.14159265f / 4;
        p.line(12 + 6.5f * std::cos(a), 12 + 6.5f * std::sin(a), 12 + 9.5f * std::cos(a), 12 + 9.5f * std::sin(a));
      }
      p.circle(12, 12, 6.5f);
      break;
    case Glyph::CheckCircle:
      p.circle(12, 12, 9);
      p.poly({8, 12, 11, 15, 16, 9});
      break;
    case Glyph::Unlink:
      p.poly({9, 17, 7, 19, 4, 19, 4, 16, 6, 14});  // broken chain halves
      p.poly({15, 7, 17, 5, 20, 5, 20, 8, 18, 10});
      p.line(3, 3, 6, 6);
      p.line(18, 18, 21, 21);
      break;
    case Glyph::Download:
      p.line(12, 3, 12, 15);
      p.poly({7, 10, 12, 15, 17, 10});
      p.poly({3, 15, 3, 21, 21, 21, 21, 15});
      break;
    case Glyph::Languages:
      p.circle(12, 12, 9);
      p.line(3, 12, 21, 12);
      p.curve(12, 3, 7, 7, 7, 17, 12, 21);
      p.curve(12, 3, 17, 7, 17, 17, 12, 21);
      break;
    case Glyph::Shield:
      p.poly({12, 2, 20, 5, 20, 11, 12, 22, 4, 11, 4, 5}, true);
      p.poly({8, 12, 11, 15, 16, 9});
      break;
    case Glyph::External:
      p.poly({14, 3, 21, 3, 21, 10});
      p.line(21, 3, 11, 13);
      p.poly({18, 14, 18, 21, 3, 21, 3, 6, 10, 6});
      break;
    case Glyph::Database:
      p.curve(4, 6, 4, 1.5f, 20, 1.5f, 20, 6);  // top ellipse
      p.curve(4, 6, 4, 10.5f, 20, 10.5f, 20, 6);
      p.line(4, 6, 4, 18);
      p.line(20, 6, 20, 18);
      p.curve(4, 12, 4, 16.5f, 20, 16.5f, 20, 12);
      p.curve(4, 18, 4, 22.5f, 20, 22.5f, 20, 18);
      break;
    case Glyph::Puzzle:
      p.poly({4, 8, 9, 8, 9, 6});
      p.circle(11.5f, 5, 2.5f);
      p.poly({14, 6, 14, 8, 20, 8, 20, 13, 18, 13});
      p.circle(18, 15.5f, 2.5f);
      p.poly({18, 18, 20, 18, 20, 21, 4, 21, 4, 8});
      break;
    case Glyph::FolderOpen:
      p.poly({2, 19, 2, 5, 9, 5, 11, 8, 19, 8, 19, 11});
      p.poly({2, 19, 6, 11, 22, 11, 18, 19}, true);
      break;
    // Alignment: a guide line and two bars of different lengths resting on it.
    case Glyph::AlignLeft:
      p.line(4, 3, 4, 21);
      p.rect(7, 6, 12, 4, 1);
      p.rect(7, 14, 7, 4, 1);
      break;
    case Glyph::AlignCenterX:
      p.line(12, 3, 12, 21);
      p.rect(6, 6, 12, 4, 1);
      p.rect(8.5f, 14, 7, 4, 1);
      break;
    case Glyph::AlignRight:
      p.line(20, 3, 20, 21);
      p.rect(5, 6, 12, 4, 1);
      p.rect(10, 14, 7, 4, 1);
      break;
    case Glyph::AlignTop:
      p.line(3, 4, 21, 4);
      p.rect(6, 7, 4, 12, 1);
      p.rect(14, 7, 4, 7, 1);
      break;
    case Glyph::AlignMiddleY:
      p.line(3, 12, 21, 12);
      p.rect(6, 6, 4, 12, 1);
      p.rect(14, 8.5f, 4, 7, 1);
      break;
    case Glyph::AlignBottom:
      p.line(3, 20, 21, 20);
      p.rect(6, 5, 4, 12, 1);
      p.rect(14, 10, 4, 7, 1);
      break;
    // Distribution: two bars with guide lines through the edge (or centre) being spaced evenly.
    case Glyph::DistLeft:
    case Glyph::DistCenterX:
    case Glyph::DistRight: {
      p.rect(5, 8, 5, 8, 1);
      p.rect(14, 5, 5, 14, 1);
      float off = glyph == Glyph::DistLeft ? 0 : glyph == Glyph::DistCenterX ? 2.5f : 5;
      p.line(5 + off, 2, 5 + off, 22);
      p.line(14 + off, 2, 14 + off, 22);
      break;
    }
    case Glyph::DistTop:
    case Glyph::DistCenterY:
    case Glyph::DistBottom: {
      p.rect(8, 5, 8, 5, 1);
      p.rect(5, 14, 14, 5, 1);
      float off = glyph == Glyph::DistTop ? 0 : glyph == Glyph::DistCenterY ? 2.5f : 5;
      p.line(2, 5 + off, 22, 5 + off);
      p.line(2, 14 + off, 22, 14 + off);
      break;
    }
    case Glyph::SpaceX:
      p.line(3, 3, 3, 21);
      p.line(21, 3, 21, 21);
      p.rect(9, 7, 6, 10, 1);
      break;
    case Glyph::SpaceY:
      p.line(3, 3, 21, 3);
      p.line(3, 21, 21, 21);
      p.rect(7, 9, 10, 6, 1);
      break;
    case Glyph::Eye:
    case Glyph::EyeOff:
      p.curve(2, 12, 6, 5, 18, 5, 22, 12);
      p.curve(2, 12, 6, 19, 18, 19, 22, 12);
      p.circle(12, 12, 3);
      if (glyph == Glyph::EyeOff) p.line(4, 3, 20, 21);
      break;
    case Glyph::Maximize:  // fit to view: four corners
      p.poly({3, 8, 3, 3, 8, 3});
      p.poly({16, 3, 21, 3, 21, 8});
      p.poly({21, 16, 21, 21, 16, 21});
      p.poly({8, 21, 3, 21, 3, 16});
      break;
    case Glyph::Scan:  // actual size: corners around a frame
      p.poly({3, 7, 3, 3, 7, 3});
      p.poly({17, 3, 21, 3, 21, 7});
      p.poly({21, 17, 21, 21, 17, 21});
      p.poly({7, 21, 3, 21, 3, 17});
      p.rect(8, 8, 8, 8, 1);
      break;
    case Glyph::GuideV:
      p.line(12, 3, 12, 21);
      p.poly({7, 8, 4, 12, 7, 16});
      p.poly({17, 8, 20, 12, 17, 16});
      break;
    case Glyph::GuideH:
      p.line(3, 12, 21, 12);
      p.poly({8, 7, 12, 4, 16, 7});
      p.poly({8, 17, 12, 20, 16, 17});
      break;
    case Glyph::Type:
      p.poly({5, 7, 5, 4, 19, 4, 19, 7});
      p.line(12, 4, 12, 20);
      p.line(9, 20, 15, 20);
      break;
    case Glyph::RotateCcw:
      p.arc(12, 12, 8, 210, 300);
      p.poly({3.5f, 3.5f, 5.1f, 8, 9.5f, 6.5f});
      break;
    case Glyph::ImagePlus:
      p.rect(3, 6, 14, 14, 2);
      p.circle(7.5f, 10.5f, 1.5f);
      p.poly({17, 16, 13, 12, 4, 20});
      p.line(20, 2, 20, 8);
      p.line(17, 5, 23, 5);
      break;
  }
}
