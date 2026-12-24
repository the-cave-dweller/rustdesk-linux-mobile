#include "AddressBook.h"

#include <glib.h>

#include <algorithm>

#include "App.h"
#include "Options.h"

namespace core {
namespace {
// The names that RustDesk gives them, and by which it keeps them.
constexpr char kPersonal[] = "My address book", kLegacy[] = "Legacy address book", kUntagged[] = "Untagged";
constexpr char kSync[] = "sync-ab-with-recent-sessions", kSort[] = "sync-ab-tags", kAllTags[] = "filter-ab-by-intersection";
constexpr size_t kLongestNote = 300;

// These are off unless they say Y.
bool yes(const char *option) { return options::local(option) == "Y"; }
std::string str(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }
std::string lower(const std::string &s) {
  char *k = g_utf8_casefold(s.c_str(), -1);
  std::string r = k;
  g_free(k);
  return r;
}
std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::vector<std::string> split(const std::string &s, const char *at) {
  std::vector<std::string> all;
  for (size_t i = 0; i < s.size();) {
    const size_t end = std::min(s.find_first_of(at, i), s.size());
    if (end > i) all.push_back(s.substr(i, end - i));
    i = end + 1;
  }
  return all;
}

// The colours of str2color2() of the Android app, in its order: the first
// twelve are given by turns to the tags that have none.
const std::vector<std::pair<const char *, uint32_t>> &colours() {
  static const std::vector<std::pair<const char *, uint32_t>> all = {
      {"red", 0xfff44336},  {"green", 0xff4caf50}, {"blue", 0xff2196f3}, {"orange", 0xffff9800}, {"purple", 0xff9c27b0}, {"grey", 0xff9e9e9e},
      {"cyan", 0xff00bcd4}, {"lime", 0xffcddc39},  {"teal", 0xff009688}, {"pink", 0xfff48fb1},   {"indigo", 0xff3f51b5}, {"brown", 0xff795548},
      {"yellow", 0xffffeb3b}, {"", 0xffe91e63}, {"", 0xff673ab7}, {"", 0xff8bc34a}, {"", 0xffff5722}, {"", 0xff607d8b}};
  return all;
}
constexpr size_t kGiven = 12;

uint32_t colourFor(const std::string &tag, const std::vector<Tag> &others) {
  const std::string name = lower(tag);
  for (const auto &[n, c] : colours())
    if (name == n) return c;
  glong units = 0, sum = 0;
  gunichar2 *u = g_utf8_to_utf16(tag.c_str(), -1, nullptr, &units, nullptr);
  for (glong i = 0; u && i < units; ++i) sum += u[i];
  g_free(u);
  auto taken = [&](uint32_t c) { return std::any_of(others.begin(), others.end(), [c](const Tag &t) { return t.colour == c; }); };
  const uint32_t first = colours()[sum % kGiven].second;
  if (!taken(first)) return first;
  for (size_t i = 0; i < kGiven; ++i)
    if (!taken(colours()[i].second)) return colours()[i].second;
  return first;
}
std::string css(uint32_t colour) {
  char s[8];
  g_snprintf(s, sizeof s, "#%06x", colour & 0xffffff);
  return s;
}

Device readDevice(const json &p) {
  Device d;
  if (!p.is_object()) return d;
  d.id = text(p, "id"), d.alias = text(p, "alias"), d.user = text(p, "username"), d.host = text(p, "hostname");
  d.platform = text(p, "platform"), d.hash = text(p, "hash"), d.password = text(p, "password");
  if (auto n = p.find("note"); n != p.end() && n->is_string()) d.note = *n;
  if (auto t = p.find("tags"); t != p.end() && t->is_array())
    for (const auto &tag : *t)
      if (tag.is_string()) d.tags.push_back(tag);
  d.same_server = isTrue(p, "same_server");
  return d;
}

// What a book keeps of a device when it is written whole.
json writeDevice(const Device &d, bool hash) {
  json p = {{"id", d.id}, {"username", d.user}, {"hostname", d.host}, {"platform", d.platform}, {"alias", d.alias}, {"tags", d.tags}};
  if (hash) p["hash"] = d.hash;
  return p;
}
std::string writeColours(const Book &b) {
  json c = json::object();
  for (const Tag &t : b.tags) c[t.name] = t.colour;
  return c.dump();
}
void readTags(Book &b, const json &names, const json &colour) {
  b.tags.clear();
  if (!names.is_array()) return;
  for (const auto &n : names)
    if (n.is_string()) {
      Tag t{n, 0};
      if (colour.is_object())
        if (auto c = colour.find(t.name); c != colour.end() && c->is_number()) t.colour = uint32_t(c->get<int64_t>());
      b.tags.push_back(t);
    }
  for (Tag &t : b.tags)
    if (!t.colour) t.colour = colourFor(t.name, b.tags);
}

http::Request push(const Book &b) {
  json devices = json::array(), tags = json::array();
  for (const Device &d : b.devices) devices.push_back(writeDevice(d, true));
  for (const Tag &t : b.tags) tags.push_back(t.name);
  return {"post", "/api/ab", {{"data", json{{"tags", tags}, {"peers", devices}, {"tag_colors", writeColours(b)}}.dump()}}};
}

// From here to the end of this block, on a thread.
struct Reading {
  std::string error;
  bool expired = false;
  void note(const http::Answer &a) {
    if (a.status == 401) expired = true;
    if (!a.error.empty() && error.empty()) error = a.error;
  }
};

void readBook(Book &b, Reading &r) {
  if (b.legacy) {
    const http::Answer a = http::send({"get", "/api/ab", json()});
    r.note(a);
    if (!a.error.empty()) return;
    b.devices.clear(), b.tags.clear();
    if (a.body.is_object()) {
      b.most = size_t(std::max(0, number(a.body, "licensed_devices")));
      const json data = parse(text(a.body, "data"));
      if (data.is_object()) {
        readTags(b, data.value("tags", json()), parse(text(data, "tag_colors")));
        if (auto peers = data.find("peers"); peers != data.end() && peers->is_array())
          for (const auto &p : *peers) b.devices.push_back(readDevice(p));
        if (b.full()) b.devices.resize(b.most);
      }
    }
    b.read = true;
    return;
  }
  json devices;
  http::Answer a = http::pages("post", "/api/ab/peers?ab=" + b.guid, devices);
  r.note(a);
  if (!a.error.empty()) return;
  b.devices.clear();
  for (const auto &p : devices) {
    Device d = readDevice(p);
    if (d.id.empty()) continue;
    if (Device *known = b.device(d.id)) {
      *known = d;
    } else {
      b.devices.push_back(d);
    }
  }
  a = http::send({"post", "/api/ab/tags/" + b.guid, json()});
  r.note(a);
  if (a.error.empty() && a.body.is_array()) {
    b.tags.clear();
    for (const auto &t : a.body) {
      const std::string name = text(t, "name");
      if (name.empty() || b.tag(name)) continue;
      auto c = t.find("color");
      b.tags.push_back({name, c != t.end() && c->is_number() ? uint32_t(c->get<int64_t>()) : 0});
    }
  }
  b.read = true;
}

std::vector<Book> readList(Reading &r) {
  std::vector<Book> books;
  http::Answer a = http::send({"post", "/api/ab/personal", json()});
  if (a.status == 404) {  // a server from before there were several
    Book b;
    b.name = kLegacy, b.legacy = true;
    return {b};
  }
  r.note(a);
  if (!a.error.empty()) return {};
  Book own;
  own.guid = text(a.body, "guid"), own.name = kPersonal, own.personal = true;
  books.push_back(own);
  a = http::send({"post", "/api/ab/settings", json()});
  if (a.status != 404) r.note(a);
  const size_t most = a.error.empty() ? size_t(std::max(0, number(a.body, "max_peer_one_ab"))) : 0;
  json more;
  a = http::pages("post", "/api/ab/shared/profiles", more);
  if (a.status != 404) r.note(a);
  for (const auto &p : more) {
    Book b;
    b.guid = text(p, "guid"), b.name = text(p, "name"), b.owner = text(p, "owner"), b.rule = number(p, "rule", Book::Read);
    if (auto info = p.find("info"); info != p.end() && info->is_object()) b.password = text(*info, "password");
    if (!b.guid.empty() && !b.name.empty()) books.push_back(b);
  }
  for (Book &b : books) b.most = most;
  std::sort(books.begin() + 1, books.end(), [](const Book &a, const Book &b) { return lower(a.name) < lower(b.name); });
  return books;
}
}  // namespace

std::string Book::title() const { return own() ? tr(name) : name; }
const Tag *Book::tag(const std::string &name) const {
  auto found = std::find_if(tags.begin(), tags.end(), [&](const Tag &t) { return t.name == name; });
  return found == tags.end() ? nullptr : &*found;
}
Device *Book::device(const std::string &id) {
  auto found = std::find_if(devices.begin(), devices.end(), [&](const Device &d) { return d.id == id; });
  return found == devices.end() ? nullptr : &*found;
}

AddressBooks::AddressBooks() {
  listen("sync_peer_hash_password_to_personal_ab", [this](const json &e) { remember(text(e, "id"), text(e, "hash")); });
  load();
  sync_.every(3000, [this] { sync(); });
}

Book *AddressBooks::find(const std::string &name) {
  auto found = std::find_if(books_.begin(), books_.end(), [&](const Book &b) { return b.name == name; });
  return found == books_.end() ? nullptr : &*found;
}

Book *AddressBooks::now() {
  if (Book *b = find(name_)) return b;
  return books_.empty() ? nullptr : &books_.front();
}

void AddressBooks::clear() {
  books_.clear(), error.clear(), asked_ = false;
  call("main_clear_ab");
  publish();
}

void AddressBooks::pull(bool whole) {
  if (!app().account.in() || call("is_disable_ab") == true) return;
  if (loading_) {
    again_ = true;
    return;
  }
  loading_ = true;
  everything_ = whole || !asked_ || books_.empty();
  if (whole) error.clear();
  publish();
  inThread([this, whole = everything_, known = books_, name = name_] {
    Reading r;
    std::vector<Book> books = whole ? readList(r) : known;
    // What was read of them before stays until they are read again.
    if (whole)
      for (Book &b : books)
        for (const Book &k : known)
          if (k.name == b.name) b.devices = k.devices, b.tags = k.tags, b.chosen = k.chosen, b.read = k.read;
    // The one in sight, as now() will choose it, and the own one.
    const bool found = std::any_of(books.begin(), books.end(), [&](const Book &b) { return b.name == name; });
    for (size_t i = 0; i < books.size() && !r.expired; ++i) {
      const bool seen = found ? books[i].name == name : i == 0;
      if (seen || (books[i].own() && !books[i].read)) readBook(books[i], r);
    }
    post([this, books = std::move(books), r]() mutable { arrived(std::move(books), r.error, r.expired); });
  });
}

void AddressBooks::arrived(std::vector<Book> books, std::string why, bool expired) {
  loading_ = false;
  if (!app().account.in()) return clear();
  if (expired) return app().account.leave();
  error = why.empty() ? "" : tr("pull_ab_failed_tip") + ": " + tr(why);
  if (!books.empty()) {
    // The tags may have been chosen meanwhile.
    for (Book &b : books)
      if (const Book *k = find(b.name)) b.chosen = k->chosen;
    books_ = std::move(books);
    asked_ = true;
  }
  for (Book &b : books_)
    for (auto i = b.chosen.begin(); i != b.chosen.end();) i = *i == kUntagged || b.tag(*i) ? std::next(i) : b.chosen.erase(i);
  if (why.empty()) store();
  publish();
  if (again_) {
    again_ = false;
    pull(false);
  }
}

// To the list of the page, with who was known to be online.
void AddressBooks::publish() {
  Peers &peers = app().peers;
  std::set<std::string> online;
  for (const Device &d : peers.lists_[Peers::AddressBook])
    if (d.online) online.insert(d.id);
  peers.lists_[Peers::AddressBook].clear();
  if (const Book *b = now()) {
    peers.lists_[Peers::AddressBook] = b->devices;
    for (Device &d : peers.lists_[Peers::AddressBook]) d.online = online.count(d.id) > 0;
  }
  peers.changed();
  peers.askOnline();
}

void AddressBooks::choose(const std::string &name) {
  name_ = name;
  call("set_local_flutter_option", "current-ab-name", name);
  publish();
  if (Book *b = now(); b && !b->read) pull(false);
}

Menu AddressBooks::books() {
  Menu m;
  for (const Book &b : books_) {
    std::string label = b.title();
    if (!b.own()) label += " (" + tr(b.rule == Book::Full ? "Full Control" : b.rule == Book::Write ? "Read/Write" : "Read-only") + ")";
    m.push_back({label, "", [this, name = b.name] { choose(name); }});
    m.back().checkable = true, m.back().checked = now() == &b;
  }
  return m;
}

// The tags --------------------------------------------------------------------

std::vector<Chip> AddressBooks::chips() {
  const Book *b = now();
  if (!b || !b->read) return {};
  std::vector<Chip> all;
  all.push_back({kUntagged, tr(kUntagged), "", b->chosen.count(kUntagged) > 0, false});
  std::vector<Tag> tags = b->tags;
  if (b->legacy && yes(kSort)) std::sort(tags.begin(), tags.end(), [](const Tag &x, const Tag &y) { return x.name < y.name; });
  for (const Tag &t : tags) all.push_back({t.name, t.name, css(t.colour ? t.colour : colourFor(t.name, b->tags)), b->chosen.count(t.name) > 0, b->writable()});
  return all;
}

void AddressBooks::toggle(const std::string &tag) {
  Book *b = now();
  if (!b) return;
  if (!b->chosen.erase(tag)) b->chosen.insert(tag);
  app().peers.changed();
}

bool AddressBooks::shows(const Device &d) {
  const Book *b = now();
  if (!b || b->chosen.empty()) return true;
  const bool untagged = b->chosen.count(kUntagged) > 0;
  if (untagged && d.tags.empty()) return true;
  const size_t wanted = b->chosen.size() - untagged;
  if (!wanted) return false;
  size_t has = 0;
  for (const std::string &t : b->chosen)
    if (t != kUntagged && std::find(d.tags.begin(), d.tags.end(), t) != d.tags.end()) ++has;
  return yes(kAllTags) ? has == wanted : has > 0;
}

Menu AddressBooks::menu() {
  Menu m;
  const Book *b = now();
  if (!b) return m;
  auto option = [&m](const char *key, const char *label) {
    const bool on = yes(key);
    m.push_back({tr(label), "", [key, on] { options::setLocal(key, on ? "N" : "Y"), app().peers.changed(); }});
    m.back().checkable = true, m.back().checked = on, m.back().enabled = !options::fixed(key);
  };
  if (b->writable()) {
    m.push_back({tr("Add ID"), "add", [this] { askId(); }});
    m.push_back({tr("Add Tag"), "tag", [this] { askTags(); }});
  }
  m.push_back({tr("Unselect all tags"), "clear", [this] {
    if (Book *b = now()) b->chosen.clear();
    app().peers.changed();
  }});
  m.push_back({}), m.back().separator = true;
  if (b->legacy) option(kSort, "Sort tags");
  if (b->writable()) option(kSync, "Sync with recent sessions");
  option(kAllTags, "Filter by intersection");
  if (!b->legacy && b->writable()) {
    m.push_back({}), m.back().separator = true;
    m.push_back({tr("ab_web_console_tip"), "link", [] { ui().openLink(str(call("main_get_api_server"))); }});
  }
  return m;
}

Menu AddressBooks::tagMenu(const std::string &tag) {
  Menu m{{tr("Rename"), "edit", [this, tag] { askRenameTag(tag); }},
         {tr("Change Color"), "palette", [this, tag] { askColour(tag); }},
         {tr("Delete"), "delete", [this, tag] {
            confirm(tr("Delete") + " \"" + tag + "\"?", "", [this, tag] {
              Book *b = now();
              if (!b) return;
              b->chosen.erase(tag);
              if (b->legacy) {
                b->tags.erase(std::remove_if(b->tags.begin(), b->tags.end(), [&](const Tag &t) { return t.name == tag; }), b->tags.end());
                for (Device &d : b->devices) d.tags.erase(std::remove(d.tags.begin(), d.tags.end(), tag), d.tags.end());
              }
              send(*b, {{"delete", "/api/ab/tag/" + b->guid, json::array({tag})}});
            }, true);
          }}};
  m.back().destructive = true;
  return m;
}

void AddressBooks::askTags() {
  prompt(tr("Add Tag"), tr("Tags"), "", [this](const std::string &written) -> std::string {
    Book *b = now();
    if (!b) return "";
    Requests all;
    for (const std::string &t : split(written, " \t\r\n,;")) {
      if (t == kUntagged || t == tr(kUntagged)) return tr("Failed") + ": " + t;
      if (b->tag(t)) continue;
      const uint32_t c = colourFor(t, b->tags);
      b->tags.push_back({t, c});
      all.push_back({"post", "/api/ab/tag/add/" + b->guid, {{"name", t}, {"color", c}}});
    }
    if (!all.empty()) send(*b, all);
    return "";
  }, tr("whitelist_sep"));
}

void AddressBooks::askRenameTag(const std::string &tag) {
  prompt(tr("Rename"), tr("Name"), tag, [this, tag](const std::string &written) -> std::string {
    Book *b = now();
    const std::string name = trim(written);
    if (name.empty()) return tr("Can not be empty");
    if (!b || name == tag) return "";
    if (b->tag(name) || name == kUntagged) return tr("Already exists");
    if (b->chosen.erase(tag)) b->chosen.insert(name);
    for (Tag &t : b->tags)
      if (t.name == tag) t.name = name;
    for (Device &d : b->devices) std::replace(d.tags.begin(), d.tags.end(), tag, name);
    send(*b, {{"put", "/api/ab/tag/rename/" + b->guid, {{"old", tag}, {"new", name}}}});
    return "";
  });
}

void AddressBooks::askColour(const std::string &tag) {
  const Book *b = now();
  const Tag *t = b ? b->tag(tag) : nullptr;
  if (!t) return;
  Item i;
  i.kind = Item::Colours, i.key = "colour", i.value = css(t->colour);
  bool there = false;
  for (const auto &[name, c] : colours()) i.choices.push_back({css(c), name}), i.choices.back().colour = css(c), there |= css(c) == i.value;
  if (!there) i.choices.insert(i.choices.begin(), {i.value, ""}), i.choices[0].colour = i.value;
  Dialog d;
  d.tag = "tag-colour";
  d.title = tr("Change Color") + ": " + tag;
  d.items = {i};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this, tag](const std::string &button, const json &v) -> std::string {
    Book *b = now();
    if (button != "ok" || !b) return "";
    const uint32_t c = 0xff000000u | uint32_t(std::strtoul(text(v, "colour").c_str() + 1, nullptr, 16));
    for (Tag &t : b->tags)
      if (t.name == tag) t.colour = c;
    send(*b, {{"put", "/api/ab/tag/update/" + b->guid, {{"name", tag}, {"color", c}}}});
    return "";
  };
  ui().showDialog(d);
}

// The devices ------------------------------------------------------------------

static Item tagsItem(const Book &b, const std::vector<std::string> &on) {
  Item i;
  i.kind = Item::Chips, i.key = "tags", i.label = tr("Tags");
  for (const Tag &t : b.tags) i.choices.push_back({t.name, t.name}), i.choices.back().colour = css(t.colour);
  for (const std::string &t : on)
    if (b.tag(t)) i.value += (i.value.empty() ? "" : "\n") + t;
  return i;
}

void AddressBooks::askId() {
  const Book *b = now();
  if (!b) return;
  if (b->full()) return ui().toast(tr("exceed_max_devices"));
  Dialog d;
  d.tag = "ab-add";
  d.title = tr("Add ID");
  d.items = {Item::entry("id", "ID"), Item::entry("alias", tr("Alias"))};
  if (!b->own()) d.items.push_back(Item::password("password", tr("Password")));
  if (!b->legacy) d.items.push_back(Item::entry("note", tr("Note")));
  if (!b->tags.empty()) d.items.push_back(tagsItem(*b, {}));
  if (!b->own()) d.items.push_back(Item::words(tr("share_warning_tip"), true));
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this, name = b->name](const std::string &button, const json &v) -> std::string {
    Book *b = find(name);
    if (button != "ok" || !b) return "";
    const std::string id = plainId(trim(text(v, "id")));
    if (id.empty()) return tr("Can not be empty");
    if (b->device(id)) return tr("Already exists");
    json p = {{"id", id}, {"alias", trim(text(v, "alias"))}, {"tags", split(text(v, "tags"), "\n")}};
    if (const std::string word = text(v, "password"); !word.empty()) p["password"] = word;
    if (const std::string note = text(v, "note"); !note.empty()) p["note"] = note.substr(0, kLongestNote * 4);
    return add(*b, p, "ab-add");
  };
  ui().showDialog(d);
}

std::string AddressBooks::add(Book &b, json p, const std::string &dialog) {
  if (b.device(text(p, "id"))) return tr("Already exists");
  if (b.full()) return tr("exceed_max_devices");
  p.erase(b.own() ? "password" : "hash");
  json tags = json::array();  // only the ones that this book has
  if (auto t = p.find("tags"); t != p.end())
    for (const auto &name : *t)
      if (b.tag(str(name))) tags.push_back(name);
  p["tags"] = tags;
  if (b.legacy) b.devices.push_back(readDevice(p));
  send(b, {{"post", "/api/ab/peer/add/" + b.guid, p}}, dialog);
  return dialog.empty() ? "" : kBusy;
}

bool AddressBooks::canAdd() {
  if (!app().account.in()) return false;
  const bool here = app().peers.tab() == Peers::AddressBook;
  return std::any_of(books_.begin(), books_.end(), [&](const Book &b) { return b.writable() && !(here && &b == now()); });
}

void AddressBooks::askAdd(const Device &d) {
  // What is told of it to a book: never its passwords, so as not to share them.
  json p = writeDevice(d, false);
  if (!d.note.empty()) p["note"] = d.note;
  if (books_.size() == 1) {
    if (const std::string why = add(books_[0], p, ""); !why.empty()) ui().toast(why);
    return;
  }
  const bool here = app().peers.tab() == Peers::AddressBook;
  std::vector<Choice> to;
  for (const Book &b : books_)
    if (b.writable() && !(here && &b == now())) to.push_back({b.name, b.title()});
  if (to.empty()) return;
  Dialog q;
  q.tag = "ab-to";
  q.icon = "book";
  q.title = tr("Add to address book");
  q.items = {Item::radio("book", std::any_of(to.begin(), to.end(), [&](auto &c) { return now() && c.value == now()->name; }) ? now()->name : to[0].value, to)};
  q.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  q.submit = "ok";
  q.answer = [this, p](const std::string &button, const json &v) -> std::string {
    Book *b = find(text(v, "book"));
    return button == "ok" && b ? add(*b, p, "ab-to") : "";
  };
  ui().showDialog(q);
}

void AddressBooks::deviceMenu(Menu &m, const Device &d) {
  Book *b = now();
  if (!b) return;
  if (b->writable()) {
    m.push_back({tr("Rename"), "edit", [this, d] { askRename(d); }});
    if (b->own() && !d.hash.empty()) {
      m.push_back({tr("Forget Password"), "key", [this, d] {
        remember(d.id, "");
        later([](const json &) { ui().toast(tr("Successful")); }, "main_forget_password", d.id);
      }});
    }
    if (!b->own()) m.push_back({tr(d.password.empty() ? "Set shared password" : "Change Password"), "key", [this, d] { askPassword(d); }});
    if (!b->tags.empty()) m.push_back({tr("Edit Tag"), "tag", [this, d] { askEditTags(d); }});
    if (!b->legacy) m.push_back({tr("Edit note"), "note", [this, d] { askNote(d); }});
  }
  if (canAdd()) m.push_back({tr("Add to address book"), "book", [this, d] { askAdd(d); }});
  m.push_back({tr("Exist in"), "info", [this, id = d.id] {
    std::string where;
    for (Book &o : books_)
      if (o.device(id)) where += (where.empty() ? "" : "\n") + o.title();
    inform(tr("Exist in"), where);
  }});
}

void AddressBooks::removeMenu(Menu &m, const Device &d) {
  const Book *b = now();
  if (!b || !b->writable()) return;
  m.push_back({}), m.back().separator = true;
  m.push_back({tr("Delete"), "delete", [this, d] {
    confirm(tr("Delete") + " \"" + d.name() + "\"?", d.detail(), [this, d] {
      Book *b = now();
      if (!b) return;
      if (b->legacy) b->devices.erase(std::remove_if(b->devices.begin(), b->devices.end(), [&](const Device &o) { return o.id == d.id; }), b->devices.end());
      send(*b, {{"delete", "/api/ab/peer/" + b->guid, json::array({d.id})}});
    }, true);
  }});
  m.back().destructive = true;
}

void AddressBooks::askRename(const Device &d) {
  prompt(tr("Rename"), tr("Name"), d.alias, [this, id = d.id](const std::string &written) -> std::string {
    Book *b = now();
    const std::string name = trim(written);
    if (!b) return "";
    if (Device *known = b->device(id)) known->alias = name;
    send(*b, {{"put", "/api/ab/peer/update/" + b->guid, {{"id", id}, {"alias", name}}}});
    later({}, "main_set_peer_alias", id, name);
    return "";
  });
}

void AddressBooks::askEditTags(const Device &d) {
  const Book *b = now();
  if (!b) return;
  Dialog q;
  q.tag = "ab-tags";
  q.title = tr("Edit Tag");
  q.text = d.name();
  q.items = {tagsItem(*b, d.tags)};
  q.items[0].label.clear();
  q.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  q.submit = "ok";
  q.answer = [this, id = d.id](const std::string &button, const json &v) -> std::string {
    Book *b = now();
    if (button != "ok" || !b) return "";
    const auto tags = split(text(v, "tags"), "\n");
    if (Device *known = b->device(id)) known->tags = tags;
    send(*b, {{"put", "/api/ab/peer/update/" + b->guid, {{"id", id}, {"tags", tags}}}}, "ab-tags");
    return kBusy;
  };
  ui().showDialog(q);
}

void AddressBooks::askNote(const Device &d) {
  Dialog q;
  q.tag = "ab-note";
  q.title = tr("Edit note");
  q.text = d.name();
  Item note = Item::entry("note", tr("Note"), d.note);
  note.multiline = true;
  q.items = {note};
  q.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  q.answer = [this, id = d.id](const std::string &button, const json &v) -> std::string {
    Book *b = now();
    if (button != "ok" || !b) return "";
    const std::string note = text(v, "note");
    if (g_utf8_strlen(note.c_str(), -1) > glong(kLongestNote)) return tr("Up to 300 letters");
    send(*b, {{"put", "/api/ab/peer/update/" + b->guid, {{"id", id}, {"note", note}}}}, "ab-note");
    return kBusy;
  };
  ui().showDialog(q);
}

void AddressBooks::askPassword(const Device &d) {
  Dialog q;
  q.tag = "ab-password";
  q.icon = "key";
  q.title = tr(d.password.empty() ? "Set shared password" : "Change Password");
  q.items = {Item::password("password", tr("Password")), Item::words(tr("share_warning_tip"), true)};
  q.buttons = {{Button::Plain, "cancel", tr("Cancel")}};
  if (!d.password.empty()) q.buttons.push_back({Button::Destructive, "remove", tr("Remove")});
  q.buttons.push_back({Button::Suggested, "ok", tr("OK")});
  q.submit = "ok";
  q.answer = [this, id = d.id](const std::string &button, const json &v) -> std::string {
    Book *b = now();
    if ((button != "ok" && button != "remove") || !b) return "";
    const std::string word = button == "ok" ? text(v, "password") : "";
    if (button == "ok" && word.empty()) return tr("Can not be empty");
    send(*b, {{"put", "/api/ab/peer/update/" + b->guid, {{"id", id}, {"password", word}}}}, "ab-password");
    return kBusy;
  };
  ui().showDialog(q);
}

std::string AddressBooks::password(const Device &d) {
  const Book *b = now();
  if (!b || b->own()) return "";
  return d.password.empty() ? b->password : d.password;
}

void AddressBooks::remember(const std::string &id, const std::string &hash) {
  for (Book &b : books_) {
    if (!b.own()) continue;
    Device *d = b.device(id);
    if (!d || d->hash == hash) return;
    d->hash = hash;
    send(b, {{"put", "/api/ab/peer/update/" + b.guid, {{"id", id}, {"hash", hash}}}}, "", true);
    store();
    return;
  }
}

// The server ---------------------------------------------------------------------

void AddressBooks::send(const Book &b, Requests all, const std::string &dialog, bool quiet) {
  if (b.legacy) all = {push(b)};
  inThread([this, all, dialog, quiet, legacy = b.legacy] {
    std::string why;
    for (const http::Request &r : all)
      if (why.empty()) why = http::send(r).error;
    post([this, why, dialog, quiet, legacy] {
      if (!why.empty() && !quiet) {
        const std::string shown = legacy ? tr("push_ab_failed_tip") + ": " + tr(why) : tr(why);
        if (dialog.empty()) {
          ui().toast(shown);
        } else {
          ui().dialogBusy(dialog, false, shown);
        }
      } else if (!quiet) {
        if (!dialog.empty()) ui().closeDialog(dialog);
        ui().toast(tr("Successful"));
      }
      pull(false);
    });
  });
  publish();
}

// With the option for it, what changed in the devices that were connected to
// is told to the book in sight.
void AddressBooks::sync() {
  if (!asked_ || loading_ || !yes(kSync) || !app().account.in()) return;
  Book *b = now();
  if (!b || !b->read || !b->writable()) return;
  const json changed = parse(str(call("main_get_new_stored_peers")));
  if (!changed.is_array() || changed.empty()) return;
  later([this, name = b->name](const json &answer) {
    const json recent = parse(str(answer));
    Book *b = find(name);
    if (!b || !recent.is_array()) return;
    Requests all;
    bool any = false;
    for (const auto &p : recent) {
      const Device r = readDevice(p);
      Device *d = b->device(r.id);
      if (!d) {
        // Only a legacy book takes in the ones that it did not have.
        if (b->legacy && !b->full() && !r.id.empty()) b->devices.push_back(r), any = true;
        continue;
      }
      json news = json::object();
      auto take = [&](const char *key, std::string &mine, const std::string &now) {
        if (!now.empty() && now != mine) mine = now, news[key] = now;
      };
      if (!d->same_server) take("username", d->user, r.user), take("hostname", d->host, r.host), take("platform", d->platform, r.platform);
      if (b->own()) take("hash", d->hash, r.hash);
      if (b->legacy && d->alias.empty()) take("alias", d->alias, r.alias);
      if (news.empty()) continue;
      news["id"] = d->id, any = true;
      all.push_back({"put", "/api/ab/peer/update/" + b->guid, news});
    }
    if (any) send(*b, all, "", true);
  }, "main_load_recent_peers_for_ab", changed.dump());
}

// What is kept here, in the place and the form of every RustDesk: the core
// takes from it the passwords of the own book.
void AddressBooks::store() {
  json entries = json::array();
  for (const Book &b : books_) {
    if (!b.read || (!b.own() && &b != now())) continue;
    json devices = json::array(), tags = json::array();
    for (const Device &d : b.devices) devices.push_back(writeDevice(d, b.own()));
    for (const Tag &t : b.tags) tags.push_back(t.name);
    entries.push_back({{"guid", b.guid}, {"name", b.name}, {"tags", tags}, {"peers", devices}, {"tag_colors", writeColours(b)}});
  }
  later({}, "main_save_ab", json{{"access_token", options::local("access_token")}, {"ab_entries", entries}}.dump());
}

void AddressBooks::load() {
  name_ = str(call("get_local_flutter_option", "current-ab-name"));
  const std::string token = options::local("access_token");
  if (token.empty()) return;
  const json kept = parse(str(call("main_load_ab")));
  if (!kept.is_object() || text(kept, "access_token") != token) return;
  for (const auto &e : kept.value("ab_entries", json::array())) {
    Book b;
    b.guid = text(e, "guid"), b.name = text(e, "name");
    b.personal = b.name == kPersonal, b.legacy = b.name == kLegacy, b.read = true;
    readTags(b, e.value("tags", json()), parse(text(e, "tag_colors")));
    for (const auto &p : e.value("peers", json::array())) b.devices.push_back(readDevice(p));
    if (!b.name.empty()) books_.push_back(b);
  }
}
}  // namespace core
