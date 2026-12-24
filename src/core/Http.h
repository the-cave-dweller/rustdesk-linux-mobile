// Requests to the server of the account. The core sends them, with its proxy
// and its TLS.
#pragma once
#include <string>
#include <vector>

#include "Backend.h"

namespace core::http {
struct Request {
  std::string method, path;  // "post", "/api/…"
  json body;                 // null sends none
};
struct Answer {
  int status = 0;
  json body;
  std::string error;  // empty when it went well
};
/// These wait: only for `inThread`.
Answer send(const Request &r, bool signed_in = true);
/// The lists of the server come in pages; `all` gets the whole of them.
Answer pages(const std::string &method, const std::string &path, json &all);
}  // namespace core::http
