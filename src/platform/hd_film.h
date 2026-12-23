// SPDX-License-Identifier: GPL-3.0-or-later
// The pictures of a video pack's film (afu/enhance/video_pack.h), decoded a little ahead by a thread of its own.
// AV1 decoding: dav1d (VideoLAN, BSD 2-Clause).
#pragma once
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "afu/enhance/mkv_reader.h"
#include "afu/enhance/video_pack.h"

namespace afu {

class HdFilm {
 public:
  HdFilm() = default;
  ~HdFilm();
  HdFilm(const HdFilm&) = delete;
  HdFilm& operator=(const HdFilm&) = delete;

  // Opens the film's video and starts decoding; false (see error()) if it cannot be used.
  bool open(const enhance::PackFilm& film);
  // Waits until the first picture is there or decoding failed, ms at most.
  void wait_first(int ms);

  struct Picture {
    int index = -1;
    int width = 0, height = 0;
    std::vector<std::uint32_t> rgb;  // 0x00RRGGBB
  };
  // The picture to show when `index` is due: that one, or the last one before it while decoding is behind.
  // Never waits. Null before the first picture and from a failure on (error() says why). Valid until the
  // next call; asked for with a growing index.
  const Picture* picture(int index);
  int pictures() const { return film_.source_frames * film_.per_source; }
  int per_source() const { return film_.per_source; }
  std::string error();

 private:
  void run();
  void decode();
  bool put(const void* dav1d_picture);
  void fail(const std::string& why);

  enhance::PackFilm film_;
  enhance::MkvReader reader_;
  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable room_, ready_;
  std::deque<Picture> queue_;  // decoded, in order
  Picture current_;
  std::vector<std::vector<std::uint32_t>> spare_;  // pictures' memory, used again
  int wanted_ = 0;
  int made_ = 0, put_ = 0;  // (the thread's own) pictures decoded so far, the last one kept
  bool quit_ = false, failed_ = false;
  std::string error_;
  static constexpr std::size_t kAhead = 6;
};

}  // namespace afu
