#include "Bridge.h"

#include <gio/gio.h>

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QPalette>
#include <QQmlEngine>
#include <QStyleHints>
#include <QUrl>

#include "SessionBridge.h"
#include "Values.h"

Bridge::Bridge(bool manager) : manager_(manager) {
  app_ = std::make_unique<core::App>(*this, manager);
  connects_ = core::call("is_incoming_only") != true && !manager;
  shares_ = core::call("is_outgoing_only") != true;
  app_->peers.changed.connect([this] { Q_EMIT peersChanged(); });
  app_->account.changed.connect([this] { Q_EMIT peersChanged(), Q_EMIT settingsChanged(); });
  app_->settings.changed.connect([this] { Q_EMIT settingsChanged(); });
  app_->sharing.changed.connect([this] {
    for (const auto &c : app_->sharing.clients) {
      auto &known = followed_[c.id];
      if (known.lock() == c.chat) continue;
      known = c.chat;
      c.chat->changed.connect([this] { Q_EMIT chatChanged(), Q_EMIT sharingChanged(); });
    }
    Q_EMIT sharingChanged();
  });
  app_->sharing.empty.connect([this] {
    // Nobody is left to look at: the process of the manager is over, and so is
    // a window that was closed while someone was connected.
    if ((manager_ || (window_ && !window_->isVisible())) && app_->idle()) QCoreApplication::exit();
  });
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &Bridge::themeChanged);
#endif
}

Bridge::~Bridge() { app_->quit(); }

bool Bridge::dark() const {
  if (theme_ == "dark" || theme_ == "light") return theme_ == "dark";
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
  return QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
#endif
}

QString Bridge::formatId(const QString &id) { return q(core::formatId(s(id))); }
QString Bridge::plainId(const QString &id) { return q(core::plainId(s(id))); }

// Connection ------------------------------------------------------------------

QVariantList Bridge::tabs() {
  QVariantList all;
  for (int i = 0; i < core::Peers::kTabs; ++i) all.append(QVariantMap{{"icon", core::Peers::icon(i)}, {"title", q(core::tr(core::Peers::title(i)))}});
  return all;
}

QVariantMap Bridge::peers() {
  auto &peers = app_->peers;
  auto &account = app_->account;
  auto &books = app_->books;
  const int tab = peers.tab();
  const bool of_account = tab == core::Peers::AddressBook || tab == core::Peers::Accessible;
  shown_ = peers.list();
  QVariantList devices;
  for (const auto &d : shown_)
    devices.append(QVariantMap{{"id", q(d.id)}, {"name", q(d.name())}, {"about", q(d.about())}, {"online", d.online}, {"colour", q(d.colour())}, {"icon", d.platformIcon()}});
  const std::string empty = of_account && !account.in() ? "" : of_account && !peers.error().empty() ? peers.error()
                          : core::tr(peers.search.empty() ? core::Peers::emptyText(tab) : "Empty");
  // Which address book, and its tags.
  const core::Book *book = tab == core::Peers::AddressBook && account.in() ? books.now() : nullptr;
  QVariantList chips;
  if (book)
    for (const auto &c : books.chips())
      chips.append(QVariantMap{{"name", q(c.name)}, {"label", q(c.label)}, {"colour", q(c.colour)}, {"on", c.on}, {"menu", c.menu}});
  return {{"book", book ? q(book->title()) : QString()}, {"chips", chips}, {"tab", tab}, {"title", q(core::tr(core::Peers::title(tab)))}, {"icon", core::Peers::icon(tab)}, {"devices", devices},
          {"empty", q(empty)}, {"loading", of_account && peers.loading()}, {"login", of_account && !account.in()}};
}

void Bridge::showTab(int tab) { app_->peers.show(core::Peers::Tab(tab)); }
void Bridge::search(const QString &text) { app_->peers.search = s(text), app_->peers.changed(); }
void Bridge::connectTo(const QString &id) { app_->connect(s(id)); }
void Bridge::openDevice(const QString &id) {
  for (const auto &d : shown_)
    if (d.id == s(id)) return app_->peers.open(core::Device(d));
}
QString Bridge::lastId() { return q(core::formatId(app_->lastId())); }
QVariantList Bridge::suggestions(const QString &text) {
  QVariantList all;
  for (const auto &d : app_->peers.suggestions(s(text))) all.append(QVariantMap{{"id", q(d.id)}, {"name", q(d.name())}, {"detail", q(d.detail())}});
  return all;
}
void Bridge::seen(const QString &tab) {
  app_->peers.setVisible(tab == "connection");
  app_->sharing.setVisible(tab == "share");
}

// Sharing ----------------------------------------------------------------------

QVariantMap Bridge::sharing() {
  auto &x = app_->sharing;
  int unread = 0, waiting = 0;
  for (const auto &c : x.clients) unread += c.chat->unread, waiting += !c.accepted && !c.gone;
  return {{"on", x.serviceOn()}, {"id", x.id().empty() ? q(core::tr("Generating ...")) : q(core::formatId(x.id()))}, {"hasId", !x.id().empty()},
          {"password", q(x.password())}, {"hasPassword", x.password() != "-"}, {"status", x.status()}, {"unread", unread}, {"waiting", waiting},
          {"mayAccept", x.mayAccept()}};
}

QVariantList Bridge::clients() {
  QVariantList all;
  for (const auto &c : app_->sharing.clients)
    all.append(QVariantMap{{"id", c.id}, {"accepted", c.accepted}, {"gone", c.gone}, {"kind", q(core::tr(c.kind()))},
                           {"icon", c.files ? "folder" : c.camera ? "camera" : c.terminal ? "terminal" : "share"},
                           {"chats", c.accepted && !c.files && !c.terminal}, {"name", q(c.name)}, {"peer", q(core::formatId(c.peer))},
                           {"inCall", c.in_call}, {"callWaiting", c.call_waiting}, {"unread", c.chat->unread}});
  return all;
}

QVariantList Bridge::permissions() {
  QVariantList all;
  for (const auto &p : app_->sharing.permissions()) all.append(QVariantMap{{"key", q(p.key)}, {"title", q(p.title)}, {"on", p.on}, {"fixed", p.fixed}});
  return all;
}

void Bridge::setPermission(const QString &key, bool on) {
  core::post([this, k = s(key), on] { app_->sharing.setPermission(k, on); });
}

void Bridge::client(int id, const QString &what) {
  auto &x = app_->sharing;
  if (what == "accept") x.accept(id, true);
  if (what == "refuse") x.accept(id, false);
  if (what == "disconnect") x.disconnect(id);
  if (what == "answer") x.answerCall(id, true);
  if (what == "hangUp") x.endCall(id);
}

void Bridge::copyText(const QString &text) { copy(s(text)), toast(core::tr("Copied")); }

// Chat ---------------------------------------------------------------------------

QVariantList messageValues(const core::Chat &chat) {
  QVariantList all;
  for (const auto &m : chat.messages)
    all.append(QVariantMap{{"mine", m.mine}, {"text", q(m.text)}, {"time", QDateTime::fromSecsSinceEpoch(m.when).toString("HH:mm")}});
  return all;
}

QVariantList Bridge::messages(int id) {
  const core::Client *c = app_->sharing.client(id);
  return c ? messageValues(*c->chat) : QVariantList();
}
void Bridge::say(int id, const QString &text) { app_->sharing.say(id, s(text)); }
void Bridge::readChat(int id) {
  if (core::Client *c = app_->sharing.client(id); c && c->chat->unread) {
    c->chat->unread = 0;
    core::post([this] { app_->sharing.changed(); });
  }
}

// Settings ------------------------------------------------------------------------

QVariantList Bridge::settings(const QString &page) { return values(settings_[s(page)] = app_->settings.page(s(page))); }

void Bridge::row(const QString &page, int section, int row, const QString &what, bool on) {
  const auto &all = settings_[s(page)];
  if (section >= int(all.size()) || row >= int(all[section].rows.size())) return;
  const core::Row r = all[section].rows[row];
  core::post([r, what, on] {
    if (what == "toggle" && r.toggled) r.toggled(on);
    if (what == "run" && r.run) r.run();
    if (what == "edit" && r.edit) r.edit();
  });
}

// Menus ------------------------------------------------------------------------------

QVariantMap Bridge::menu(const QString &what, const QString &argument) {
  if (what == "list") return keepMenu(app_->peers.listMenu());
  if (what == "share") return keepMenu(app_->sharing.menu());
  if (what == "books") return keepMenu(app_->books.books());
  if (what == "tags") return keepMenu(app_->books.menu());
  if (what == "tag") return keepMenu(app_->books.tagMenu(s(argument)));
  if (what == "device")
    for (const auto &d : shown_)
      if (d.id == s(argument)) return keepMenu(app_->peers.menu(d));
  return {};
}

QVariantMap Bridge::keepMenu(const core::Menu &m) {
  // Only the last ones can still be open.
  while (menus_.size() > 4) menus_.erase(menus_.begin());
  menus_[++last_] = m;
  QVariantList items;
  for (const auto &i : m) items.append(values(i));
  return {{"serial", last_}, {"items", items}};
}

void Bridge::pick(int menu, int item) {
  auto found = menus_.find(menu);
  if (found == menus_.end() || item >= int(found->second.size())) return;
  if (auto run = found->second[item].run) core::post(run);
}

// Dialogs ----------------------------------------------------------------------------

void Bridge::showDialog(const core::Dialog &d) {
  dialogs_[d.tag] = {d, ++last_};
  QVariantMap v = values(d);
  v["serial"] = last_;
  Q_EMIT dialogShown(v);
}

void Bridge::closeDialog(const std::string &tag) {
  if (dialogs_.erase(tag)) Q_EMIT dialogClosed(q(tag));
}

void Bridge::dialogBusy(const std::string &tag, bool busy, const std::string &error) { Q_EMIT dialogState(q(tag), busy, q(error)); }

void Bridge::answer(const QString &tag, int serial, const QString &button, const QVariantMap &v) {
  auto found = dialogs_.find(s(tag));
  if (found == dialogs_.end() || found->second.serial != serial) return;
  std::string result;
  if (auto f = found->second.what.answer) result = f(s(button), fromValues(v));
  // The answer may have closed this, or shown something else in its place.
  found = dialogs_.find(s(tag));
  if (found == dialogs_.end() || found->second.serial != serial) return;
  if (result.empty()) {
    closeDialog(s(tag));
  } else if (result == core::kBusy) {
    Q_EMIT dialogState(tag, true, "");
  } else {
    Q_EMIT dialogState(tag, false, q(result));
  }
}

void Bridge::dismissed(const QString &tag, int serial, const QVariantMap &v) {
  auto found = dialogs_.find(s(tag));
  if (found == dialogs_.end() || found->second.serial != serial) return;
  const core::Dialog d = std::move(found->second.what);
  closeDialog(s(tag));
  if (!d.cancel.empty() && d.answer) d.answer(d.cancel, fromValues(v));
}

void Bridge::dialogValue(const QString &tag, int serial, const QString &key, const QString &value) {
  auto found = dialogs_.find(s(tag));
  if (found == dialogs_.end() || found->second.serial != serial) return;
  if (auto f = found->second.what.changed) f(s(key), s(value));
}

void Bridge::dialogRun(const QString &tag, int serial, int item) {
  auto found = dialogs_.find(s(tag));
  if (found == dialogs_.end() || found->second.serial != serial || item >= int(found->second.what.items.size())) return;
  if (auto f = found->second.what.items[item].run) core::post(f);
}

QVariantMap Bridge::dialogTyped(const QString &tag, int serial, int item, int code, int key, int modifiers) {
  auto found = dialogs_.find(s(tag));
  if (found == dialogs_.end() || found->second.serial != serial || item >= int(found->second.what.items.size())) return {};
  auto f = found->second.what.items[item].typed;
  if (!f) return {};
  // The key being pressed may not be among the ones that are held yet.
  core::Item::Held held{bool(modifiers & Qt::ControlModifier) || key == Qt::Key_Control, bool(modifiers & Qt::AltModifier) || key == Qt::Key_Alt,
                        bool(modifiers & Qt::ShiftModifier) || key == Qt::Key_Shift, bool(modifiers & Qt::GroupSwitchModifier) || key == Qt::Key_AltGr};
  const core::Choice c = f(code, held);
  return {{"value", q(c.value)}, {"label", q(c.label)}};
}

void Bridge::addItems(const std::string &tag, const std::vector<core::Item> &more) {
  auto found = dialogs_.find(tag);
  if (found == dialogs_.end()) return;
  auto &items = found->second.what.items;
  items.insert(items.end(), more.begin(), more.end());
  QVariantList all;
  for (const auto &i : more) all.append(values(i));
  Q_EMIT dialogGrown(q(tag), all);
}

// Asked by the core ---------------------------------------------------------------------

void Bridge::toast(const std::string &text) { Q_EMIT toasted(q(text)); }
void Bridge::copy(const std::string &text) { QGuiApplication::clipboard()->setText(q(text)); }
void Bridge::paste(std::function<void(const std::string &)> done) { done(s(QGuiApplication::clipboard()->text())); }
void Bridge::openLink(const std::string &address) { QDesktopServices::openUrl(QUrl(q(address))); }

void Bridge::openSession(std::shared_ptr<core::Session> session) {
  auto *b = new SessionBridge(*this, session);
  QQmlEngine::setObjectOwnership(b, QQmlEngine::CppOwnership);
  const char *file = session->target().kind == core::Kind::Files ? "FilesPage" : session->target().kind == core::Kind::Terminal ? "TerminalPage" : "RemotePage";
  Q_EMIT pageAsked(file, {{"session", QVariant::fromValue(b)}});
}

void Bridge::openSettings(const std::string &page) { Q_EMIT pageAsked("SettingsPage", {{"name", q(page)}}); }

void Bridge::pickFiles(bool folders, std::function<void(const std::vector<std::string> &)> done) {
  picked_ = std::move(done);
  Q_EMIT filesAsked(folders);
}

void Bridge::filesPicked(const QList<QUrl> &files) {
  std::vector<std::string> paths;
  for (const QUrl &u : files)
    if (u.isLocalFile()) paths.push_back(s(u.toLocalFile()));
  if (auto f = std::move(picked_); f && !paths.empty()) f(paths);
  picked_ = nullptr;
}

void Bridge::applyTheme(const std::string &theme) {
  theme_ = theme;
  Q_EMIT themeChanged();
}

void Bridge::languageChanged() {
  // The rows being tapped belong to what is about to go.
  core::post([this] { Q_EMIT newLanguage(); });
}

void Bridge::bringForward() {
  if (!window_) return;
  if (!window_->isVisible()) window_->show();
  window_->raise();
  window_->requestActivate();
}

void Bridge::keepAwake(bool on) {
  GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (!bus) return;
  auto ask = [bus](const char *method, GVariant *arguments, const char *type) {
    return g_dbus_connection_call_sync(bus, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver", method,
                                       arguments, type ? G_VARIANT_TYPE(type) : nullptr, G_DBUS_CALL_FLAGS_NONE, 500, nullptr, nullptr);
  };
  if (on && !awake_) {
    if (GVariant *v = ask("Inhibit", g_variant_new("(ss)", "RustDesk", "Remote session"), "(u)")) {
      g_variant_get(v, "(u)", &awake_);
      g_variant_unref(v);
    }
  } else if (!on && awake_) {
    if (GVariant *v = ask("UnInhibit", g_variant_new("(u)", awake_), nullptr)) g_variant_unref(v);
    awake_ = 0;
  }
  g_object_unref(bus);
}

void Bridge::closeWindow() {
  const auto sessions = app_->sessions;
  for (const auto &x : sessions) x->close();
  if (window_) window_->hide();
  // As on Android, closing the app does not cut off who is connected.
  if (app_->sharing.busy() && !manager_) return;
  app_->quit();
  // Time for the core to say goodbye to the other side. And not quit(), which
  // asks the window again.
  g_timeout_add(250, [](gpointer) -> gboolean { return QCoreApplication::exit(), G_SOURCE_REMOVE; }, nullptr);
}
