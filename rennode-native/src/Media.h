#pragma once
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Gfx.h"

// Native Windows Media Foundation + WinMM audio & video playback (zero third-party deps).
// - AudioEngine: low-latency multi-channel PCM mixer (preview with seek/pause, BGM loop,
//   voice, overlapping SFX/typing ticks with LRU PCM cache). Opens waveOut lazily on demand
//   and closes it automatically when idle so idle memory/CPU stay near zero.
// - VideoPlayer: IMFSourceReader RGB32 frame decoder + optional synchronized audio stream,
//   uploading frames to a Direct2D bitmap for AssetView and StageView cutscenes.

class MediaRuntime {
 public:
  MediaRuntime();
  ~MediaRuntime();
  MediaRuntime(const MediaRuntime&) = delete;
  MediaRuntime& operator=(const MediaRuntime&) = delete;
  bool ok() const { return ok_; }

 private:
  bool ok_ = false;
};

struct DecodedPcm {
  std::vector<int16_t> samples;  // interleaved stereo 44100 Hz
  double durationSec = 0.0;
};

// Decodes an audio file to 44100 Hz 16-bit stereo PCM using Media Foundation (with WAV fallback).
// Returns false and fills `error` if the file or codec is unsupported.
bool DecodeAudioFilePcm(const std::wstring& path, DecodedPcm& out, std::wstring& error, size_t maxSeconds = 600);

class AudioEngine {
 public:
  AudioEngine();
  ~AudioEngine();
  AudioEngine(const AudioEngine&) = delete;
  AudioEngine& operator=(const AudioEngine&) = delete;

  void shutdown();

  // ---- Inline preview channel (AssetView & Inspector)
  bool playPreview(const std::wstring& path, float volume = 0.9f);
  void togglePreview(const std::wstring& path, float volume = 0.9f);
  void pausePreview();
  void resumePreview();
  void stopPreview();
  void seekPreview(double seconds);
  std::wstring previewPath() const;
  bool previewPlaying() const;
  bool previewPaused() const;
  double previewPosition() const;
  double previewDuration() const;
  std::wstring previewError() const;

  // ---- Playtest channels (StageView)
  void playBgm(const std::wstring& path, float volume = 0.8f, bool loop = true);
  void stopBgm();
  void playVoice(const std::wstring& path, float volume = 1.0f);
  void stopVoice();
  void playSfx(const std::wstring& path, float volume = 0.9f);
  void stopPlaytest();

  // ---- Video audio feed (44100 Hz stereo int16 PCM)
  void pushVideoAudio(const int16_t* samples, size_t sampleCount, float volume = 1.0f, bool respectMute = true);
  void clearVideoAudio();
  uint64_t videoSamplesReceived() const { return videoSamplesReceived_.load(std::memory_order_relaxed); }

  void setMuted(bool muted);
  bool muted() const { return muted_.load(std::memory_order_relaxed); }
  void setPlaytestVolume(float volume);
  float playtestVolume() const { return playtestVolume_.load(std::memory_order_relaxed); }

  // True while preview audio is actively playing (so UI can animate the seek bar).
  bool needsUiTick() const;

  // Evicts a cached file (e.g. after rename/delete).
  void forgetFile(const std::wstring& path);

 private:
  struct Track {
    std::shared_ptr<const DecodedPcm> pcm;
    std::wstring path;
    size_t framePos = 0;  // stereo frame index (2 int16 per frame)
    float volume = 1.0f;
    bool loop = false;
    bool playing = false;
    bool paused = false;
  };

  struct CacheEntry {
    std::shared_ptr<const DecodedPcm> pcm;
    uint64_t serial = 0;
  };

  std::shared_ptr<const DecodedPcm> loadCached(const std::wstring& path, std::wstring& error);
  void ensureMixerThread();
  void mixerLoop();
  bool hasActiveAudioLocked() const;

  mutable std::mutex mu_;
  Track preview_;
  Track bgm_;
  Track voice_;
  std::vector<Track> sfx_;
  std::deque<int16_t> videoAudio_;
  float videoVolume_ = 1.0f;
  bool videoRespectMute_ = true;
  std::wstring previewError_;

  std::map<std::wstring, CacheEntry> cache_;
  size_t cacheBytes_ = 0;
  uint64_t cacheClock_ = 0;

  std::atomic<bool> muted_{false};
  std::atomic<float> playtestVolume_{0.85f};
  std::atomic<bool> stopThread_{false};
  std::atomic<uint64_t> videoSamplesReceived_{0};
  bool threadRunning_ = false;
  std::thread mixer_;
};

class VideoPlayer {
 public:
  VideoPlayer() = default;
  ~VideoPlayer();
  VideoPlayer(const VideoPlayer&) = delete;
  VideoPlayer& operator=(const VideoPlayer&) = delete;

  // Opens a video file and starts decoding frames. Pass `audio` to play embedded audio.
  bool open(const std::wstring& path, AudioEngine* audio = nullptr, bool loop = false, bool autoPlay = true, bool respectMute = true);
  void play();
  void pause();
  void toggle();
  void seek(double seconds);
  void stop();

  // Uploads the latest decoded frame (if updated) and renders it inside `dst`.
  void draw(Gfx& gfx, const RectF& dst, bool cover = false);

  bool isOpen() const;
  bool isPlaying() const;
  bool ended() const;
  double position() const;
  double duration() const;
  std::wstring path() const;
  std::wstring error() const;
  UINT videoWidth() const;
  UINT videoHeight() const;

  // Extracts a single preview thumbnail frame to a PNG/BGRA buffer without keeping the file open.
  static bool GrabFirstFrame(const std::wstring& path, UINT& width, UINT& height, std::vector<uint8_t>& bgra);

 private:
  void decodeLoop();
  void releaseBitmap();

  AudioEngine* audio_ = nullptr;
  std::wstring path_;
  std::wstring error_;
  bool loop_ = false;
  bool respectMute_ = true;

  mutable std::mutex mu_;
  std::vector<uint8_t> frameBgra_;
  UINT frameW_ = 0, frameH_ = 0;
  uint64_t frameSerial_ = 0;
  uint64_t uploadedSerial_ = 0;
  ID2D1Bitmap* bitmap_ = nullptr;
  ID2D1HwndRenderTarget* bitmapTarget_ = nullptr;

  std::atomic<bool> open_{false};
  std::atomic<bool> playing_{false};
  std::atomic<bool> ended_{false};
  std::atomic<bool> stopReq_{false};
  std::atomic<double> position_{0.0};
  std::atomic<double> duration_{0.0};
  std::atomic<double> seekReq_{-1.0};
  std::thread worker_;
};
