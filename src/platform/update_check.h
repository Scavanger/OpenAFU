// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's update check. Not part of the original game. In the background it asks GitHub for
// OpenAFU's releases (api.github.com, nothing about the player is sent) and compares the newest one with
// this build. The launcher shows the result and, when there is a newer release, a button that opens its
// page. It never downloads or installs anything. updatecheck=off in openafu.ini (the launcher's switch)
// means nothing is sent at all.
#pragma once

#include <memory>
#include <string>

namespace afu::platform {

// "0.3.0-alpha" < "0.3.1-alpha" < "0.4.0" ; "v0.3.1-alpha" is read the same as "0.3.1-alpha". A version
// without a suffix is newer than the same numbers with one (a release after its alphas). Unreadable: 0.
int compare_versions(const std::string& a, const std::string& b);

// From GitHub's release list (JSON): the newest release that is not a draft, if it is newer than
// `current`. Fills `latest` (the tag without "v") and `url` (only ever a page of OpenAFU's own releases).
// False when the text cannot be read; `latest` stays empty when this build is the newest.
bool newest_release(const std::string& json, const std::string& current, std::string& latest, std::string& url);

class UpdateCheck {
 public:
  enum class State { Off, Checking, UpToDate, Available, Failed };
  UpdateCheck() = default;
  // Starts a check on its own thread (a check still running is then ignored). The thread is not
  // waited for: closing the launcher during a check does not delay the game.
  void start(const std::string& current);
  void stop();  // forget the result (the switch was turned off)
  State state() const;
  std::string latest() const;  // e.g. "0.3.1-alpha" when Available
  std::string url() const;     // the release page when Available

 private:
  struct Shared;
  std::shared_ptr<Shared> shared_;
};

}  // namespace afu::platform
