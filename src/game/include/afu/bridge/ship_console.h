// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "afu/bridge/bridge.h"
#include "afu/bridge/transporter.h"
#include "afu/sprite/layers.h"

namespace afu::bridge {

class ShipConsole {
 public:
  using Point = sprite::ShipView::Point;
  enum class Popup { None, History, Crew, Equipment };
  enum class Action { None, Original, View, History, Record, Pad, Crew, Clear, Equipment, Take, Return, Scroll, Close };
  struct Target {
    Action action = Action::None;
    int value = 0;
    Point original{-1,-1};
  };

  void configure(sprite::ShipView view, bool transporter);
  void draw(sprite::Layers& layers, const sprite::Canvas& source, away::LoadedRoom& room,
            const away::SpeechArt& art, const Font& lit, const Font* heading,
            const BridgeScreen& bridge, Transporter& tp, int view_frame, Point pointer, std::uint8_t blue);
  bool modal() const { return popup_ != Popup::None; }
  bool close();
  Target hit(Point pt) const;
  // Returns original coordinates only for actions handled by the existing game.
  Point press(Point pt, BridgeScreen& bridge, Transporter& tp, away::LoadedRoom& room);
  bool scroll(Point pt, int step);
  static int physical_pad(int i) { constexpr int order[] = {0,2,3,1}; return order[i]; }
 private:
  struct Box {
    int x,y,w,h;
    Target target;
    bool contains(Point p) const { return p.x >= x && p.x < x+w && p.y >= y && p.y < y+h; }
  };
  sprite::ShipView view_;
  bool transporter_ = false;
  Popup popup_ = Popup::None;
  int pad_ = 0, top_ = 0, limit_ = 0, kit_ = 0, kit_limit_ = 0, current_ = 0;
  std::vector<Box> buttons_;
  sprite::Canvas preview_, scratch_;
  int picture_ = -2;
  bool viewer_ = false;
  std::vector<std::uint32_t> thumbnail_;
  int thumbnail_w_ = 0, thumbnail_h_ = 0;
  void preview(away::LoadedRoom& r, const BridgeScreen& b, int frame);
};

}  // namespace afu::bridge
