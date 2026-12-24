#include "Chat.h"

#include <ctime>

namespace core {
void Chat::add(bool mine, const std::string &text) {
  messages.push_back({mine, text, static_cast<long long>(std::time(nullptr))});
  if (!mine) ++unread;
  changed();
}
}  // namespace core
