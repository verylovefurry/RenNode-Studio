#pragma once
// Smooth playback of teammates' cursors. Presence arrives only ~12 times a second, so drawing the raw
// coordinates makes cursors hop. Each sample carries the sender's velocity; on arrival a cubic Bezier
// (Hermite form) is built from the position and velocity currently on screen to the new position and
// velocity, and played over roughly one sample interval. The velocity handles bend the path the way the
// hand moved without waiting for the next sample, and the path stays continuous in position and velocity.
// Samples from senders that report no velocity (older apps or servers) use the velocity implied by the
// last two samples, which still gives a smooth ordinary Bezier path.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>

// Sender pacing: at most one presence message per interval while moving, and a final zero-velocity sample
// once the pointer has rested this long, so teammates' curves settle exactly where the pointer stopped.
inline constexpr double kPresenceIntervalMs = 50.0;
inline constexpr double kPresenceRestMs = 60.0;

struct CursorVec {
  double x = 0.0;
  double y = 0.0;
};

// One teammate's cursor. Times are in milliseconds on any monotonic clock; velocities in units per second.
class CursorTrack {
 public:
  static constexpr double kDefaultIntervalMs = 80.0;
  static constexpr double kMinDurationMs = 40.0;
  static constexpr double kMaxDurationMs = 160.0;
  static constexpr double kIdleGapMs = 400.0;  // a longer silence means the cursor was resting

  void reset(CursorVec pos, double nowMs) {
    p0_ = c0_ = c1_ = p1_ = pos;
    start_ = nowMs;
    duration_ = 0.0;
    lastPos_ = pos;
    lastArrival_ = nowMs;
    interval_ = kDefaultIntervalMs;
    valid_ = true;
  }

  // A new sample. hasVelocity is false for senders that do not report one.
  void push(CursorVec pos, CursorVec vel, bool hasVelocity, double nowMs) {
    if (!valid_) {
      reset(pos, nowMs);
      return;
    }
    double gap = nowMs - lastArrival_;
    bool resting = gap > kIdleGapMs;
    if (!resting && gap > 1.0) interval_ = interval_ * 0.7 + gap * 0.3;  // follow the sender's real rate
    if (!hasVelocity) {
      vel = resting || gap <= 1.0 ? CursorVec{} : CursorVec{(pos.x - lastPos_.x) * 1000.0 / gap, (pos.y - lastPos_.y) * 1000.0 / gap};
    }
    CursorVec from = position(nowMs);
    CursorVec fromVel = resting ? CursorVec{} : velocity(nowMs);
    double dur = std::clamp(interval_, kMinDurationMs, kMaxDurationMs);
    double sec = dur / 1000.0;
    double chord = std::hypot(pos.x - from.x, pos.y - from.y);
    p0_ = from;
    p1_ = pos;
    c0_ = Offset(from, ClampHandle({fromVel.x * sec / 3.0, fromVel.y * sec / 3.0}, chord));
    c1_ = Offset(pos, ClampHandle({-vel.x * sec / 3.0, -vel.y * sec / 3.0}, chord));
    start_ = nowMs;
    duration_ = dur;
    lastPos_ = pos;
    lastArrival_ = nowMs;
  }

  CursorVec position(double nowMs) const {
    double t = progress(nowMs);
    double u = 1.0 - t;
    double a = u * u * u, b = 3.0 * u * u * t, c = 3.0 * u * t * t, d = t * t * t;
    return {a * p0_.x + b * c0_.x + c * c1_.x + d * p1_.x, a * p0_.y + b * c0_.y + c * c1_.y + d * p1_.y};
  }

  // Derivative of the curve, in units per second; zero once the segment has finished.
  CursorVec velocity(double nowMs) const {
    if (duration_ <= 0.0 || nowMs - start_ >= duration_) return {};
    double t = progress(nowMs);
    double u = 1.0 - t;
    double k = 1000.0 / duration_;
    double a = 3.0 * u * u, b = 6.0 * u * t, c = 3.0 * t * t;
    return {k * (a * (c0_.x - p0_.x) + b * (c1_.x - c0_.x) + c * (p1_.x - c1_.x)),
            k * (a * (c0_.y - p0_.y) + b * (c1_.y - c0_.y) + c * (p1_.y - c1_.y))};
  }

  bool animating(double nowMs) const { return valid_ && duration_ > 0.0 && nowMs - start_ < duration_; }
  bool valid() const { return valid_; }
  CursorVec target() const { return p1_; }

 private:
  static CursorVec Offset(CursorVec p, CursorVec d) { return {p.x + d.x, p.y + d.y}; }
  // A handle longer than the distance travelled would loop past the target; cap it at the chord.
  static CursorVec ClampHandle(CursorVec h, double chord) {
    double len = std::hypot(h.x, h.y);
    if (len <= chord || len <= 0.0) return h;
    double s = chord / len;
    return {h.x * s, h.y * s};
  }
  double progress(double nowMs) const {
    if (duration_ <= 0.0) return 1.0;
    return std::clamp((nowMs - start_) / duration_, 0.0, 1.0);
  }

  CursorVec p0_, c0_, c1_, p1_;
  double start_ = 0.0;
  double duration_ = 0.0;
  CursorVec lastPos_;
  double lastArrival_ = 0.0;
  double interval_ = kDefaultIntervalMs;
  bool valid_ = false;
};

// Tracks for every teammate on the current canvas. The context names the canvas (script or GUI screen);
// moving to another canvas starts a fresh track so the cursor never sweeps across unrelated coordinates.
class PeerCursorSmoother {
 public:
  static double NowMs() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
  }

  // Call before feeding the current peer list; peers not fed again are dropped by endFeed.
  void beginFeed() { ++generation_; }

  // Feeds a peer's latest presence. Repeats of the last sample (other peers' updates re-push every peer)
  // are ignored so they do not restart the curve.
  void feed(int64_t userId, const std::string& context, float x, float y, float vx, float vy, bool hasVelocity, double nowMs) {
    Entry& e = entries_[userId];
    e.generation = generation_;
    if (e.track.valid() && e.context == context && e.x == x && e.y == y && e.vx == vx && e.vy == vy) return;
    bool fresh = !e.track.valid() || e.context != context;
    e.context = context;
    e.x = x;
    e.y = y;
    e.vx = vx;
    e.vy = vy;
    if (fresh) e.track.reset({x, y}, nowMs);
    else e.track.push({x, y}, {vx, vy}, hasVelocity, nowMs);
  }

  void endFeed() {
    for (auto it = entries_.begin(); it != entries_.end();) {
      if (it->second.generation != generation_) it = entries_.erase(it);
      else ++it;
    }
  }

  // Smoothed position, or false when the peer has no cursor on this canvas.
  bool position(int64_t userId, double nowMs, float& x, float& y) const {
    auto it = entries_.find(userId);
    if (it == entries_.end() || !it->second.track.valid()) return false;
    CursorVec p = it->second.track.position(nowMs);
    x = static_cast<float>(p.x);
    y = static_cast<float>(p.y);
    return true;
  }

  bool animating(double nowMs) const {
    for (const auto& [id, e] : entries_)
      if (e.track.animating(nowMs)) return true;
    return false;
  }

 private:
  struct Entry {
    CursorTrack track;
    std::string context;
    float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f;
    uint64_t generation = 0;
  };
  std::unordered_map<int64_t, Entry> entries_;
  uint64_t generation_ = 0;
};

// Sender side: velocity of the local pointer, smoothed over recent mouse moves, in units per second.
class PointerVelocity {
 public:
  void move(float x, float y, double nowMs) {
    if (has_) {
      double dt = nowMs - lastT_;
      if (dt > 0.5) {
        double ix = (x - lastX_) * 1000.0 / dt, iy = (y - lastY_) * 1000.0 / dt;
        if (dt > 100.0) {  // after a pause the old velocity says nothing about this move
          vx_ = ix;
          vy_ = iy;
        } else {
          vx_ = vx_ * 0.5 + ix * 0.5;
          vy_ = vy_ * 0.5 + iy * 0.5;
        }
      }
    }
    lastX_ = x;
    lastY_ = y;
    lastT_ = nowMs;
    has_ = true;
  }
  void stop() { vx_ = vy_ = 0.0; }
  float vx() const { return static_cast<float>(vx_); }
  float vy() const { return static_cast<float>(vy_); }
  double lastMoveMs() const { return lastT_; }

 private:
  float lastX_ = 0.0f, lastY_ = 0.0f;
  double lastT_ = 0.0;
  double vx_ = 0.0, vy_ = 0.0;
  bool has_ = false;
};
