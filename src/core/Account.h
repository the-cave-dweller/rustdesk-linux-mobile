// The account of a RustDesk server, and the devices that it may reach. Its
// address books are in AddressBook.h.
#pragma once
#include <string>
#include <vector>

#include "Model.h"
#include "Timer.h"

namespace core {
class Account {
 public:
  bool in() const;
  std::string name() const;
  void askLogin();
  void askLogout();
  /// Reads the devices of the group.
  void pull();
  std::string error;
  bool loading = false;
  /// Without telling the server, which already forgot about it.
  void leave();
  Signal changed;

 private:
  void login(json request, const std::string &tag);
  bool entered(const json &answer, const json &request, const std::string &tag);
  void verify(json request, const json &answer);
  // Google, GitHub and what else the server offers: the person signs in with
  // the browser, and the core asks the server until that is done.
  struct Provider {
    std::string name, label, icon;
  };
  void loadProviders();
  Item link(const Provider &p);
  void enterWith(const Provider &p);
  void askBrowser(const Provider &p, const std::string &state, const std::string &url);
  void stopBrowser();
  std::vector<Provider> providers_;
  Timer waiting_;
  std::string shown_url_, shown_state_;
  int attempt_ = 0;
};
}  // namespace core
