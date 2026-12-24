// The lists of devices of the connection page.
#pragma once
#include <string>
#include <vector>

#include "Model.h"
#include "Session.h"

namespace core {
struct Device {
  std::string id, alias, user, host, platform, note, hash, password, login, group;
  std::vector<std::string> tags;
  bool online = false;
  bool relay = false;
  bool same_server = false;  // the server itself keeps what it says of the device
  std::string name() const;    // the alias, or the id with its spaces
  std::string detail() const;  // user@host
  std::string about() const;   // what goes under the name
  std::string colour() const;  // of its square, "#rrggbb"
  const char *platformIcon() const;
};

class Peers {
 public:
  enum Tab { Recent, Favorites, Discovered, AddressBook, Accessible, kTabs };
  Peers();
  static const char *title(int tab);  // for tr()
  static const char *icon(int tab);
  static const char *emptyText(int tab);

  /// Loads a tab and asks who is online.
  void show(Tab tab);
  Tab tab() const { return tab_; }
  void refresh();
  /// Of the tab: something is on its way, and what went wrong with it.
  bool loading() const;
  std::string error() const;
  /// What a tap on a device does.
  void open(const Device &d);
  /// The devices of the tab that match the search, in the order chosen.
  std::vector<Device> list() const;
  std::string search;
  std::string sort() const;
  void setSort(const std::string &by);
  /// Every known device whose name or id has the text: for the field of the id.
  std::vector<Device> suggestions(const std::string &text) const;
  /// While the page can be seen, asks now and then who is online.
  void setVisible(bool on);

  Menu menu(const Device &d);
  /// The order of the list.
  Menu listMenu();
  bool isFavorite(const std::string &id) const;
  void setFavorite(const std::string &id, bool on);
  Signal changed;

 private:
  void load(Tab tab, const json &e);
  void go(const Device &d, Kind kind, bool ask = false, bool admin = false);
  void askOnline();
  std::vector<Device> lists_[kTabs];
  Tab tab_ = Recent;
  bool visible_ = false;
  Timer online_;
  friend class Account;
  friend class AddressBooks;
};

std::string formatId(const std::string &id);
std::string plainId(const std::string &id);
}  // namespace core
