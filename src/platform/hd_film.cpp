// SPDX-License-Identifier: GPL-3.0-or-later
// See hd_film.h.
#include "hd_film.h"

#include <dav1d/dav1d.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <exception>
#include <utility>

namespace afu {
namespace {

// Y'CbCr (4:2:0, 8 to 12 bits) to RGB. The colour planes have half the size, their samples level with the left one
// of two pixels and between two rows (AV1's usual place), and are blended to the pixels' places.
template <typename Sample>
void to_rgb(const Dav1dPicture& p, std::vector<std::uint32_t>& out) {
  const int w = p.p.w, h = p.p.h, cw = (w + 1) / 2, ch = (h + 1) / 2, bits = p.p.bpc;
  const bool full = p.seq_hdr->color_range != 0;
  const bool sd = p.seq_hdr->mtrx == DAV1D_MC_BT601 || p.seq_hdr->mtrx == DAV1D_MC_BT470BG;
  const double kr = sd ? 0.299 : 0.2126, kb = sd ? 0.114 : 0.0722, kg = 1 - kr - kb;
  const double top = double((1 << bits) - 1), unit = double(1 << (bits - 8));
  // 16 fraction bits for brightness; the colour sums below carry a factor of 8, taken off here
  const double y_scale = 255.0 / (full ? top : 219 * unit) * 65536, c_scale = 255.0 / (full ? top : 224 * unit) * 65536 / 8;
  const int black = full ? 0 : 16 << (bits - 8), middle = (1 << (bits - 1)) * 8;
  const std::int32_t ky = std::int32_t(y_scale + 0.5), rv = std::int32_t(2 * (1 - kr) * c_scale + 0.5),
                     bu = std::int32_t(2 * (1 - kb) * c_scale + 0.5), gu = std::int32_t(2 * (1 - kb) * kb / kg * c_scale + 0.5),
                     gv = std::int32_t(2 * (1 - kr) * kr / kg * c_scale + 0.5);
  out.resize(std::size_t(w) * std::size_t(h));
  std::vector<std::int32_t> u(std::size_t(cw) + 1), v(std::size_t(cw) + 1);
  auto row = [](const Dav1dPicture& pic, int plane, int y) {
    return reinterpret_cast<const Sample*>(static_cast<const std::uint8_t*>(pic.data[plane]) + pic.stride[plane ? 1 : 0] * y);
  };
  for (int y = 0; y < h; ++y) {
    const int near = y / 2, far = std::clamp(near + (y & 1 ? 1 : -1), 0, ch - 1);
    const Sample *u0 = row(p, 1, near), *u1 = row(p, 1, far), *v0 = row(p, 2, near), *v1 = row(p, 2, far);
    for (int x = 0; x < cw; ++x) {
      u[std::size_t(x)] = 3 * u0[x] + u1[x];
      v[std::size_t(x)] = 3 * v0[x] + v1[x];
    }
    u[std::size_t(cw)] = u[std::size_t(cw) - 1];
    v[std::size_t(cw)] = v[std::size_t(cw) - 1];
    const Sample* from = row(p, 0, y);
    std::uint32_t* to = out.data() + std::size_t(y) * std::size_t(w);
    for (int x = 0; x < w; ++x) {
      const std::size_t c = std::size_t(x / 2), d = c + std::size_t(x & 1);
      const std::int32_t cu = u[c] + u[d] - middle, cv = v[c] + v[d] - middle;
      const std::int32_t l = (from[x] - black) * ky + 32768;
      const std::int32_t r = std::clamp((l + rv * cv) >> 16, 0, 255);
      const std::int32_t g = std::clamp((l - gu * cu - gv * cv) >> 16, 0, 255);
      const std::int32_t b = std::clamp((l + bu * cu) >> 16, 0, 255);
      to[x] = std::uint32_t(r << 16 | g << 8 | b);
    }
  }
}

}  // namespace

HdFilm::~HdFilm() {
  {
    std::lock_guard lock(mutex_);
    quit_ = true;
  }
  room_.notify_all();
  if (thread_.joinable()) thread_.join();
}

bool HdFilm::open(const enhance::PackFilm& film) {
  film_ = film;
  if (!reader_.open(film.video)) {
    error_ = reader_.error;
    return false;
  }
  thread_ = std::thread([this] { run(); });
  return true;
}

void HdFilm::wait_first(int ms) {
  std::unique_lock lock(mutex_);
  ready_.wait_for(lock, std::chrono::milliseconds(ms), [&] { return !queue_.empty() || failed_; });
}

std::string HdFilm::error() {
  std::lock_guard lock(mutex_);
  return error_;
}

void HdFilm::fail(const std::string& why) {
  {
    std::lock_guard lock(mutex_);
    failed_ = true;
    error_ = why;
  }
  ready_.notify_all();
}

const HdFilm::Picture* HdFilm::picture(int index) {
  std::lock_guard lock(mutex_);
  wanted_ = std::max(wanted_, index);
  bool taken = false;
  while (!queue_.empty() && queue_.front().index <= index) {
    if (current_.rgb.capacity()) spare_.push_back(std::move(current_.rgb));
    current_ = std::move(queue_.front());
    queue_.pop_front();
    taken = true;
  }
  if (taken) room_.notify_all();
  // (a failure shows once the pictures decoded before it are used up)
  if (failed_ && queue_.empty() && current_.index < index) return nullptr;
  return current_.index < 0 ? nullptr : &current_;
}

void HdFilm::run() {
  try {
    decode();
  } catch (const std::exception& e) {  // (out of memory)
    fail(e.what());
  }
}

// Takes a decoded picture into the queue, waiting for room; false when the film is closed or the picture is no use.
bool HdFilm::put(const void* dav1d_picture) {
  const Dav1dPicture& p = *static_cast<const Dav1dPicture*>(dav1d_picture);
  if (p.p.layout != DAV1D_PIXEL_LAYOUT_I420) {
    fail("its colours are not stored as 4:2:0");
    return false;
  }
  if (p.p.w != film_.width || p.p.h != film_.height) {
    fail("its pictures do not have the size its description gives");
    return false;
  }
  Picture out;
  out.index = made_++;
  out.width = p.p.w;
  out.height = p.p.h;
  {
    std::unique_lock lock(mutex_);
    room_.wait(lock, [&] { return quit_ || queue_.size() < kAhead; });
    if (quit_) return false;
    // too late to be shown (but now and then one is, so that a slow computer shows a film and not a still)
    if (out.index < wanted_ && out.index < put_ + 8 && out.index + 1 < pictures()) return true;
    put_ = out.index;
    if (!spare_.empty()) {
      out.rgb = std::move(spare_.back());
      spare_.pop_back();
    }
  }
  if (p.p.bpc == 8) to_rgb<std::uint8_t>(p, out.rgb);
  else to_rgb<std::uint16_t>(p, out.rgb);
  {
    std::lock_guard lock(mutex_);
    queue_.push_back(std::move(out));
  }
  ready_.notify_all();
  return true;
}

void HdFilm::decode() {
  Dav1dSettings settings;
  dav1d_default_settings(&settings);
  settings.n_threads = std::clamp(int(std::thread::hardware_concurrency()), 1, 8);
  settings.frame_size_limit = 7680u * 4800u;
  settings.logger.callback = nullptr;
  Dav1dContext* context = nullptr;
  if (dav1d_open(&context, &settings) < 0) return fail("the AV1 decoder could not be started");
  struct Closer {
    Dav1dContext*& c;
    ~Closer() { dav1d_close(&c); }
  } closer{context};
  // Hands out what is decoded; false to stop. Asked again without new data, dav1d finishes all it has begun, so
  // between packets it is asked once only: its threads can then work on several pictures at a time.
  auto drain = [&](bool& broken, bool all) {
    do {
      Dav1dPicture p{};
      const int got = dav1d_get_picture(context, &p);
      if (got == DAV1D_ERR(EAGAIN)) return true;
      if (got < 0) {
        broken = true;
        return false;
      }
      struct Release {
        Dav1dPicture& p;
        ~Release() { dav1d_picture_unref(&p); }
      } release{p};
      if (!put(&p)) return false;
      if (made_ >= pictures()) return false;  // all there are to show
    } while (all);
    return true;
  };
  bool broken = false;
  std::vector<std::uint8_t> packet;
  while (reader_.next(packet)) {
    Dav1dData data{};
    std::uint8_t* to = dav1d_data_create(&data, packet.size());
    if (!to) return fail("out of memory");
    std::memcpy(to, packet.data(), packet.size());
    while (data.sz > 0) {
      const int sent = dav1d_send_data(context, &data);
      if (sent < 0 && sent != DAV1D_ERR(EAGAIN)) {
        dav1d_data_unref(&data);
        return fail("its AV1 data is damaged");
      }
      if (!drain(broken, false)) {
        if (data.sz > 0) dav1d_data_unref(&data);
        if (broken) fail("its AV1 data is damaged");
        return;
      }
    }
  }
  if (!reader_.error.empty()) return fail(reader_.error);
  // the pictures still in the decoder's threads
  if (!drain(broken, true)) {
    if (broken) fail("its AV1 data is damaged");
    return;
  }
  if (made_ < pictures()) fail("it ends early");
}

}  // namespace afu
