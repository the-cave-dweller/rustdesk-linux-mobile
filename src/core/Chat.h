#pragma once
#include <string>
#include <vector>

#include "Model.h"

namespace core {
/// A conversation with the other side of a connection.
struct Chat {
  struct Message {
    bool mine;
    std::string text;
    long long when;  // seconds since 1970
  };
  std::vector<Message> messages;
  int unread = 0;
  Signal changed;
  void add(bool mine, const std::string &text);
};
}  // namespace core
