#include "Http.h"

#include <glib.h>

#include <condition_variable>
#include <mutex>
#include <set>

#include "Options.h"

namespace core::http {
namespace {
std::string str(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }

// The core tells the answers apart by their address: two requests to the same
// one go one after the other.
class Turn {
 public:
  explicit Turn(const std::string &url) : url_(url) {
    std::unique_lock lock(mutex());
    freed().wait(lock, [this] { return !busy().count(url_); });
    busy().insert(url_);
  }
  ~Turn() {
    {
      std::lock_guard lock(mutex());
      busy().erase(url_);
    }
    freed().notify_all();
  }

 private:
  static std::mutex &mutex() { static std::mutex m; return m; }
  static std::condition_variable &freed() { static std::condition_variable c; return c; }
  static std::set<std::string> &busy() { static std::set<std::string> s; return s; }
  const std::string url_;
};
}  // namespace

Answer send(const Request &r, bool signed_in) {
  Answer a;
  const std::string url = str(call("main_get_api_server")) + r.path;
  json headers = {{"Content-Type", "application/json"}};
  if (signed_in) headers["Authorization"] = "Bearer " + options::local("access_token");
  if (r.body.is_null() && r.method != "get") headers["Content-Length"] = "0";
  const Turn turn(url);
  call("main_http_request", url, r.method, r.body.is_null() ? json() : json(r.body.dump()), headers.dump());
  for (int i = 0; i < 350; ++i) {
    const json status = call("main_get_http_status", url);
    if (status == " ") {
      g_usleep(100000);
      continue;
    }
    const json answer = parse(str(status));
    const std::string body = text(answer, "body");
    a.status = number(answer, "status_code");
    a.body = parse(body);
    if (a.body.is_object()) a.error = text(a.body, "error");
    if (a.error.empty() && !answer.is_object()) a.error = str(status).empty() ? tr("Network error") : str(status);
    if (a.error.empty() && (a.status < 200 || a.status >= 300)) {
      a.error = "HTTP " + std::to_string(a.status);
      if (!body.empty() && body.size() < 128) a.error += ", " + body;
    }
    return a;
  }
  a.error = tr("Timeout");
  return a;
}

Answer pages(const std::string &method, const std::string &path, json &all) {
  all = json::array();
  Answer a;
  for (int page = 1; page < 200; ++page) {
    a = send({method, path + (path.find('?') == std::string::npos ? "?" : "&") + "current=" + std::to_string(page) + "&pageSize=100", json()});
    if (!a.error.empty()) return a;
    const json data = a.body.is_object() ? a.body.value("data", json::array()) : json::array();
    if (data.is_array())
      for (const auto &d : data) all.push_back(d);
    if (page * 100 >= number(a.body, "total")) break;
  }
  return a;
}
}  // namespace core::http
