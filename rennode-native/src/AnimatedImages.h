#pragma once
#include <string>
#include <vector>

#include "Json.h"

// Native animated image frame extraction (GIF, APNG, animated WebP) using Windows WIC
// plus self-contained APNG / WebP container parsers. Output matches Electron's
// saveAnimationFrames() format (assets/anim/<fnv1a-base36>/f000.png + project.animations[rel]).

inline constexpr size_t kMaxAnimationFrames = 600;

bool MayBeAnimatedImage(const std::string& relPath);

struct ExtractedAnimation {
  std::string imageName;
  std::vector<std::string> frames;
  std::vector<double> delays;
};

// Inspects `<projectDir>/<sourceRelPath>`. If it is a multi-frame GIF, APNG, or WebP,
// composites every frame onto a full RGBA canvas, writes PNG frames to `assets/anim/<id>/`,
// fills `out`, and returns true. Returns false with empty `error` for still images.
// Returns false with non-empty `error` when decoding fails or exceeds kMaxAnimationFrames.
bool ExtractAndSaveAnimation(const std::wstring& projectDir,
                             const std::string& sourceRelPath,
                             ExtractedAnimation& out,
                             std::wstring& error);

// Convenience wrapper: extracts frames for `relPath` if not already in project["animations"],
// stores `{ imageName, frames, delays }` into project["animations"][relPath], and returns
// the number of frames prepared (0 if still image or already present, -1 on error).
int RegisterProjectAnimation(const std::wstring& projectDir,
                             Json& project,
                             const std::string& relPath,
                             std::wstring& error);

// Returns the frame path to display at `nowSec` for an image registered in project["animations"],
// or `relPath` unchanged for still images.
std::string ActiveAnimationFramePath(const Json& project, const std::string& relPath, double nowSec);

// True if `project["animations"]` has at least one entry.
bool ProjectHasAnimations(const Json& project);

// Monotonic clock in seconds for animation frame playback.
double AnimNowSec();
