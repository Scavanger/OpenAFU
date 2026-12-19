// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's update check; see update_check.h.
#include "update_check.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#endif

#include "afu/enhance/json.h"

namespace afu::platform {

namespace {

constexpr const char* kHost = "api.github.com";
constexpr const char* kPath = "/repos/raistlen007/OpenAFU/releases?per_page=30";
constexpr const char* kPages = "https://github.com/raistlen007/OpenAFU/releases";

struct Version {
  int n[3] = {0, 0, 0};
  std::string suffix;  // "alpha", "beta.2", ... (empty: a full release)
  bool ok = false;
};

Version parse(std::string s) {
  Version v;
  if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(0, 1);
  std::size_t i = 0;
  for (int k = 0; k < 3; ++k) {
    if (i >= s.size() || !std::isdigit(static_cast<unsigned char>(s[i]))) {
      if (k == 0) return v;
      break;
    }
    int value = 0;
    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])) && value < 100000) value = value * 10 + (s[i++] - '0');
    v.n[k] = value;
    if (k < 2 && i < s.size() && s[i] == '.') ++i;
    else break;
  }
  if (i < s.size() && (s[i] == '-' || s[i] == '+')) ++i;
  v.suffix = s.substr(i);
  for (char& c : v.suffix) c = char(std::tolower(static_cast<unsigned char>(c)));
  v.ok = true;
  return v;
}

#ifdef _WIN32
std::wstring wide(const char* s) {
  std::wstring w;
  for (; *s; ++s) w += wchar_t(static_cast<unsigned char>(*s));
  return w;
}

// WinHTTP: part of Windows, follows the system's proxy settings, nothing to install.
bool fetch(const std::string& agent, std::string& body, std::string& why) {
  HINTERNET session = WinHttpOpen(wide(agent.c_str()).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                  WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session)  // before Windows 8.1
    session = WinHttpOpen(wide(agent.c_str()).c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                          WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session) {
    why = "WinHttpOpen " + std::to_string(GetLastError());
    return false;
  }
  WinHttpSetTimeouts(session, 5000, 5000, 8000, 8000);
  bool ok = false;
  HINTERNET connection = WinHttpConnect(session, wide(kHost).c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
  HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", wide(kPath).c_str(), nullptr, WINHTTP_NO_REFERER,
                                                      WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                                 : nullptr;
  if (request) {
    const wchar_t* headers = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
    if (WinHttpSendRequest(request, headers, DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
      DWORD status = 0, size = sizeof status;
      WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                          &status, &size, WINHTTP_NO_HEADER_INDEX);
      for (DWORD available = 0; WinHttpQueryDataAvailable(request, &available) && available;) {
        std::vector<char> chunk(available);
        DWORD read = 0;
        if (!WinHttpReadData(request, chunk.data(), available, &read) || !read) break;
        body.append(chunk.data(), read);
        if (body.size() > 4 * 1024 * 1024) break;
      }
      ok = status == 200;
      if (!ok) why = "HTTP " + std::to_string(status);
    } else {
      why = "no answer (" + std::to_string(GetLastError()) + ")";
    }
  } else {
    why = "no connection (" + std::to_string(GetLastError()) + ")";
  }
  if (request) WinHttpCloseHandle(request);
  if (connection) WinHttpCloseHandle(connection);
  WinHttpCloseHandle(session);
  return ok;
}
#else
// Elsewhere: curl, which nearly every Linux system has. Without it the check says it could not check.
bool fetch(const std::string& agent, std::string& body, std::string& why) {
  const std::string command = "curl -fsSL --max-time 10 -A '" + agent +
                              "' -H 'Accept: application/vnd.github+json' 'https://" + kHost + kPath + "' 2>/dev/null";
  FILE* f = popen(command.c_str(), "r");
  if (!f) {
    why = "curl could not be started";
    return false;
  }
  char buffer[8192];
  for (std::size_t n; (n = std::fread(buffer, 1, sizeof buffer, f)) > 0 && body.size() < 4 * 1024 * 1024;)
    body.append(buffer, n);
  const int status = pclose(f);
  if (status != 0) why = "curl failed";
  return status == 0;
}
#endif

}  // namespace

int compare_versions(const std::string& a, const std::string& b) {
  const Version x = parse(a), y = parse(b);
  if (!x.ok || !y.ok) return 0;
  for (int k = 0; k < 3; ++k)
    if (x.n[k] != y.n[k]) return x.n[k] < y.n[k] ? -1 : 1;
  if (x.suffix == y.suffix) return 0;
  if (x.suffix.empty()) return 1;  // 0.3.0 is after 0.3.0-alpha
  if (y.suffix.empty()) return -1;
  return x.suffix < y.suffix ? -1 : 1;  // alpha < beta < rc
}

bool newest_release(const std::string& json, const std::string& current, std::string& latest, std::string& url) {
  latest.clear();
  url.clear();
  afu::enhance::Json list;
  std::string error;
  if (!afu::enhance::Json::parse(json, list, error) || !list.is_array()) return false;
  std::string best;
  std::string best_url;
  for (const auto& r : list.items()) {
    if (!r.is_object() || r.flag("draft", false)) continue;
    std::string tag = r.str("tag_name");
    if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) tag.erase(0, 1);
    if (!parse(tag).ok || tag.size() > 40) continue;
    if (best.empty() || compare_versions(tag, best) > 0) {
      best = tag;
      best_url = r.str("html_url");
    }
  }
  if (best.empty()) return true;
  if (compare_versions(best, current) <= 0) return true;
  latest = best;
  // only ever open a page of OpenAFU's own releases
  url = best_url.rfind(std::string(kPages) + "/", 0) == 0 ? best_url : std::string(kPages);
  return true;
}

struct UpdateCheck::Shared {
  std::atomic<State> state{State::Off};
  std::atomic<unsigned> generation{0};
  mutable std::mutex lock;
  std::string latest, url;
};

void UpdateCheck::start(const std::string& current) {
  if (!shared_) shared_ = std::make_shared<Shared>();
  shared_->state = State::Checking;  // (a check still running from before is ignored: only the newest reports)
  const unsigned generation = ++shared_->generation;
  std::thread([s = shared_, current, generation] {
    std::string body, why;
    bool ok;
    if (const char* feed = SDL_getenv("AFU_UPDATEFEED")) {  // tests: a saved copy of the release list
      std::ifstream in(feed, std::ios::binary);
      std::stringstream text;
      text << in.rdbuf();
      body = text.str();
      ok = bool(in);
    } else {
      ok = fetch("OpenAFU/" + current, body, why);
    }
    std::string latest, url;
    const bool read = ok && newest_release(body, current, latest, url);
    {
      std::lock_guard<std::mutex> l(s->lock);
      s->latest = latest;
      s->url = url;
    }
    if (s->generation == generation)
      s->state = !read ? State::Failed : latest.empty() ? State::UpToDate : State::Available;
    SDL_Log("update check: %s", !ok ? ("could not check: " + why).c_str()
                                : !read ? "the release list could not be read"
                                : latest.empty() ? "this is the newest release"
                                                 : ("a newer release is out: " + latest).c_str());
  }).detach();
}

void UpdateCheck::stop() {
  if (!shared_) return;
  ++shared_->generation;
  shared_->state = State::Off;
}

UpdateCheck::State UpdateCheck::state() const { return shared_ ? shared_->state.load() : State::Off; }

std::string UpdateCheck::latest() const {
  if (!shared_) return {};
  std::lock_guard<std::mutex> l(shared_->lock);
  return shared_->latest;
}

std::string UpdateCheck::url() const {
  if (!shared_) return {};
  std::lock_guard<std::mutex> l(shared_->lock);
  return shared_->url;
}

}  // namespace afu::platform
