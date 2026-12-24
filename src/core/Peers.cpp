#include "Peers.h"

#include <glib.h>

#include <algorithm>
#include <set>

#include "Account.h"
#include "App.h"
#include "Options.h"

namespace core {
namespace {
std::string str(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }
std::string lower(const std::string &s) {
  char *k = g_utf8_casefold(s.c_str(), -1);
  std::string r = k;
  g_free(k);
  return r;
}
bool matches(const Device &d, const std::string &text) {
  if (text.empty()) return true;
  for (const std::string *s : {&d.id, &d.alias, &d.user, &d.host, &d.note, &d.login})
    if (lower(*s).find(text) != std::string::npos) return true;
  for (const std::string &t : d.tags)
    if (lower(t).find(text) != std::string::npos) return true;
  return false;
}
}  // namespace

// "123456789" is shown as "123 456 789"; an address or a name as it is.
std::string formatId(const std::string &id) {
  const std::string p = plainId(id);
  const size_t end = p.find('@') == std::string::npos ? p.size() : p.find('@');
  if (p.empty() || end < 4 || p.find_first_not_of("0123456789") < end) return id;
  std::string out;
  for (size_t i = 0; i < end; ++i) {
    if (i && (end - i) % 3 == 0) out += ' ';
    out += p[i];
  }
  return out + p.substr(end);
}

std::string plainId(const std::string &id) {
  std::string s;
  for (char c : id)
    if (c != ' ') s += c;
  return s;
}

std::string Device::name() const { return alias.empty() ? formatId(id) : alias; }
std::string Device::detail() const {
  const std::string who = user.empty() ? login : user;
  if (who.empty()) return host;
  return host.empty() ? who : who + "@" + host;
}

const char *Peers::title(int tab) {
  static const char *titles[] = {"Recent sessions", "Favorites", "Discovered", "Address book", "Accessible devices"};
  return titles[tab];
}
const char *Peers::icon(int tab) {
  static const char *icons[] = {"recent", "star", "radar", "book", "group"};
  return icons[tab];
}
const char *Peers::emptyText(int tab) {
  static const char *texts[] = {"empty_recent_tip", "empty_favorite_tip", "empty_lan_tip", "empty_address_book_tip", "Empty"};
  return texts[tab];
}

Peers::Peers() {
  listen("load_recent_peers", [this](const json &e) { load(Recent, e); });
  listen("load_fav_peers", [this](const json &e) { load(Favorites, e); });
  listen("load_lan_peers", [this](const json &e) { load(Discovered, e); });
  listen("callback_query_onlines", [this](const json &e) {
    std::set<std::string> on, off;
    auto split = [](const std::string &s, std::set<std::string> &to) {
      for (size_t at = 0; at < s.size();) {
        const size_t end = std::min(s.find(',', at), s.size());
        if (end > at) to.insert(s.substr(at, end - at));
        at = end + 1;
      }
    };
    split(text(e, "onlines"), on), split(text(e, "offlines"), off);
    for (auto &list : lists_)
      for (Device &d : list) {
        if (on.count(d.id)) d.online = true;
        if (off.count(d.id)) d.online = false;
      }
    changed();
  });
}

void Peers::load(Tab tab, const json &e) {
  std::set<std::string> online;
  for (const Device &d : lists_[tab])
    if (d.online) online.insert(d.id);
  lists_[tab].clear();
  const json peers = parse(text(e, "peers"));
  if (peers.is_array())
    for (const auto &p : peers) {
      Device d;
      d.id = text(p, "id"), d.alias = text(p, "alias"), d.user = text(p, "username");
      d.host = text(p, "hostname"), d.platform = text(p, "platform");
      d.relay = isTrue(p, "forceAlwaysRelay");
      if (d.alias.empty()) d.alias = str(call("main_get_peer_option_sync", d.id, "alias"));
      d.online = online.count(d.id) > 0;
      if (!d.id.empty()) lists_[tab].push_back(std::move(d));
    }
  changed();
  if (tab == tab_) askOnline();
}

void Peers::show(Tab tab) {
  tab_ = tab;
  refresh();
  changed();
}

void Peers::refresh() {
  switch (tab_) {
    case Recent:
      later({}, "main_load_recent_peers");
      break;
    case Favorites:
      later({}, "main_load_fav_peers");
      break;
    case Discovered:
      later({}, "main_load_lan_peers");
      later({}, "main_discover");
      break;
    case AddressBook:
      app().books.pull();
      break;
    default:
      app().account.pull();
  }
}

bool Peers::loading() const {
  return tab_ == AddressBook ? app().books.loading() : tab_ == Accessible && app().account.loading;
}
std::string Peers::error() const {
  return tab_ == AddressBook ? app().books.error : tab_ == Accessible ? tr(app().account.error) : "";
}

void Peers::askOnline() {
  if (!visible_) return;
  json ids = json::array();
  for (const Device &d : lists_[tab_]) ids.push_back(d.id);
  if (!ids.empty()) later({}, "query_onlines", ids);
}

void Peers::setVisible(bool on) {
  if (visible_ == on) return;
  visible_ = on;
  if (on) {
    askOnline();
    online_.every(20000, [this] { askOnline(); });
  } else {
    online_.stop();
  }
}

std::string Peers::sort() const {
  const std::string s = str(call("get_local_flutter_option", "peer-sorting"));
  return s.empty() ? "Remote ID" : s;
}

void Peers::setSort(const std::string &by) {
  call("set_local_flutter_option", "peer-sorting", by);
  changed();
}

std::vector<Device> Peers::list() const {
  const std::string what = lower(search);
  std::vector<Device> found;
  for (const Device &d : lists_[tab_])
    if (matches(d, what) && (tab_ != AddressBook || app().books.shows(d))) found.push_back(d);
  // The recent ones come in their order, the last first.
  const std::string by = sort();
  if (tab_ != Recent || by != "Remote ID") {
    std::stable_sort(found.begin(), found.end(), [&](const Device &a, const Device &b) {
      if (by == "Status") return a.online > b.online;
      if (by == "Remote Host") return lower(a.host) < lower(b.host);
      if (by == "Username") return lower(a.user) < lower(b.user);
      return a.id < b.id;
    });
  }
  return found;
}

std::vector<Device> Peers::suggestions(const std::string &written) const {
  const std::string what = lower(plainId(written));
  std::vector<Device> found;
  if (what.empty()) return found;
  std::set<std::string> seen;
  for (const auto &list : lists_)
    for (const Device &d : list)
      if (found.size() < 6 && matches(d, what) && seen.insert(d.id).second) found.push_back(d);
  return found;
}

bool Peers::isFavorite(const std::string &id) const {
  const json favorites = call("main_get_fav");
  return std::find(favorites.begin(), favorites.end(), json(id)) != favorites.end();
}

void Peers::setFavorite(const std::string &id, bool on) {
  json favorites = call("main_get_fav");
  if (!favorites.is_array()) favorites = json::array();
  favorites.erase(std::remove(favorites.begin(), favorites.end(), json(id)), favorites.end());
  if (on) favorites.insert(favorites.begin(), id);
  call("main_store_fav", favorites);
  later({}, "main_load_fav_peers");
}

void Peers::open(const Device &d) { go(d, Kind::Desktop); }

void Peers::go(const Device &d, Kind kind, bool ask, bool admin) {
  Target t;
  t.id = d.id, t.kind = kind, t.ask = ask, t.admin = admin;
  if (tab_ == AddressBook) {
    if (!ask) t.password = app().books.password(d), t.shared = !t.password.empty();
    if (!d.alias.empty() && str(call("main_get_peer_option_sync", d.id, "alias")).empty()) call("main_set_peer_alias", d.id, d.alias);
  }
  app().connect(t);
}

// The menu of a card, in the order of the Android app.
Menu Peers::menu(const Device &d) {
  Menu m;
  auto add = [&](const std::string &label, const char *icon, std::function<void()> run) -> MenuItem & {
    m.push_back({label, icon, std::move(run)});
    return m.back();
  };
  auto line = [&] { m.push_back({}), m.back().separator = true; };
  auto go = [this, d](Kind kind, bool ask = false, bool admin = false) { return [this, d, kind, ask, admin] { this->go(d, kind, ask, admin); }; };
  add(tr("Connect"), "connect", go(Kind::Desktop));
  add(tr("Transfer file"), "folder", go(Kind::Files));
  if (options::built("hide-view-camera-menu") != "Y") add(tr("View camera"), "camera", go(Kind::Camera));
  if (options::built("hide-terminal-menu") != "Y") {
    add(tr("Terminal"), "terminal", go(Kind::Terminal));
    if (d.platform == "Windows") add(tr("Terminal (Run as administrator)"), "shield", go(Kind::Terminal, false, true));
  }
  line();
  add(tr("Request approval"), "accept", go(Kind::Desktop, true));
  const bool relay = str(call("main_get_peer_option_sync", d.id, "force-always-relay")) == "Y";
  MenuItem &r = add(tr("Always connect via relay"), "relay", [d, relay] {
    call("main_set_peer_option_sync", d.id, "force-always-relay", relay ? "" : "Y");
  });
  r.checkable = true, r.checked = relay;
  if (tab_ == Discovered) add(tr("WOL"), "power", [d] { later({}, "main_wol", d.id), ui().toast(tr("Successful")); });
  line();
  if (tab_ == AddressBook) {
    app().books.deviceMenu(m, d);
    app().books.removeMenu(m, d);
    return m;
  }
  if (tab_ != Accessible) {
    add(tr("Rename"), "edit", [this, d] {
      prompt(tr("Rename"), tr("Name"), d.alias, [this, d](const std::string &name) -> std::string {
        later([this](const json &) { refresh(); }, "main_set_peer_alias", d.id, name);
        return "";
      });
    });
    add(tr("Forget Password"), "key", [d] {
      later([](const json &) { ui().toast(tr("Successful")); }, "main_forget_password", d.id);
    });
  }
  const bool favorite = isFavorite(d.id);
  add(tr(favorite ? "Remove from Favorites" : "Add to Favorites"), favorite ? "star_filled" : "star",
      [this, d, favorite] { setFavorite(d.id, !favorite), ui().toast(tr("Successful")); });
  if (app().books.canAdd()) add(tr("Add to address book"), "book", [d] { app().books.askAdd(d); });
  if (tab_ == Recent || tab_ == Favorites || tab_ == Discovered) {
    line();
    add(tr("Delete"), "delete", [this, d] {
      confirm(tr("Delete") + " " + d.name() + "?", d.detail(), [this, d] {
        if (tab_ == Favorites) {
          setFavorite(d.id, false);
        } else if (tab_ == Discovered) {
          later([](const json &) { later({}, "main_load_lan_peers"); }, "main_remove_discovered", d.id);
        } else {
          later([this](const json &) { refresh(); }, "main_remove_peer", d.id);
        }
      }, true);
    }).destructive = true;
  }
  return m;
}

std::string Device::about() const {
  const std::string who = detail();
  return alias.empty() ? who : formatId(id) + (who.empty() ? "" : " · " + who);
}

// str2color() of the Android app, kept dark enough for the white picture on it.
std::string Device::colour() const {
  uint32_t hash = 160 << 16 | 114 << 8 | 91;
  for (unsigned char c : id + platform) hash = c + (hash << 5) - hash;
  auto part = [hash](int shift) { return int(40 + ((hash >> shift) & 0xff) * 130 / 255); };
  char s[8];
  g_snprintf(s, sizeof s, "#%02x%02x%02x", part(16), part(8), part(0));
  return s;
}

const char *Device::platformIcon() const {
  return platform == "Windows" ? "windows" : platform == "Linux" ? "linux" : platform == "Mac OS" ? "mac" : platform == "Android" ? "android" : "unknown";
}

Menu Peers::listMenu() {
  Menu m{{tr("Refresh"), "refresh", [this] { refresh(); }}};
  auto separator = [&m] { m.push_back({}), m.back().separator = true; };
  separator();
  for (const std::string by : {"Remote ID", "Remote Host", "Username", "Status"}) {
    m.push_back({tr("Sort by") + ": " + tr(by), "", [this, by] { setSort(by); }});
    m.back().checkable = true, m.back().checked = sort() == by;
  }
  return m;
}
}  // namespace core
